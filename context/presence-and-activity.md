# Presence and Activity

Everything about availability (the rings on avatars, the status menu, the tray's dot, the idle report) and the Activity feed (mentions, replies, reactions, missed calls), plus when the desktop notifications that depend on them are raised. The calendar has no file of its own and gets a short section at the end.

## Files

- `native/src/presenceinfo.h`, `native/src/presenceinfo.cpp`: `PresenceInfo`: icon name, color, words and the tray icon with the dot for a presence value.
- `native/src/backend.cpp`: `handlePresence`, `pollPresence`, `setMyAvailability`, `updateActivity`, idle detection (KIdleTime), `handleActivity`, `setActivityFilter`, `openActivityItem`, `markActivityItemsRead`, `markCurrentRead`, `notifyNewMessage`, `handleCalendar`, `scheduleReminders`.
- `native/src/teamsclient.cpp`: `fetchPresence`, `registerPresenceEndpoint`, `reportActivity`, `forceAvailability`, `publishNote`, `markActivityItemRead`.
- `native/src/chatparser.cpp`: `parseActivity`, `parseCalendar`, `reminderDelayMsecs`; `native/src/models.cpp`: `ActivityModel`, `CalendarModel`.
- `native/qml/PresenceAvatar.qml`: the round avatar with the ring; `native/qml/ConversationsPage.qml`: the status menu, the Activity and Calendar tabs.
- `native/data/omateams.notifyrc`: the notification events (`context/desktop-integration.md` lists them).

## Presence

Presence is a string per person (`m_presence`, MRI to availability): `Available`, `Busy`, `DoNotDisturb`, `BeRightBack`, `Away`, `Offline`, idle and in-a-call variants such as `AvailableIdle` and `InACall`, and others shown as they come. `Backend::presenceOf(mri)` reads it and `presenceRevision` bumps whenever any value changes, which is what QML bindings read to refresh (`{ backend.presenceRevision; return backend.presenceOf(mri) }`).

It arrives two ways. `pollPresence()` runs once a minute while connected (`m_presenceTimer`, started by `startPresencePolling()` as soon as the chat list and member profiles are known, so a failed profiles request does not leave the rings empty) and asks the presence service for every known person with an `8:` MRI plus yourself (`TeamsClient::fetchPresence`). And Trouter pushes carry presence too: its `presence` route emits the same array into the same `handlePresence()`, which stores any changed value, bumps the revision, emits `presenceChanged()` and schedules a save of the state cache.

The last known presence is kept in the saved state (`state.json`, key `presence`, `presenceToJson` and `presenceFromJson` in `native/src/statecache.cpp`) and loaded by `loadStateCache()`, so the rings show at once and the live values replace them (`cache-what-the-list-shows`). Sign-out clears it (`resetChatState`).

## Your own status

The sidebar's top row (`me` in `ConversationsPage.qml`) shows your avatar, name and status words, and clicking it opens `statusMenu`: Available, Busy, Do not disturb, Be right back, Away, Appear offline, a tick on the actual status, and "Status message…" (`status-menu-as-teams`). `Backend::setMyAvailability` accepts only those six values, shows the choice at once (writes `m_presence`, bumps the revision), then calls `TeamsClient::forceAvailability` and polls again when the service took it; if it refuses, `onClientError` with context `status` polls so the real status comes back. "Appear offline" sends `Offline` with the `OffWork` activity, which the service requires. `setStatusMessage` publishes the note (`publishNote`). The tray has the same six entries, wired in `main.cpp` (`context/desktop-integration.md`).

At connect the device is registered as an active Teams endpoint (`registerPresenceEndpoint`), otherwise you look offline. Idle detection uses KF6 KIdleTime: after 5 minutes without keyboard or mouse input anywhere on the desktop (not without the OmaTeams window in front) `m_systemIdle` becomes true, and input again clears it. `updateActivity()` then reports active or inactive, once per change (`m_reportedActive`), through `Trouter::sendActivity` and `TeamsClient::reportActivity`, and polls your own presence shortly after (`pollOwnPresence`) because the shown status otherwise waits for the next minute. A 404 on the activity report means the registration expired and registers the device again. The first report after registration always goes out.

## Looking at presence

`PresenceInfo` is for the tray and its menu: `presenceIcon` (a theme icon such as `user-online`), `presenceColor` (fixed colors; invalid only for an empty value, and an unknown value gets the busy color), `presenceText` (the words, translated, an unknown value as it is) and `iconWithPresence`, which paints a dot with a white ring in the icon's corner (the tray's overlay icons are too small to read), plus a bar for Do not disturb. `tst_presence` checks it pixel by pixel.

In the window, availability is Teams' dot in the corner of every avatar, or a thin ring around it when chosen in Settings (`presence-rings`, `avatar-settings`): `PresenceAvatar`'s `presenceStyle` follows `preferences.presenceStyle` (`dot`, the default as in Teams, or `ring`), and no use sets its own. With the dot the picture fills the avatar, and the dot is Teams' size: 40% of the avatar, flush in its corner, with an edge in the color behind it of 4.5% of the avatar, so the color is about 31% of it at any scale. The ring is drawn in `theme.presenceColor(presence)`; the picture is inset by the ring width plus a small gap even when there is no presence to show, so every avatar in a list is the same size. A person without a picture, or a group chat (no `mri`), gets initials on `theme.person(name)`; the color bindings read `theme.colors` so a theme switch recolors them (`context/window.md`). It is used in the sidebar, in message bubbles (yours at the right of your own messages when `preferences.showOwnAvatar` is on, `own-avatar-on-own-messages`; it is off by default, as in Teams, and your bubbles then sit where it would be) and in the person card. `PresenceUnknown` and empty show no ring.

## The Activity feed

Teams keeps the feed as a chat, `48:notifications` (`kActivityFeed`). It is fetched like any conversation, after the chat list loads and whenever Trouter pushes a new message in it, and `handleMessages` routes it to `Backend::handleActivity`. `parseActivity` reads each message's `properties.activity` JSON into an `ActivityItem` (type, who, a preview, the thread and message it is about, for a channel reply also its post (`sourceReplyChainId`), the time and the entry's own `isread`); the type becomes words ("mentioned you", "replied", "reacted 👍 to your message") and the thread resolves to a "Team › Channel" or group title for the "where" line. `handleActivity` keeps the full list in `m_allActivity`, applies the filter and lets `markCurrentRead()` run so an entry about the chat in front is seen already.

The Activity tab (`activityList`) lists `backend.activity`, an `ActivityModel`; its filter chips All, Mentions, Replies and Reactions set `backend.activityFilter` (`setActivityFilter` matches on the entry's type), and the tab's badge is `backend.activityUnread`. A click calls `openActivityItem` (`activity-opens-at-the-message`): it marks the entry read, opens its chat and jumps to the message it is about with `jumpToMessage` (`context/message-store.md`), so a reaction to an older message shows the stretch around it, outlined, and a channel reply opens its thread scrolled to the reply. That reads only the database: a message it does not have leaves the chat at the newest and emits `jumpMissed`, and the chat's header says "That message is not saved here yet: showing the newest" for six seconds; a channel reply the database lacks still opens its thread from `replyChainId`.

Read state is per entry (`activity-read-per-entry`): Teams' feed has a consumption horizon, but it does not clear individual entries, which come back unread at the next refresh. So `markActivityItemsRead(which)` marks each matching unread entry read in `m_allActivity`, sends `TeamsClient::markActivityItemRead` (its own `isread` flag) and calls `ActivityModel::markRead` on the shown model, in place (a new list destroyed the row being clicked and the chat did not open). It is reached three ways: "Mark all as read" (`markActivityRead`, which also moves the feed's horizon with `markRead`), clicking an entry or its notification (`openActivityItem`, through `markActivityItemRead`), and `markCurrentRead()`, which marks every entry whose `threadId` is the open conversation, however the chat was opened. `markCurrentRead()` does nothing unless the window is in front, and nothing while `awayFromNewest` (an older stretch is shown after a jump, `context/message-store.md`).

## Notifications

The notification events, their sounds, pictures and actions are in `context/desktop-integration.md`; this is when one is raised. `notifyNewMessage` is called for a message that is newer than what was synced, from someone else, in a chat not in front, and for a channel post only when it mentions you (Teams does the same); muted chats and Do not disturb skip it, and the log says so. A new unread Activity entry notifies once (`m_knownActivity`), except on the first load and when it was already read or Do not disturb is on; its Open action shows the window on the chat and calls `openActivityItem`, as a click in the tab does. Incoming-call notifications are in `context/calls.md`, meeting reminders below.

## Calendar

The Calendar tab shows one week at a time (`loadCalendarWeek(offset)`, Monday to Sunday, through `TeamsClient::fetchCalendar`). `parseCalendar` makes `CalendarEvent`s, and `CalendarModel` has a `day` role the list is sectioned by. A row opens the meeting's chat, and a Join button calls `Backend::joinMeeting` (a native call, `context/calls.md`). "New meeting" (`NewMeetingDialog`) creates a Teams meeting through Microsoft Graph and reloads the week. For the current week `scheduleReminders` sets one persistent notification per event five minutes before it starts (`reminderDelayMsecs`: none for a declined event, one already due or more than a week off), once per event id, with Join and Open chat actions. `Backend::respondToEvent` answers an invitation through Graph and updates the row.

## Known gaps

- Nothing in the QML calls `respondToEvent`, so invitations cannot be answered from the window.
- The calendar is loaded only when the Calendar tab is first shown (or started on it with `OMATEAMS_START_TAB=2`), so meeting reminders start only after that; none are scheduled from a fresh start until then.
