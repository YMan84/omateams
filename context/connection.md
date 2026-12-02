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

- Sign-in: `POST <teams>/api/authsvc/v1.0/authz` with a Bearer token for `api.spaces.skype.com` returns the skype token, its lifetime, the region and the region's media gateway (`regionGtms.amsV2`, kept for the organization's emoji pictures, `TeamsClient::mediaGateway()`).
- Chat service, `https://<region>.ng.msg.teams.microsoft.com` (region from authsvc; `apac` until it is known), header `X-Skypetoken`: own properties, the conversation list (`/v1/users/ME/conversations`, a page of 100, `startTime` for an incremental sync), a conversation's messages (pages of 50, `endTime` for older ones; `fetchHistoryPage` is the same call for Keep full history), sending, editing and deleting messages, reactions (the `emotions` property), typing, read markers (`consumptionhorizons`, the `consumptionhorizon` and `isread` properties), pin/mute/hide (the `favorite`, `alerts` and `hidden` properties), new chats, titles and members.
- `https://teams.microsoft.com` (`TeamsHosts::teams`), Bearer token plus `X-Skypetoken`: the chats-and-teams summary (`/api/csa/api/v1/teams/users/me`, token for `chatsvcagg.teams.microsoft.com`), profiles by MRI (`/api/mt/<region>/beta/users/fetchShortProfile`), the calendar week (`/api/mt/<region>/v2.0/me/calendars/default/calendarView`) and people search for a new chat (`searchV2`; searching messages is local, `context/message-store.md`).
- `https://presence.teams.microsoft.com` (`TeamsHosts::presence`), Bearer token for that resource: presence of many people (`getpresence`, in batches of 650), registering this device (`/v1/me/endpoints/`), reporting activity, forcing an availability, publishing a status note (`context/presence-and-activity.md`).
- `https://as-prod.asyncgw.teams.microsoft.com` (`TeamsHosts::media`): a picture is created as an object, uploaded, then sent as a message that points at its view.
- Microsoft Graph, Bearer token for `graph.microsoft.com`: file upload (`FileUploader`), file download through the shares API, a new meeting, and calendar replies (`Backend`).
- Pictures: `AvatarCache` fetches profile pictures (`profilepicturev2`) with the spaces token; `MediaCache` attaches the skype token only to Microsoft's media hosts (`isProtectedImage`).

The chat service request also has `makeChatRequest`'s `Authorization: Bearer` branch for `TeamsTokens::chatBearer` and a `chatServiceBase` override; `Backend` sets neither, so the app uses the skype token and the regional host, and only `tst_teamsclient` points the client at a fake server (`setTokens`, `setHosts`; `testing-rules`).

A call made before the skype token exists fails at once with the message `missing chat token` (or `missing skypetoken` for pictures) and the same `errorOccurred`.

## How errors are reported

Every failed request emits `errorOccurred(context, httpStatus, message)`: `context` names the request (`authsvc`, `profile`, `conversations`, `messages`, `history`, `send`, `edit`, `delete`, `reaction`, `typing`, `read`, `reads`, `activity read`, `property <name>`, `new chat`, `topic`, `add member`, `remove member`, `teams and chats`, `profiles`, `calendar`, `search`, `image`, `presence`, `presence (device)`, `presence (activity)`, `status`, `status message`), `httpStatus` is 0 for a network error, and `message` is Qt's error text plus the first 200 bytes of the body. `Backend::onClientError()` decides what each means, in this order:

- `history` goes to the crawler, quietly (`keep-full-history-crawl`).
- Not yet connected (`Connection::isNotConnectedYet`) while the state is not `Connected`: ignored, because it is asked again once connected.
- A page fetched only for the search index is skipped quietly and the next chat is tried.
- `ChatExclusions::classifyError` picks out a chat we are no longer in (403 `AclCheckFailed`), read markers that could not be had, and the hide the service refuses; none of these is shown (`context/conversations.md`).
- A failed `status` re-reads the real presence; a failed `profile` still fetches the conversations; a 404 on `presence (activity)` registers the device again.
- `profiles` and `teams and chats` with no HTTP status (a dropped connection) are asked again up to twice, after 3 and 6 seconds.
- HTTP 401 on anything but `authsvc` shows "Chat session expired, renewing..." and runs `connectChat()` for a new skype token.
- While `Connecting`: `scheduleReconnect` (below). Otherwise the error is set as `errorMessage`, as `<context> (HTTP <status>): <message>`, and logged.

## Trouter, the push channel

`Backend` starts `Trouter` once, when the first skype token arrives (`onSkypeToken`), with a provider of spaces tokens. `Trouter::requestSession()` posts `https://go.trouter.teams.microsoft.com/v4/a?epid=<endpoint id>` for the connection info (`socketio`, `surl`, `connectparams`, `ccid`), gets a socket.io session id, and opens the websocket (`wss`, `X-Skypetoken`). The endpoint id is one UUID per installation, kept in QSettings `trouter/endpoint` and also used for presence.

On the `1::` frame it starts a 30-second ping, sends `user.authenticate` with a Bearer token and `user.activity`, and registers two apps with `https://teams.microsoft.com/registrar/prod/V2/registrations`: `NextGenCalling` (path `<surl>NGCallManagerWin`) and `TeamsCDLWebWorker` (path `surl`, the endpoint id as registration id). The channel counts as connected (`isConnected()`, `connectedChanged`) once the `TeamsCDLWebWorker` registration is accepted. Registrations live 86400 seconds and are repeated 10 seconds before; a `trouter.message_loss` event with new indicators registers again (repeats are ignored). When the socket closes, `Trouter` reconnects after 2, 4, 8 ... up to 120 seconds, starting from a fresh session request; the count restarts on a successful connection.

Frames (`TrouterFrames`): `1::` connected, `3:::{...}` a request from the server, `5:::{...}` an event. Each request is acknowledged first (`ackFrame`: its id, status 200, empty body) and then decoded: an outer gzip+base64 layer (announced by a header or recognized by the magic `H4sI`), then an inner `cp` (gzip+base64) or `gp` (base64) payload. `routeOf` sends it by the end of its URL: `/callAgent/` and `NGCallManagerWin` go to the call code (event 107 or 109 is an incoming call, `context/calls.md`), `/messaging` to `eventMessage` (only `EventMessage` bodies), and `TeamsUnifiedPresenceService` or `unifiedPresenceService` to `presence`. Details are logged under `omateams.trouter`.

## What the push does

`Backend::handleEvent()` takes the `EventMessage`: a new message in the Activity feed fetches that feed; typing and clear-typing events of the open chat set `typingText` (cleared after 6 seconds or by the message); any other new message starts a 300 ms timer (`m_eventSync`) that runs `sync()`, so a burst makes one sync; message, conversation and thread updates (edits, deletions, reactions, renames) refresh the open chat and its read horizons at once, and also start the sync timer. Presence pushes go to `handlePresence`.

`sync()` fetches the conversations changed since the last sync (`m_lastSyncMs` less a second of overlap), and on every third tick, while the window is in front, the open chat and its read horizons. `scheduleSync()` sets the next tick: 5 seconds in front and 30 in the background when Trouter is down, 30 and 120 when it is connected, so polling is only a safety net. Trouter connecting or dropping reschedules it, and the window coming to the front syncs at once and marks the open chat read. The skype token is renewed five minutes before it expires (`m_skypeRenewTimer` runs `connectChat`, which only replaces the token while `Connected`).

## Status line and reconnecting

`Connection` holds the decisions as pure functions (`tst_connection`). `Backend::updateConnection()` feeds them the state and flags and emits `connectionChanged` when `connectionStatus` or `loginPageShown` changes. `statusLine()` is empty when a session has ended (the banner speaks, `context/sign-in.md`) and once the chat list has been fetched; it is "Offline: trying to connect again..." when the last attempt failed; otherwise it is the backend's own status text while it connects ("Connecting...", "Loading profile...", "Loading conversations..."). `Main.qml` floats it over the chat list's bottom-left corner (`connection-status-overlay`), and the cached chat list is on screen under it all the while (`start-from-cache`).

`connectChat()` failing while `Connecting`, for a reason other than a lost session, calls `scheduleReconnect()`: it counts the attempt, marks the app offline and starts `m_reconnectTimer`, whose timeout runs `connectChat()` again. `Connection::retryDelaySecs` is 3, 5, 10 and 20 seconds, then every 30. The count, the offline flag and the timer are reset when a skype token arrives and the state becomes `Connected`; `stopSession()` (a lost session) also stops them, together with Trouter, the sync and presence timers and the tokens.

## Known gaps

- The offline status and the retry timer cover only connecting. Once `Connected`, losing the network does not show "Offline": later failed requests go to the error line, Trouter reconnects on its own backoff, and nothing in the window shows `backend.realtime` (`Trouter::isConnected`).
- No test starts a `Trouter`: `tst_trouterframes` covers the frames, gzip, routing and loss indicators, but the session request, the socket, the authentication and the registrations are not exercised.
