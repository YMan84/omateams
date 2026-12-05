# Desktop integration

How OmaTeams fits the desktop: one window per user that other starts talk to, raising that window through Hyprland, the chat list the operator's atom launcher reads for its `ot` command, "Ask agent", the tray icon and start at login, and desktop notifications.

## Files

- `native/omawarp/src/instance.*`, `hyprland.*`, `autostart.*`, `native/omawarp/tray/tray.*`: omawarp's `Instance` (one window per user), `Hyprland::raise`, `Autostart` and `Tray`, which OmaTeams uses as they are (read their headers; change them in `~/Git/omawarp-framework`).
- `native/src/startrequest.h`, `startrequest.cpp`: what a start asks the open window (`fromArguments`) and what the window makes of a request (`chatToOpen`, `isUnderstood`, `isConversationId`).
- `native/src/main.cpp`: `--open-chat`, the hand-over, acting on a request and raising, the wiring between `Backend` and `DesktopIntegration`.
- `native/src/chatrows.h`, `chatrows.cpp`: `chatRows()`, the text of the launcher's chat list; `Backend::writeChatRows` writes it.
- `native/src/agentlauncher.h`, `agentlauncher.cpp`: `Agent::start`, the command "Ask agent" runs; `Backend::askAgent` calls it.
- `native/src/desktopintegration.h`, `desktopintegration.cpp`: `DesktopIntegration` (QML's `desktop`): the tray icon (omawarp's `Tray`) with its Status submenu and the presence and unread chats drawn into the icon, the task bar badge, start at login (omawarp's `Autostart`), installing the notification events file.
- `native/data/omateams.notifyrc`: the notification events (popup and sound per event); `native/data/omateams.desktop.in`: the menu entry.
- `native/src/backend.cpp`: every `KNotification` (`notifyNewMessage`, the incoming call, `notifyDownloaded`, the Activity and reminder notifications) and `setNotificationPicture`.

## One window per user

omawarp's `Instance` listens on a local socket named `omateams-<USER>` (the application name and the user; `UserAccessOption`; a socket a crashed window left is replaced, one a window still answers on is left alone). A request is a list of lines: empty to show the window, or `{"open-chat", <conversation id>}`. `Instance::handOver()` sends it and returns false when nothing is listening (`one-window-per-user`).

`main()` makes the request from its arguments (`StartRequest::fromArguments`: `--open-chat <id>`, or nothing) and hands it over right after creating the `QApplication`; when a window answers, this process ends with status 0 before anything else starts. Otherwise it becomes the window: it opens the log, loads the interface, and calls `instance.listen()`. The window checks every request where it acts on it: `StartRequest::isUnderstood` takes an empty one or an `open-chat` whose id is a Teams conversation id (`isConversationId`: digits and a colon, then letters, digits and `@ . _ : -`, at most 512 characters), and anything else is logged and ignored. An `open-chat` emits `Backend::openConversationRequested(id)`; either way `Hyprland::raise` brings the window up. A start with a valid `--open-chat` and no window running emits the same signal once the event loop runs, so the chat opens as soon as the window is up. `Main.qml`'s `onOpenConversationRequested` shows, raises and activates the window, selects the conversation and opens its chat; notifications use the same signal. A screenshot run or demo mode neither hands over nor listens, so it is a separate window on purpose (`context/window.md`).

## Raising the window

Wayland does not let an app take focus on its own, so omawarp's `Hyprland::raise(window)` shows the window and calls `raise()` and `requestActivate()`, then asks Hyprland, over its request socket with no `hyprctl` started, to focus the window of this process by its pid (the Lua form of Hyprland 0.56, and the older form when that is not understood). Outside Hyprland only the Qt calls run.

Closing the window hides it while the tray icon is in a tray (omawarp's `Tray`, below), so push, notifications and calls keep working; the tray's Quit ends the app. Without a tray, closing the window ends the app. The window title carries the unread count, `(N) OmaTeams`.

## The launcher's chat list

`Backend::writeChatRows()` writes `<cache>/state/chats.tsv` (`~/.cache/omateams/omateams/state/chats.tsv`) (`chatRowsPath()`) for the atom launcher's `ot` command, which opens a pick with `omateams --open-chat <id>` (`launcher-chats-file`); `omateams-read` takes its titles from it too (`context/message-store.md`). `chatRows()` makes one line per chat, `title<TAB>last message<TAB>unread mark<TAB>conversation id`, in the chat list's order (pinned first, then the newest); then the channels that are not among the chats as `Team › Channel`, newest first, with their last message where known (`m_channelPreviews`). The unread mark is `●`. Tabs and line breaks inside a field become spaces and runs of spaces collapse. Chats we are no longer in are left out (`context/conversations.md`).

The file follows the models: any change to the conversations or the channels (reset, data change, rows inserted, removed or moved) restarts a short timer (`m_chatRowsTimer`), so a burst makes one write. The text is compared with what was last written and skipped when equal; it is written through a `QSaveFile` so the launcher never reads half a file. Demo mode writes nothing.

## Ask agent

A chat's header has an "Ask agent" button (`askAgentButton` in `ChatPage.qml`) when `agent/command` is set in the settings file (`Preferences::agentCommand`, read at start; empty hides it) (`agent-command-setting`). A click calls `backend.askAgent(command)`, which hands `Agent::start` the open conversation's id and title, the open channel thread's id (if any) and the message database's path (`Backend::storePath`). `Agent::start` splits the command with `QProcess::splitCommand` (double quotes group words; single quotes are not special), turns a leading `~/` into the home folder, and starts it detached in the home folder with no shell, adding `OMATEAMS_CHAT_ID`, `OMATEAMS_CHAT_TITLE`, `OMATEAMS_DB` and, only with a thread open, `OMATEAMS_THREAD_ID` to the app's environment (an inherited `OMATEAMS_THREAD_ID` is removed). A program that cannot be started, or no chat open, comes back as a message shown under the chat's title for a few seconds (`page.notice`); what the command does afterwards is its own.

The agent reads the conversation with `omateams-read` (`context/message-store.md`), as far back as the work needs. Nothing here writes to Teams, and nothing for an agent may.

## Tray and start at login

`DesktopIntegration` makes omawarp's `Tray`, Qt's own tray icon, which Omarchy's bar shows (`setWindow` hands it the window): a left click shows and raises the window, or hides it when it is in front; closing the window only hides it while the icon is in a tray; Quit is the menu's last entry. Above it, a Status submenu (`tray->addMenu`) has the six choices Available, Busy, Do not disturb, Be right back, Away and Appear offline; picking one emits `availabilityRequested`, which `main()` connects to `Backend::setMyAvailability` (`context/presence-and-activity.md`). `setPresence()` ticks the matching entry; `main()` feeds it from `Backend::presenceChanged` and `selfChanged`. The tray has no "needs attention" state, so `trayIcon(presence, unread)` draws both into the icon's pixels at every size the bar may ask for: the presence dot at the bottom right (`PresenceInfo::iconWithPresence`) and, while any chat is unread, a red dot (Teams' notification red, whatever the theme) at the top right. The tooltip is `OmaTeams · <presence> · N unread chats`. `setUnreadCount()` also sends the Unity `LauncherEntry` D-Bus update that task managers read for a badge.

Start at login is omawarp's `Autostart`: the file `~/.config/autostart/omateams.desktop` (the desktop file name), `startAtLogin` is whether it exists, and turning it on writes it with `Exec` set to the absolute path of the running binary, `Name` the application's display name (`OmaTeams`) and `Icon` the desktop file name. The chat list's menu and the palette toggle it (`desktop.startAtLogin`). The constructor also moves autostart entries written under earlier app ids to the current one and removes the old `ac-teams-native.notifyrc` (`keep-session-across-rename`).

## Notifications

Every notification is a `KNotification` with component `omateams`; the events are declared in `omateams.notifyrc`, which is compiled into the app and copied by the `DesktopIntegration` constructor to `~/.local/share/knotifications6/omateams.notifyrc` whenever it differs (the install also puts it in the system `knotifications6` folder). Each event is `Popup|Sound` with a sound from the Ocean sound theme (the `ocean-sound-theme` optional dependency), except `incomingCall`, which is popup only because the app plays the ringtone.

- `newMessage` and `mention` (`Backend::notifyNewMessage`): title is the chat, text its preview, default action "Open" emits `openConversationRequested`. Skipped for a muted chat and while the own presence is Do not disturb. A channel post notifies only when it mentions us. When a message counts as new is in `context/presence-and-activity.md`.
- `incomingCall`: persistent, critical urgency, actions "Answer" (the default) and "Decline"; closed when the call is no longer incoming (`context/calls.md`).
- `downloadDone` (`notifyDownloaded`): actions "Open" (the file) and "Show in folder"; downloads go to the standard Downloads folder under a name that does not overwrite.
- `reminder`: a meeting about to start, persistent, with "Join" and "Open chat".
- `activity`: a new unread Activity entry, default action "Open" (not while in Do not disturb).

`setNotificationPicture()` puts the person's cached profile picture on a notification when `AvatarCache` already has it; it never waits for a download. The picture cache, `avatars/` under the cache folder, is described in `context/architecture.md`.

## Known gaps

- `tst_desktopintegration` covers the autostart entry (the move from an earlier id, switching off), the tray's Status submenu above Quit and what picking an entry asks for, and the presence and unread dots and the tooltip; it runs with a dead session bus address, so its icon never reaches the bar. The badge and the notifications have no test. Requests are tested in `tst_startrequest` (through omawarp's `Instance`), `chatRows` in `tst_chatrows`; omawarp's own tests cover `Instance`, `Hyprland::raise`, `Autostart` and `Tray`.
