# Connection to Teams

How the app talks to the Microsoft Teams services: the request/answer client for each host, the push channel Trouter that tells it when something changed, the connection status and retry timing, and how `Backend` syncs and reconnects. What is done with the answers is elsewhere: sign-in and access tokens in `context/sign-in.md`, parsing in `context/messages.md` and `context/conversations.md`, the database in `context/message-store.md`.

## Files

- `native/src/teamsclient.h`, `teamsclient.cpp`: `TeamsClient`, every request to the chat service and the other Teams hosts; `TeamsTokens` and `TeamsHosts`.
- `native/src/trouter.h`, `trouter.cpp`: `Trouter`, the push channel (socket.io v1 over a websocket) and its registration.
- `native/src/trouterframes.h`, `trouterframes.cpp`: `TrouterFrames`, the pure functions for frames, gzip and base64 bodies and routing.
- `native/src/connection.h`, `connection.cpp`: `Connection`, the pure decisions about the status line, the login page, retry delays and "not connected yet" errors.
- `native/src/backend.cpp`: `connectChat`, `onSkypeToken`, `onClientError`, `scheduleReconnect`, `scheduleSync`, `sync`, `handleEvent`, `pollPresence`.
- `native/src/fileuploader.*`: file upload through Microsoft Graph (the other service client; `tst_fileuploader` runs it against a fake server).

## The client

`TeamsClient` has no state of its own beyond `TeamsTokens` (set by `Backend`: the skype token and the region) and `TeamsHosts`. Each call builds a request, sends it on its own `QNetworkAccessManager` and emits a signal with the parsed JSON, or `errorOccurred(context, httpStatus, message)`. Endpoints and headers follow purple-teams' work-account build and Teams web (`protocol-from-known-sources`); the User-Agent is the one purple-teams sends. Which host takes which token:

- Sign-in: the `authsvc` exchange on the Teams host, with a Bearer token for `api.spaces.skype.com`, returns the skype token, its lifetime, the region and the region's media gateway (`TeamsClient::mediaGateway()`, kept for the organization's emoji pictures).
- Chat service, `https://<region>.ng.msg.teams.microsoft.com` (region from authsvc; `apac` until it is known), header `X-Skypetoken`: own properties, the conversation list (`startTime` for an incremental sync), a conversation's messages (`endTime` for older ones; `fetchHistoryPage` is the same call for Keep full history), and every write: messages, reactions, typing, read markers, the pin, mute and hide properties, new chats, titles and members.
- `https://teams.microsoft.com` (`TeamsHosts::teams`), Bearer token plus `X-Skypetoken`: the chats-and-teams summary (token for `chatsvcagg.teams.microsoft.com`), profiles by MRI, the calendar week and people search for a new chat (searching messages is local, `context/message-store.md`).
- `https://presence.teams.microsoft.com` (`TeamsHosts::presence`), Bearer token for that resource: presence of many people, registering this device, reporting activity, forcing an availability, publishing a status note (`context/presence-and-activity.md`).
- `https://as-prod.asyncgw.teams.microsoft.com` (`TeamsHosts::media`): a picture is created as an object, uploaded, then sent as a message that points at its view.
- Microsoft Graph, Bearer token for `graph.microsoft.com`: file upload (`FileUploader`), file download through the shares API, a new meeting, and calendar replies (`Backend`).
- Pictures: `AvatarCache` fetches profile pictures with the spaces token; `MediaCache` attaches the skype token only to Microsoft's media hosts (`isProtectedImage`).

`makeChatRequest` also has an `Authorization: Bearer` branch for `TeamsTokens::chatBearer` and a `chatServiceBase` override; `Backend` sets neither, so the app uses the skype token and the regional host, and only `tst_teamsclient` points the client at a fake server (`setTokens`, `setHosts`; `testing-rules`).

Before the skype token exists, the chat service requests that go through `chatGet` and `chatSend` fail at once with `missing chat token` (`sendImage` with `missing skypetoken`) through the same `errorOccurred`. Not every call does: `setReaction` returns silently, and the Teams API calls (`fetchChatsAndTeams`, `fetchProfiles`, `fetchCalendar`, `searchUsers`) do not check.

## How errors are reported

Every failed request emits `errorOccurred(context, httpStatus, message)`: `context` names the request (`conversations`, `messages`, `history`, `send` and so on), `httpStatus` is 0 for a network error, and `message` is Qt's error text plus the start of the body for most requests; the picture upload's errors carry Qt's text only. `Backend::onClientError()` decides what each means, in this order:

- `history` goes to the crawler, quietly (`keep-full-history-crawl`).
- Not yet connected (`Connection::isNotConnectedYet`) while the state is not `Connected`: ignored, because it is asked again once connected.
- A page fetched only for the search index is skipped quietly and the next chat is tried.
- `ChatExclusions::classifyError` picks out a chat we are no longer in (403 `AclCheckFailed`), read markers that could not be had, and the hide the service refuses; none of these is shown (`context/conversations.md`).
- A failed `status` re-reads the real presence; a failed `profile` still fetches the conversations; a 404 on `presence (activity)` registers the device again.
- `profiles` and `teams and chats` with no HTTP status (a dropped connection) are asked again up to twice.
- HTTP 401 on anything but `authsvc` shows "Chat session expired, renewing..." and runs `connectChat()` for a new skype token.
- While `Connecting`: `scheduleReconnect` (below). Otherwise the error is set as `errorMessage`, as `<context> (HTTP <status>): <message>`, and logged.

## Trouter, the push channel

`Backend` starts `Trouter` once, when the first skype token arrives (`onSkypeToken`), with a provider of spaces tokens. `Trouter::requestSession()` asks the Trouter service for the connection info (`surl` among it), gets a socket.io session id, and opens the websocket. The endpoint id is one UUID per installation, kept in QSettings `trouter/endpoint` and also used for presence.

On the `1::` frame it starts a ping, sends `user.authenticate` with a Bearer token and `user.activity`, and registers two apps with the Teams registrar: `NextGenCalling` (path `<surl>NGCallManagerWin`) and `TeamsCDLWebWorker` (path `surl`). The channel counts as connected (`isConnected()`, `connectedChanged`) once the `TeamsCDLWebWorker` registration is accepted. Registrations last a day and are repeated just before they run out; a `trouter.message_loss` event with new indicators registers again. When the socket closes, `Trouter` reconnects after a delay that doubles from 2 seconds up to 120, starting from a fresh session request.

Frames (`TrouterFrames`): `1::` connected, `3:::{...}` a request from the server, `5:::{...}` an event. Each request is acknowledged first (`ackFrame`) and then decoded from its layers of gzip and base64. `routeOf` sends it by the end of its URL: `/callAgent/` and `NGCallManagerWin` go to the call code (`context/calls.md`), `/messaging` to `eventMessage` (only `EventMessage` bodies), and `TeamsUnifiedPresenceService` or `unifiedPresenceService` to `presence`. Details are logged under `omateams.trouter`.

## What the push does

`Backend::handleEvent()` takes the `EventMessage`: a new message in the Activity feed fetches that feed; typing events of the open chat set `typingText` ("<name> is typing...", the name from `ChatParser::typingName`: the event's `imdisplayname`, often empty, else the known name of the MRI in its `from`, else a one-to-one chat's title, and "Someone" only when none is known); any other new message starts a short timer (`m_eventSync`) that runs `sync()`, so a burst makes one sync; message, conversation and thread updates (edits, deletions, reactions, renames) refresh the open chat at once, with its read horizons when it is not a channel, and also start the sync timer. Presence pushes go to `handlePresence`.

`sync()` fetches the conversations changed since the last sync (`m_lastSyncMs` less a second of overlap), and on every third tick, while the window is in front, the open chat and, when it is not a channel, its read horizons. `scheduleSync()` sets the next tick: 5 seconds in front and 30 in the background when Trouter is down, 30 and 120 when it is connected, so polling is only a safety net. Trouter connecting or dropping reschedules it, and the window coming to the front syncs at once and marks the open chat read. The skype token is renewed shortly before it expires (`m_skypeRenewTimer` runs `connectChat`, which only replaces the token while `Connected`).

## Status line and reconnecting

`Connection` holds the decisions as pure functions (`tst_connection`); `Backend::updateConnection()` feeds them the state and flags and emits `connectionChanged`. `statusLine()` is empty when a session has ended (the banner speaks, `context/sign-in.md`) and once the chat list has been fetched; it is "Offline: trying to connect again..." when the last attempt failed; otherwise it is the backend's own status text while it connects. `Main.qml` floats it over the chat list's bottom-left corner (`connection-status-overlay`), with the cached chat list on screen under it all the while (`start-from-cache`).

`connectChat()` failing while `Connecting`, for a reason other than a lost session, calls `scheduleReconnect()`: it counts the attempt, marks the app offline and starts `m_reconnectTimer`, whose timeout runs `connectChat()` again. `Connection::retryDelaySecs` grows from 3 seconds to one attempt every 30 (`start-from-cache`). The count, the offline flag and the timer are reset when a skype token arrives and the state becomes `Connected`; `stopSession()` (a lost session) also stops them, together with Trouter, the sync and presence timers and the tokens.

## Known gaps

- The offline status and the retry timer cover only connecting. Once `Connected`, losing the network does not show "Offline": later failed requests go to the error line, Trouter reconnects on its own backoff, and nothing in the window shows `backend.realtime` (`Trouter::isConnected`).
- No test starts a `Trouter`: `tst_trouterframes` covers the frames, gzip, routing and loss indicators, but the session request, the socket, the authentication and the registrations are not exercised.
