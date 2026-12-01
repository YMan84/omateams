# OmaTeams: native Microsoft Teams client for Omarchy (work accounts)

OmaTeams is a personal fork of Kollega (https://github.com/andreacimino/kollega, GPL-3.0-or-later,
by Andrea Cimino), renamed on 2026-11-30. `origin` is upstream and its `develop` branch is kept as
it is for cherry-picks; this fork's branch is `main` and is never pushed. Upstream's C++ patches
apply after the same name substitutions as the rename commit (`Kollega` to `OmaTeams`, `kollega`
to `omateams`, `KOLLEGA` to `OMATEAMS`, `io.github.andreacimino.kollega` to `omateams`).

Goal: a **native Qt Quick client** for a work/school Teams account, with the normal
Microsoft sign-in and every function the official client has, calls included, without any
embedded browser (the only WebEngine code left is the optional protocol recorder). Memory and speed are the point: the app runs at ~120 MB where Teams web
uses ~1 GB.

Everything is in English: chat with the developer, code, comments, commit messages, documentation
and the interface's source strings. User-visible text goes through `qsTr()` (QML) or
`tr()` (C++). The developer only uses English: the translations upstream made
(`native/translations/omateams_<lang>.ts`, 11 languages, compiled in by `lrelease`) are kept
as they are, but are not maintained. Do not translate new or changed strings, and do not run
`update_translations` as part of a change: a string missing from a language shows in English
there. No test checks the translations.

## Layout

- `native/`: the client (CMake, Qt 6.12 Quick with the Basic controls style, KF6 Notifications / StatusNotifierItem,
  QtKeychain, GStreamer webrtcbin). Build: `cmake -S native -B native/build && cmake --build
  native/build`; install for the menu/badge: `cmake --install native/build --prefix ~/.local`.
  - `src/oauth.*`: device-code sign-in (purple-teams' client id), token refresh per resource,
    refresh token in the keychain.
  - `src/teamsclient.*`: chat service (`<region>.ng.msg.teams.microsoft.com`, skypetoken),
    CSA chats/teams summary, profiles, presence, calendar, search, files.
  - `src/trouter.*`: push channel (socket.io v1 websocket): messages, presence, call events
    (`NGCallManagerWin`), and the call callbacks (`callAgent/...`).
  - `src/nativecall.*` + `src/callengine.*`: native calls (audio, camera, screen sharing),
    see `native/docs/calling-protocol.md`; `src/screencast.*`: the ScreenCast portal.
  - `tests/offer_dump.cpp` (`omateams-offer-test`): prints the SDP offer and runs the
    camera without calling anyone; the way to check the media pipeline. `loop` runs a call
    between two engines in one process; `share-error` checks that a failing screen share stops
    only the share (a GStreamer error from the camera or share bin is not a call error, and one
    from a bin already taken off is ignored: `CallEngine::handleError`).
  - `src/backend.*`: state, notifications, everything QML sees as `backend`.
  - `src/content.*`: Teams message HTML to text/rich text, files (pure functions);
    `src/chatparser.*`: chat service JSON to conversations, messages, reactions, team channels,
    calendar events and the activity feed (a `SelfContext` carries who we are and the known people); `src/models.*`: the list models;
    `src/statecache.*`: the local cache's JSON format (the chat list; the messages' old format, imported once);
    `src/messagestore.*`: every message fetched, in SQLite (`~/.local/share/omateams/omateams/messages.db`,
    mode 600, deleted on sign-out), with no cap, a channel's posts and replies side by side (`root_id`), and
    FTS5 trigram search; opening a conversation and scrolling up offline read from it;
    `src/markdownhighlighter.*`: colors the message box's plain text as `textToHtml` will send it (code
    blocks, `code`, web addresses); `textToHtml` sends a ``` block in Teams' own code-block format
    (`codeBlockHtml`: the CodeBlockEditor paragraph and `<pre class="language-…">`) and web addresses as links;
    `src/emojicatalog.*`: the emoji picker's list, Teams' own (`data/emoticons.json`, refreshed by
    `tools/update-emoticons.py`, so reactions go out with ids every Teams client shows), its search, and
    the quick reactions learned from use (`EmojiUsage`: points fading by half in 30 days, Teams'
    defaults with a head start, kept in QSettings `emojiUsage`); QML sees it as `emojis`, and
    `qml/EmojiPicker.qml` is the one picker of the window (`app.pickEmoji`), for reactions and the message box;
    `src/historycrawler.*`: "Keep full history" (the open chat's ⋮ menu): one page of 25 every 10 seconds
    while connected, back to the first message, new ones caught up every 5 minutes, failures waiting 1 to
    10 minutes; how far each conversation is whole (`HistoryState`, the `history` table) survives a restart,
    and scrolling up within it reads the database; Ctrl+F in a chat searches all of that chat in the
    database (`MessageStore::searchConversation`, `Backend::runChatSearch`, the `chatHits` model),
    and a reply found opens its thread from the database (`refreshThread`); a hit's "Show in chat"
    (`Backend::jumpToMessage`) shows the stretch of history around it from the database
    (`awayFromNewest`: newest pages are kept but not merged into the view, scrolling down runs
    `loadNewer`, "Jump to newest" goes back); `src/trouterframes.*`: Trouter's frames,
    gzip bodies and routing; `src/calljson.*`: SDP, media links, roster streams, call end text, the incoming call notification and the attach answer;
    `src/sdpdialect.*`: the SDP translation to and from Microsoft's dialect;
    `src/presenceinfo.*`: presence icon, colour, words and the tray icon with the dot;
    `src/mediadevices.*`: microphones, speakers, cameras and the choice kept in QSettings.
    Everything but `main.cpp` is the static library `omateams_core`, linked by the app and the tests.
  - `src/theme.*`: the Omarchy theme followed live (copied from omaci, MIT, notice in
    `LICENSES/omaci-MIT.txt`): the palette of `~/.local/state/omarchy/current/theme/colors.toml`,
    the desktop's font and text size, Hyprland's rounding, and the spacing, sizes and chat colors
    derived from them. QML sees it as `theme`; a theme switch recolors the window at once.
  - `src/instance.*`: one window per user (from Omabraid): a second start hands "show" or
    "open-chat <id>" (`omateams --open-chat <id>`) to the running window over a local socket and
    ends; `main.cpp` raises the window through Hyprland. `src/chatrows.*`: the chats the
    operator's atom launcher lists for its `ot` command, kept in `<cache>/state/chats.tsv`.
  - `qml/`: the interface in plain Qt Quick (no Kirigami): `Main.qml` lays out the chat list, the
    chat and a thread as columns that fold to one on a narrow window. Everything is drawn from
    `theme`, never a fixed color or size: the controls are the small components beside it
    (`IconButton`, `TextButton`, `InputField`, `TextBox`, `PopupMenu`/`MenuEntry`, `ModalDialog`,
    `Banner`, `Placeholder`, `PageHeader`, `ListRow`, `ThemedList`, `ThemedCombo`), and icons are
    glyphs of the theme's Nerd Font named in `Icons.js` (`Glyph`). A binding that calls a theme
    function (`theme.person()`, `theme.presenceColor()`) also reads `theme.colors`, or it does not
    follow a theme switch. The window must start without a QML warning (`tst_window` fails on one).
    Every list scrolls through `WheelScroll` (from Omabraid): the touchpad's pixels or the wheel's
    lines times `preferences.scrollSpeed` (×4 to start, chosen in Settings), with no momentum.
  - `call/`: `omateams-capture`, Teams web in a QtWebEngine window, a developer tool only
    (`-DBUILD_CALL_HELPER=ON`): `--capture` records the calling protocol. The app never
    starts it.

## Tests: the regression suite

Qt Test executables in `native/tests/` (`tst_content`, `tst_chatparser`, `tst_models`,
`tst_statecache`, `tst_trouterframes`, `tst_calljson`, `tst_sdpdialect`, `tst_caches`, `tst_teamsclient`, `tst_oauth`, `tst_websignin`, `tst_signinhelper`, `tst_fileuploader`, `tst_composer`, `tst_presence`, `tst_mediadevices`, `tst_settingspage`, `tst_imageviewer`, `tst_theme`, `tst_connection`, `tst_preferences`, `tst_messagestore`, `tst_historycrawler`, `tst_emojicatalog`, `tst_markdownhighlighter`, `tst_window`, `tst_desktopintegration`, `tst_callengine` (opt-in), `tst_backendlogic`, `tst_demo`, plus `qml_syntax`; see `native/tests/README.md`), run by ctest; built by default:

    cmake -S native -B native/build && cmake --build native/build
    ctest --test-dir native/build --output-on-failure

Coverage (gcovr), in its own build directory because it changes the compiler flags:
`cmake -S native -B native/build-coverage -DBUILD_TESTING=ON -DOMATEAMS_COVERAGE=ON` then
`cmake --build native/build-coverage --target coverage`; the report is
`native/build-coverage/coverage/index.html`, the summary `coverage/summary.txt`.

- Run the tests before saying a change is done; a red test is never weakened, skipped or
  deleted to make it pass.
- Every bug fix comes with a test that fails without the fix (the unclosed `<b>` after a
  mention was found this way).
- New logic that does not need the network goes into a pure function or module (like
  `content.cpp`) and gets its `tst_<module>.cpp`; one slot per behaviour, named after it.
  Two things moc misreads in a test file, and then silently drops the whole test class (the
  executable fails to link on its vtable): a `\"` inside a raw string literal, and a `//`
  inside one (it is taken for a comment and the rest of the line disappears, braces
  included). Build such JSON with `QJsonObject`, or keep the raw string alone on its line.
  Network clients are tested against `FakeServer` (`native/tests/fakeserver.h`, loopback; no
  real network in tests): `teamsclient` takes `setTokens` (chat service) and `setHosts` (the
  other Microsoft hosts), `oauth` takes `setAuthority` and `setTokenStore` (the tests never
  touch the system keychain), `fileuploader` takes `setGraphBase`. A new service client gets the same injection points.
  QML components can be tested too: `tst_composer.cpp` loads `Composer.qml` in a QML engine with
  a stand-in `backend` object that records what is asked of it (offscreen, no second client).
  `callengine` (GStreamer) and the HTTP parts of `nativecall` are only tested through the pure
  modules they use (`calljson`, `trouterframes`, `sdpdialect`); `omateams-offer-test` checks the
  media pipeline by hand.
- There is no CI: this fork has no remote of its own. Run the whole suite before committing.

## Packaging

- One Arch PKGBUILD, `packaging/arch/PKGBUILD`, builds the working copy it sits in (`cd
  packaging/arch && makepkg -fsi`), on x86_64 and aarch64. A new dependency goes into it. The
  GStreamer plugins only calls need are optional dependencies there. See `packaging/README.md`.
- No Flatpak, AppStream or AUR package: this fork dropped them.

## How the protocol was learned

purple-teams (EionRobb) for chat/presence/login, Teams web captures (`omateams-capture
--capture`) and its minified code (service-worker cache) for calling. Never invent an
endpoint or a field: check a capture, the Teams code, or purple-teams, and log the shape of
unknown responses before using them.

## Working rules

- Never restart the running app while the developer may be in a call: ask first.
- No autonomous test calls (`OMATEAMS_AUTOTEST`) without telling the developer.
- Secrets (tokens, TURN credentials) never go into logs or captures: mask them.
- Logs: `QT_FORCE_STDERR_LOGGING=1`, categories `omateams.*`; the call engine logs a `stats`
  line every 5 s (raw/encoded/sent/received packets, peer receiver reports).

## State (November 2026)

Working: sign-in, chats and channels with threads, formatting, images and files (upload and
download), reactions, mentions, presence and own status, calendar, notifications with
sounds and pictures, tray, native audio calls (outgoing one-to-one and group, incoming, test
call) with echo cancellation, activity feed, calendar replies, local cache. Camera and
screen sharing in native calls: implemented, being verified in real calls (the video
signaling is partly guessed from Teams web's code: read the logs). Not yet: global search,
chat management (mute/pin), meetings.
