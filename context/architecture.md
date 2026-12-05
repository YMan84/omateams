# Architecture

Start here. OmaTeams is a personal fork of Kollega (`fork-of-kollega`): a native Microsoft Teams client for Omarchy (Arch Linux with Hyprland), for work and school accounts, written in C++ and plain Qt Quick (`qt-quick-rewrite`), drawn in the live Omarchy theme (`live-omarchy-theme`) and with no embedded browser in the app itself. It signs in the way Teams on the web does (`web-signin-helper`), talks to the Teams services directly and keeps a local cache and database so it opens at once (`start-from-cache`). Chats and channels, threads, reactions, files, pictures, presence, the calendar, the Activity feed, notifications, a tray icon and native calls (audio, camera and screen sharing) are in. Names are plain `omateams` (`rename-to-omateams`).

## Files

- `native/CMakeLists.txt`: the one CMake project (Qt 6 Quick with the Basic controls style, KF6, QtKeychain, GStreamer webrtcbin, QtSql, zlib). Everything but `native/src/main.cpp` is the static library `omateams_core`; the `omateams` app and every test executable link it, so the tests run the code the app runs (`testing-rules`).
- `native/src/main.cpp`: start-up and nothing else: the file log, the single-instance hand-over, the context properties, the tray wiring, raising the window.
- `native/src/backend.*`: `Backend`, the one object QML talks to; it owns the clients, models, stores and timers and holds the state machine (`context/sign-in.md`, `context/connection.md`).
- `native/src/oauth.*`, `websignin.*`, `signinhelper.*`, `native/signin/`: sign-in and tokens (`context/sign-in.md`).
- `native/src/teamsclient.*`, `trouter.*`, `trouterframes.*`, `connection.*`, `fileuploader.*`, `picturemessage.*`: the Teams services, the push channel, the connection status and file upload through Microsoft Graph (`context/connection.md`).
- `native/src/startrequest.*`, `chatrows.*`, `agentlauncher.*`, `desktopintegration.*`, `notifier.*`: one window per user, the launcher's chat list, "Ask agent", tray and start at login, notifications (`context/desktop-integration.md`).
- `native/src/content.*`, `chatparser.*`, `markdownhighlighter.*`: Teams HTML and chat service JSON to what the window shows, and the message box's highlighting (`context/messages.md`, `context/conversations.md`).
- `native/src/models.*`, `statecache.*`, `chatexclusions.*`: the list models, the saved chat list's JSON format, and the chats we cannot use (`context/conversations.md`).
- `native/src/messagestore.*`, `historycrawler.*`, `chatreader.*`, `native/read/`: the SQLite message database, search, the Keep full history crawl, and `omateams-read`, the read-only reader for agents (`context/message-store.md`).
- `native/src/emojicatalog.*`, `native/data/emoticons.json`, `native/tools/update-emoticons.py`: the emoji picker's list, learned quick reactions, and the script that refreshes the list (`context/emoji-and-reactions.md`).
- `native/src/presenceinfo.*`: presence icon, color, words and the tray icon with the dot (`context/presence-and-activity.md`).
- `native/omawarp/` (a submodule): omawarp, the operator's apps' shared base: `WarpTheme` (the Omarchy theme followed live, sizes and mixed colors), the components the interface is built from (`Glyph`, `IconButton`, `ListRow`, `Tab`, `InputField`, `TextBox`, `TextButton`, `PopupMenu`, `MenuEntry`, `MenuLine`, `ModalDialog`, `Banner`, `Divider`, `Spinner`, `ThemedList`, `ThemedScrollBar`, `SectionHeader`, `Placeholder`, `PageHeader`, `ThemedCombo`), `WheelScroll` and its `Scrolling` speed, and `Picker` (the palette). QML files `import Omawarp`; the module is a static plugin, imported in `theme.cpp`.
- `native/src/theme.*`, `preferences.*`, `demo.h`, `native/qml/`: OmaTeams' theme (omawarp's `WarpTheme` and the chat's own colors), the operator's settings, demo mode and the interface (`context/window.md`).
- `native/src/nativecall.*`, `callengine.*`, `calljson.*`, `sdpdialect.*`, `screencast.*`, `mediadevices.*`, `native/docs/calling-protocol.md`: native calls (`context/calls.md`).
- `native/src/avatarcache.*`, `mediacache.*`: profile pictures and message pictures downloaded on demand into the cache folder (see Where data lives).
- `native/call/`: `omateams-capture`, Teams web in a QtWebEngine window that records the calling protocol; a developer tool, built only with `-DBUILD_CALL_HELPER=ON`, never started by the app.
- `native/tests/`: the Qt Test suite, `fakeserver.h`, and `offer_dump.cpp` (`omateams-offer-test`, not built by default) (`context/tests.md`).
- `native/translations/`: upstream's eleven `.ts` files, compiled in by `qt_add_translations` and picked by the system locale; not maintained (`english-only`).
- `packaging/arch/PKGBUILD`: one Arch package that builds the working copy, for x86_64 and aarch64; the call plugins are optional dependencies (`arch-pkgbuild-from-checkout`, `calls-need-gstreamer-plugins`).
- `LICENSES/`: the licenses of what was copied in (omaci's theme, MIT, which now lives in omawarp).

## Programs

- `omateams` is the app: one process, one window, no browser engine. Closing the window hides it to the tray; the process keeps running so push, notifications and calls keep working.
- `omateams-signin` is a small QtWebEngine program the app starts only to sign in, and silently every few hours to renew a browser sign-in. It prints the return address of Microsoft's sign-in page on one line and exits (`web-signin-helper`).
- `omateams-capture` (`native/call/`) and `omateams-offer-test` (`native/tests/offer_dump.cpp`) are developer tools.
- Installing is in `build-instructions.md` (it puts the programs, the desktop file with an absolute `Exec` and the icon under `~/.local`), or through the PKGBUILD.

## How the pieces fit

`main()` builds `Theme`, `Preferences`, `Backend`, `DesktopIntegration` and `EmojiCatalog`, puts them on the QML engine's root context as `theme`, `preferences`, `backend`, `desktop` and `emojis`, and loads `qrc:/OmaTeams/qml/Main.qml`. `Backend` is also registered as an uncreatable QML type in the module `OmaTeams` so QML can name its `State` enum (`Backend.WaitingForCode`). QML only lays out and binds: what it shows comes from those five objects and the models `backend` hands out (`conversations`, `messages`, `thread`, `channels`, `activity`, `calendar`, `chatHits`).

`Backend` owns the `OAuth`, `TeamsClient` and `Trouter`, the models, the `MessageStore` and `HistoryCrawler`, the picture caches, `FileUploader`, `NativeCall` and `ScreenCastPortal`, and the timers. The clients are plain request/answer objects that emit signals; the decisions (what to ask next, what to show, what to notify) are in `Backend`, and the logic that does not need the network is pulled into pure modules (`Connection`, `Content`, `ChatParser`, `StateCache`, `ChatExclusions`, `TrouterFrames`) so tests reach it. `Backend::State` is `Starting`, `SignedOut`, `WaitingForCode`, `Connecting`, `Connected`; `Backend::updateConnection()` turns it, with the offline and session-ended flags, into `connectionStatus`, `loginPageShown` and `sessionEnded`.

Start-up: the saved chat list is read (`loadStateCache`), the database is opened, `OAuth::loadStoredSession()` reads the keychain, and with a session `connectChat()` runs in the background while the cached list is already on screen (`start-from-cache`, `reopen-last-conversation`). `connectChat` gets a skype token, which starts Trouter, registers this device for presence and fetches who we are, then the conversations; `handleConversations` marks the list loaded and starts the sync timer, and the names, members and teams are fetched once per session.

Everything is English: source strings go through `qsTr()` and `tr()`, and the translations are kept as they are and not maintained (`english-only`). Nothing in the protocol is invented: endpoints and fields come from purple-teams, Teams web captures and code, and OST's source as a reference only (`protocol-from-known-sources`).

## Where data lives

- Cache, `~/.cache/omateams/omateams/` (Qt's `CacheLocation` for organization and application `omateams`): `state/state.json` (the saved chat list, `context/conversations.md`), `state/chats.tsv` (the launcher's chats), `avatars/` (profile pictures, refreshed after a week, with an empty `.none` file for people without one), `media/` (message pictures, named by the SHA-1 of their address) and `omateams.log` (everything logged, rotated at 5 MB with one older copy `.1`).
- `~/.local/share/omateams/omateams/messages.db`: every message fetched, mode 600, kept across restarts and deleted on sign-out (`sqlite-message-store`).
- Settings, QSettings at `~/.config/omateams/omateams.conf`: the scroll speed, thread width and last open conversation, and `agent/command` ("Ask agent", written by hand) (`Preferences`), `chatList/channels`, `trouter/endpoint` (this installation's push endpoint id), `emojiUsage`, and the chosen microphone, speaker and camera.
- The refresh token: the system keychain, service `omateams`, key `refresh_token` (`context/sign-in.md`).
- The sign-in helper's own web profile (the Microsoft session) under `~/.local/share/omateams-signin` and `~/.cache/omateams-signin`.
- `~/.config/autostart/omateams.desktop` (start at login) (`context/desktop-integration.md`), and `~/.config/omateams/settings.ini`, omawarp's settings: the scroll speed and the notification sound, with a chosen sound file copied beside it (`context/window.md`).

`Backend::logout()` deletes the keychain entry, the helper's session, the whole `state/` folder and the database, and clears the in-memory state (`context/sign-in.md`).

## Environment variables

`OMATEAMS_SIGNIN=device` brings the device code sign-in back; `OMATEAMS_SHOWCASE=<folder>` is showcase mode, the app on a made-up company with no network or account (`context/showcase.md`, with `OMATEAMS_SHOWCASE_SCENE` and `OMATEAMS_SHOWCASE_THEME`); `OMATEAMS_DEMO=1` is demo mode, and `OMATEAMS_SCREENSHOT=<file.png>` (with `OMATEAMS_SCREENSHOT_DELAY`) saves a picture of the window and quits; a run with either is not the one window per user (`context/window.md`). `OMATEAMS_START_TAB` is the tab the window opens on, by its name (`chats`, `activity`, `teams`, `calendar`) or its place in the bar (0 to 3); `OMATEAMS_AUTOTEST=1` runs an unattended test call once push is up; `OMATEAMS_CAMERA` picks the camera. The test-only variables are in `context/tests.md`, and `OMATEAMS_TEST_SHARE_SOURCE` is in `context/calls.md`. Protocol detail is logged through the categories `omateams.oauth` and `omateams.trouter` (`QT_LOGGING_RULES="omateams.trouter.debug=true"`); the call engine logs a `stats` line every 5 seconds.

## Map to the other context files

What each file covers is one line in the table in `CLAUDE.md`; here is which decisions explain each.

- `context/sign-in.md`: sign-in, tokens, silent renewal, sign-out (`web-signin-helper`, `silent-renewal-before-login`, `keep-session-across-rename`, `start-from-cache`).
- `context/connection.md`: the Teams services, push, the status line and retries (`protocol-from-known-sources`, `start-from-cache`, `connection-status-overlay`).
- `context/desktop-integration.md`: the single window, the launcher's chats file, tray, notifications (`one-window-per-user`, `launcher-chats-file`).
- `context/conversations.md`: the chat list and its saved copy (`channels-among-chats`, `chats-we-cannot-use`, `cache-what-the-list-shows`, `reopen-last-conversation`, `chat-search-behind-button`).
- `context/messages.md`: parsing, drawing and writing messages (`teams-quotes-and-code`, `full-resolution-viewer`, `floating-message-box`, `markdown-message-box`, `own-avatar-on-own-messages`, `messages-in-written-order`, `channel-post-order-by-activity`).
- `context/message-store.md`: the database, the history crawl, search (`sqlite-message-store`, `trigram-search`, `keep-full-history-crawl`, `ctrl-f-searches-database`, `jump-to-message`).
- `context/emoji-and-reactions.md`: reactions and the emoji picker (`reactions-as-chips`, `organization-emoji-pictures`, `emoji-picker-teams-list`, `learned-quick-reactions`).
- `context/window.md`: the window's layout, theme and components (`qt-quick-rewrite`, `live-omarchy-theme`, `no-idle-redraw`, `scroll-speed-setting`, `resizable-thread-column`, `focused-field-line`).
- `context/presence-and-activity.md`: presence, the Activity feed, the calendar (`presence-rings`, `status-menu-as-teams`, `activity-read-per-entry`).
- `context/calls.md`: native calls and screen sharing (`calls-need-gstreamer-plugins`, `call-sources-fail-alone`, `call-bar-end-states`).
- `context/tests.md`: the test suite and its traps (`testing-rules`).

How the project is worked on (a branch per change, the fork's relation to upstream, packaging) is in `branch-per-change`, `fork-of-kollega`, `rename-to-omateams` and `arch-pkgbuild-from-checkout`.
