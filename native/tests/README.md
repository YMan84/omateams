# Tests

Regression tests with Qt Test, run by ctest; `offer_dump.cpp` (`omateams-offer-test`) is a
separate developer tool that exercises the media pipeline without calling anyone.

| File | What it covers |
|---|---|
| `tst_content.cpp` | `src/content.cpp`: Teams HTML to text and rich text, links, pictures, emoji, files, times; typed text to the HTML sent, with code blocks in Teams' own format (and its marker paragraph hidden when read) and web addresses as links |
| `tst_chatparser.cpp` | `src/chatparser.cpp`: chat service JSON to conversations (unread, pinned, previews), messages (edited, deleted, mentions), reactions, titles |
| `tst_trouterframes.cpp` | `src/trouterframes.cpp`: socket.io frames, gzip/base64 push bodies, routing of pushes, message-loss repeats |
| `tst_calljson.cpp` | `src/calljson.cpp`: SDP lookup, media controller links, roster streams, the text for how a call ended, the incoming call notification and the attach answer |
| `tst_caches.cpp` | `src/mediacache.cpp`, `src/avatarcache.cpp`: which pictures get the session token, served from disk, stale and "no picture" entries (offline, in a temporary cache home) |
| `tst_backendlogic.cpp` | what used to sit inside Backend: team channels, calendar events, activity feed, reminder timing, download file names (no path escapes), reply quotes (escaping) |
| `tst_teamsclient.cpp` | `src/teamsclient.cpp` calls (chat service, sign-in, profiles, calendar, search, presence, pictures) against a fake HTTP server on loopback: method, path, query, headers and body of each request, the signals for answers, errors and bad JSON |
| `tst_oauth.cpp` | `src/oauth.cpp`: device code sign-in, token refresh, caching and sharing, session loss, with a fake login server and an in-memory token store (never the system keychain); the keychain names a session is taken over from |
| `tst_signinhelper.cpp` | `src/signinhelper.cpp`: the sign-in helper's Microsoft session under the app's earlier name (`kollega-signin`) is moved to `omateams-signin`, never over an existing one |
| `tst_fileuploader.cpp` | `src/fileuploader.cpp`: sending a file through Microsoft Graph (OneDrive for chats, the channel folder for channels), 5 MiB chunks, the file entry Teams expects, every failure stage |
| `tst_sdpdialect.cpp` | `src/sdpdialect.cpp`: the SDP translation between webrtcbin and Microsoft's media controller, both ways (ports and addresses, labels, ssrc ranges, candidates, RTX, rejected sections, profiles) |
| `tst_composer.cpp` | `qml/Composer.qml` in a QML engine with a stand-in backend: files staged as attachments, no duplicates, removal, cleared on another chat or thread, Enter sends text then attachments, Esc discards, Ctrl+V stages the picture, and a render with real attachments (`OMATEAMS_TEST_SCREENSHOT=file.png` saves it); the code-block button and Ctrl+Shift+C putting the selected lines in a block or starting one, Enter adding a line inside a block, Ctrl+Enter sending, the buttons and Send inside the card |
| `tst_imageviewer.cpp` | `qml/ImageViewer.qml` in a QML engine with a stand-in backend: the picture fitted in the window, zoom kept between fit and 8 times, +, - and 0 keys, Esc closes; a Teams picture replaced by its full resolution (imgpsh_fullsize) once in, and saved at it; a picture pixel being a screen pixel (run again at QT_SCALE_FACTOR=2 as tst_imageviewer_2x) |
| `tst_desktopintegration.cpp` | start at login: an autostart entry left under an earlier app id (`org.ac.teams.native`, `io.github.andreacimino.kollega`) is moved to the current one; switching it off removes it |
| `tst_theme.cpp` | `src/theme.cpp`: the Omarchy palette read from `colors.toml` with fallbacks, light themes, the text size from `shell.toml`, presence and name colors, bubbles that stay round, and a theme switch followed live (the file edited, or the folder replaced) |
| `tst_connection.cpp` | `src/connection.cpp`: start-up from the cache: the login page only without a session, an ended session keeping the list, the status line while connecting or offline, and how often a failed connection is tried again |
| `tst_preferences.cpp` | `src/preferences.cpp`: the scroll speed starts at four times what the system sends, stays within its bounds and is remembered |
| `tst_messagestore.cpp` | `src/messagestore.cpp`: messages kept with no cap and updated in place, a chat's newest and older pages, a channel's posts with their replies, a thread, search inside words with short words and quotes taken safely, deleted messages never found, the old JSON cache imported once, the file readable by the user only, kept across a restart, deleted on sign-out, the conversations marked "Keep full history" and how far each is whole, a database of the first schema upgraded, the search in one conversation (Ctrl+F) over all its history with the count of every match, the reply counts of channel posts, the messages and channel posts after a time and one message by id (jumping to a message) |
| `tst_markdownhighlighter.cpp` | `src/markdownhighlighter.cpp` on a plain document: a code block's fences and lines, `inline code` and web addresses colored, the rest not, an unclosed block running to the end, a closing fence typed later recoloring what follows |
| `tst_emojicatalog.cpp` | `src/emojicatalog.cpp`: Teams' emoji list from the resources with the keys reactions go out with (yes as like, star as starMSER), the grid by category, search by name and keywords with an exact name first, the quick reactions starting as Teams' defaults and following use, fading by half in 30 days, kept across a restart |
| `tst_historycrawler.cpp` | `src/historycrawler.cpp` against a fake conversation, on the test's clock: every message fetched back to the first, an empty conversation, a restart going on where it stopped, new messages caught up (a gap of more than a page filled), one request at a time at most every 10 seconds, a failed page waiting 1, 2, 4, 8, 10 minutes, an answer that never came asked again, nothing asked offline or for a conversation not marked, conversations kept one after another, and the progress line's words |
| `tst_window.cpp` | `qml/Main.qml` with a stand-in backend (`data/FakeBackend.qml`) holding the real list models: no QML warning at all, the chat list, a chat, a thread beside it, one column on a narrow window, the dialogs, the tabs, "Keep full history" in a chat's menu with its progress under the title, an Activity entry clicked opening its chat and being marked read (even when the list is rebuilt), a quote drawn as a darker box with a bar, the availability rings on every avatar (the sidebar, a chat's, my own at the right of my messages, the person card), the message box floating over the bottom of the chat with its placeholder naming the chat and the newest message kept in view as it grows, the emoji picker opening as one small row (the quick reactions, the search to their right) to the right of the React button, level with it, its search focused, the matches showing above them only once something is typed, a typed word and Enter reacting, the message box's emoji button putting the pick in the text, Ctrl+F showing the database's matches with their count, a hit's "Show in chat" closing the search, outlining the message and offering "Jump to newest", the call bar's close button once a call is over, the login page, and the window recolored by a theme switch. `OMATEAMS_TEST_SCREENSHOTS=<folder>` saves pictures of it on a dark and a light theme |
| `qml_syntax` (ctest) | every `qml/*.qml` parses (`qmllint`; its warnings about the `backend` context object are tolerated, syntax errors fail) |
| `tst_presence.cpp` | `src/presenceinfo.cpp`: theme icon, dot colour and words for every presence, and the tray icon drawn and checked pixel by pixel (dot position at six sizes, the Do Not Disturb bar, the white ring) |
| `tst_callengine.cpp` | opt-in (`OMATEAMS_TEST_ENGINE=1`, opens the microphone): the real webrtcbin answering the renegotiation of a call that ended with SdpParsingFailure, from the SDPs in `tests/data/` |
| `tst_mediadevices.cpp` | `src/mediadevices.cpp`: the camera list from a fake sysfs, the choice in the settings (kept when a device is unplugged), which camera the call opens, and the pipeline quoting checked against GStreamer's own parser |
| `tst_settingspage.cpp` | `qml/SettingsPage.qml` in a QML engine with a stand-in backend: the default first, the stored choice shown, choosing writes it |
| `tst_models.cpp` | `src/models.cpp`: the list models (conversations, messages, channels, activity, calendar) |
| `tst_statecache.cpp` | `src/statecache.cpp`: the local cache's JSON format, old and new |
| `tst_demo.cpp` | `src/demo.h`: demo mode hides real names, titles and texts |

Run them:

    cmake -S native -B native/build -DBUILD_TESTING=ON
    cmake --build native/build
    ctest --test-dir native/build --output-on-failure

Coverage (needs `gcovr`: `pacman -S gcovr`, or `pip install gcovr` in a virtualenv and
`-DGCOVR_EXECUTABLE=<path>`), in a separate build directory because it changes the compiler
flags:

    cmake -S native -B native/build-coverage -DBUILD_TESTING=ON -DOMATEAMS_COVERAGE=ON
    cmake --build native/build-coverage --target coverage
    xdg-open native/build-coverage/coverage/index.html

The summary is printed at the end and saved in `coverage/summary.txt`.

Writing a test: one `tst_<module>.cpp` per source module, registered with `omateams_test()` in
`CMakeLists.txt`; each slot checks one behaviour and is named after it. Code that talks to
the network is tested against `FakeServer` (`fakeserver.h`), a server on loopback that records
every request and answers as configured: `teamsclient` through `setTokens` and `setHosts`,
`oauth` through `setAuthority` and `setTokenStore`, `fileuploader` through `setGraphBase`. A new service client gets the same two
injection points. `callengine` and the HTTP parts of `nativecall` are not unit-tested yet:
parsing that can be separated from the request goes into a pure function (as `content.cpp`
does) and gets tested there.
