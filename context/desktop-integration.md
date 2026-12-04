# Desktop integration

How OmaTeams fits the desktop: one window per user that other starts talk to, raising that window through Hyprland, the chat list the operator's atom launcher reads for its `ot` command, "Ask agent", the tray icon and start at login, and desktop notifications.

## Files

- `native/src/instance.h`, `instance.cpp`: `Instance`, one window per user over a local socket (adapted from Omabraid's).
- `native/src/main.cpp`: `--open-chat`, the hand-over, `raise()` (Hyprland), the wiring between `Backend` and `DesktopIntegration`.
- `native/src/chatrows.h`, `chatrows.cpp`: `chatRows()`, the text of the launcher's chat list; `Backend::writeChatRows` writes it.
- `native/src/agentlauncher.h`, `agentlauncher.cpp`: `Agent::start`, the command "Ask agent" runs; `Backend::askAgent` calls it.
- `native/src/desktopintegration.h`, `desktopintegration.cpp`: `DesktopIntegration` (QML's `desktop`): tray icon and menu, unread badge, start at login, installing the notification events file.
- `native/data/omateams.notifyrc`: the notification events (popup and sound per event); `native/data/omateams.desktop.in`: the menu entry.
- `native/src/backend.cpp`: every `KNotification` (`notifyNewMessage`, the incoming call, `notifyDownloaded`, the Activity and reminder notifications) and `setNotificationPicture`.

## One window per user

`Instance` listens on a local socket named `omateams-<USER>` (`UserAccessOption`; a socket left by a crashed window is replaced). A request is one short line, either `show` or `open-chat <conversation id>`; anything else does nothing. `Instance::handOver()` connects, writes the line and hangs up; it returns false when nothing is listening (`one-window-per-user`).

`main()` reads `--open-chat <id>` and calls `handOver("show")` or `handOver("open-chat <id>")` right after creating the `QApplication`; when a window answers, this process ends with status 0 before anything else starts. Otherwise it becomes the window: it opens the log, loads the interface, and calls `instance.listen()`. `showRequested` makes `raise()` run; `chatRequested(id)` emits `Backend::openConversationRequested(id)` and then raises. A start with `--open-chat` and no window running emits the same signal once the event loop runs, so the chat opens as soon as the window is up. `Main.qml`'s `onOpenConversationRequested` shows, raises and activates the window, selects the conversation and opens its chat; notifications use the same signal. A screenshot run or demo mode neither hands over nor listens, so it is a separate window on purpose (`context/window.md`).

## Raising the window

Wayland does not let an app take focus on its own, so `raise()` in `main.cpp` shows the window and calls `raise()` and `requestActivate()`, then asks the compositor: `hyprctl dispatch 'hl.dsp.focus({ window = "class:^(omateams)$" })'`, the form Hyprland 0.56 reads (Lua). If that exits non-zero it runs the plain `hyprctl dispatch focuswindow class:^(omateams)$` of older versions, detached. The class is `omateams` because `main()` sets the desktop file name. Without `hyprctl` in `PATH` only the Qt calls run.

Closing the window hides it (`Main.qml`'s `onClosing`, while `desktop.trayAvailable`) and `main()` turns `quitOnLastWindowClosed` off, so push, notifications and calls keep working; the tray's Quit ends the app. The window title carries the unread count, `(N) OmaTeams`.

## The launcher's chat list

`Backend::writeChatRows()` writes `<cache>/state/chats.tsv` (`~/.cache/omateams/omateams/state/chats.tsv`) (`chatRowsPath()`) for the atom launcher's `ot` command, which opens a pick with `omateams --open-chat <id>` (`launcher-chats-file`); `omateams-read` takes its titles from it too (`context/message-store.md`). `chatRows()` makes one line per chat, `title<TAB>last message<TAB>unread mark<TAB>conversation id`, in the chat list's order (pinned first, then the newest); then the channels that are not among the chats as `Team › Channel`, newest first, with their last message where known (`m_channelPreviews`). The unread mark is `●`. Tabs and line breaks inside a field become spaces and runs of spaces collapse. Chats we are no longer in are left out (`context/conversations.md`).

The file follows the models: any change to the conversations or the channels (reset, data change, rows inserted, removed or moved) restarts a short timer (`m_chatRowsTimer`), so a burst makes one write. The text is compared with what was last written and skipped when equal; it is written through a `QSaveFile` so the launcher never reads half a file. Demo mode writes nothing.

## Ask agent

A chat's header has an "Ask agent" button (`askAgentButton` in `ChatPage.qml`) when `agent/command` is set in the settings file (`Preferences::agentCommand`, read at start; empty hides it) (`agent-command-setting`). A click calls `backend.askAgent(command)`, which hands `Agent::start` the open conversation's id and title, the open channel thread's id (if any) and the message database's path (`Backend::storePath`). `Agent::start` splits the command with `QProcess::splitCommand` (double quotes group words; single quotes are not special), turns a leading `~/` into the home folder, and starts it detached in the home folder with no shell, adding `OMATEAMS_CHAT_ID`, `OMATEAMS_CHAT_TITLE`, `OMATEAMS_DB` and, only with a thread open, `OMATEAMS_THREAD_ID` to the app's environment (an inherited `OMATEAMS_THREAD_ID` is removed). A program that cannot be started, or no chat open, comes back as a message shown under the chat's title for a few seconds (`page.notice`); what the command does afterwards is its own.

The agent reads the conversation with `omateams-read` (`context/message-store.md`), as far back as the work needs. Nothing here writes to Teams, and nothing for an agent may.

## Tray and start at login

`DesktopIntegration` makes a `KStatusNotifierItem` (id `omateams`, category Communications). Its standard actions give Quit, and clicking the icon shows or hides the associated window (`setWindow`). A Status submenu at the top of the menu has the six choices Available, Busy, Do not disturb, Be right back, Away and Appear offline; picking one emits `availabilityRequested`, which `main()` connects to `Backend::setMyAvailability` (`context/presence-and-activity.md`). `setPresence()` puts the presence dot on the icon (`PresenceInfo::iconWithPresence`), ticks the matching entry and updates the tooltip; `main()` feeds it from `Backend::presenceChanged` and `selfChanged`. `setUnreadCount()` switches the item to the needs-attention state while any chat is unread, adds "N unread chats" to the tooltip, and sends the Unity `LauncherEntry` D-Bus update that task managers read for a badge.

Start at login is the file `~/.config/autostart/omateams.desktop`: `startAtLogin` is whether it exists, and `setStartAtLogin(true)` writes it with `Exec` set to the absolute path of the running binary, so it also works from a build folder. The chat list's menu toggles it (`desktop.startAtLogin`). The constructor also moves autostart entries written under earlier app ids to the current one and removes the old `ac-teams-native.notifyrc` (`keep-session-across-rename`).

## Notifications

Every notification is a `KNotification` with component `omateams`; the events are declared in `omateams.notifyrc`, which is compiled into the app and copied by the `DesktopIntegration` constructor to `~/.local/share/knotifications6/omateams.notifyrc` whenever it differs (the install also puts it in the system `knotifications6` folder). Each event is `Popup|Sound` with a sound from the Ocean sound theme (the `ocean-sound-theme` optional dependency), except `incomingCall`, which is popup only because the app plays the ringtone.

- `newMessage` and `mention` (`Backend::notifyNewMessage`): title is the chat, text its preview, default action "Open" emits `openConversationRequested`. Skipped for a muted chat and while the own presence is Do not disturb. A channel post notifies only when it mentions us. When a message counts as new is in `context/presence-and-activity.md`.
- `incomingCall`: persistent, critical urgency, actions "Answer" (the default) and "Decline"; closed when the call is no longer incoming (`context/calls.md`).
- `downloadDone` (`notifyDownloaded`): actions "Open" (the file) and "Show in folder"; downloads go to the standard Downloads folder under a name that does not overwrite.
- `reminder`: a meeting about to start, persistent, with "Join" and "Open chat".
- `activity`: a new unread Activity entry, default action "Open" (not while in Do not disturb).

`setNotificationPicture()` puts the person's cached profile picture on a notification when `AvatarCache` already has it; it never waits for a download. The picture cache, `avatars/` under the cache folder, is described in `context/architecture.md`.

## Known gaps

- `tst_desktopintegration` covers only the autostart entry (the move from an earlier id, switching off); the tray, the badge, the notifications, `raise()` and the `hyprctl` fallback have no test. `Instance` and `chatRows` are tested (`tst_instance`, `tst_chatrows`).
