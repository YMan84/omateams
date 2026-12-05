<p align="center"><img src="native/data/omateams.svg" width="128" alt="OmaTeams logo"></p>

# OmaTeams

A **native** Microsoft Teams client (work / school accounts), written in Qt 6 Quick and drawn in the live Omarchy theme (colors, font, text size, rounding).  The app talks to the Teams services directly as the official client does (but without the need of an embedded browser for everything other than the initial login) and uses about 120 MB of memory against ~1 GB for Teams web/Teams for Linux.

## Screenshots

Individual and Group Conversations:

![Chat](docs/screenshots/chat.png)

Channels with threads:

![Channel thread](docs/screenshots/channel-thread.png)

The calendar week, with meetings to join:

![Calendar](docs/screenshots/calendar.png)

Omarchy themes:

![Omarchy themes](docs/screenshots/themes.png)

More in `docs/screenshots/`: 

## Status

**Works, used every day**

- Sign-in with Teams on the web's browser sign-in (the small `omateams-signin` helper window), or the device code (`OMATEAMS_SIGNIN=device`); session kept in the system wallet.
- Chats (one-to-one and groups) and teams/channels with threads: text with formatting, pictures, files (dropped, picked or pasted files wait above the message box until Enter; download), reactions, mentions, edit and delete, pictures open in a viewer with zoom, reply quotes, "seen by", "is typing", read state and unread counts.
- Chat management: pin, mute, hide; group chats renamed, people added, leaving.
- Interface in English, Italian, German, French, Spanish, Brazilian Portuguese, Simplified Chinese, Japanese, Russian, Korean, Dutch and Polish (the system language).
- Audio calls: outgoing (one-to-one and group), incoming with ringtone, Teams' test call; echo cancellation and noise suppression; mute, hang up.
- Presence (own and others'), status message, Do not disturb.
- Settings: microphone, speakers and camera of the calls (menu, Settings…); the default is the system one, and `OMATEAMS_CAMERA` still wins for the camera.
- A Chat button in the call bar opens the chat of the call or meeting.
- Calendar: week view, reminders, accept/decline, join; new meeting (through Microsoft Graph).
- Activity feed (mentions, replies, reactions) with filters and mark-all-read.
- Notifications through Omarchy's own (a click opens the chat; Answer and Decline on a call), one notification sound of your choice, tray icon with unread count, start at login, keyboard shortcuts (F1 lists them).
- Search: chats by name, inside a chat (Ctrl+F), and across the recent messages of every chat.
- Local cache: everything reappears at once on start-up.
- Ask agent: with `agent/command` set in `~/.config/omateams/omateams.conf` (under `[agent]`, as `command=...`), a robot button in a chat's header runs that command with `OMATEAMS_CHAT_ID`, `OMATEAMS_CHAT_TITLE`, `OMATEAMS_DB` (the message database) and, with a thread open, `OMATEAMS_THREAD_ID`. Double quotes group words; no shell runs it. The agent reads the chat with `omateams-read`.
- `omateams-read`: the conversations kept, read-only, for agents and terminals: `chats`, `last <chat> [N]`, `threads <chat>`, `thread <chat> [#post]`, `search <words> [--in <chat>]` (`omateams-read --help`). OmaTeams never gives an agent a way to send messages.

**Implemented, not yet confirmed on real calls**

- Camera in calls (sending works against Teams' media controller; receiving someone's video is verified only in a loopback test, not yet with a Teams user).
- Screen sharing (Plasma's picker through the desktop portal; same verification state).
- Joining meetings from the calendar (lobby, roster and the "someone is sharing" cases untested).
- Incoming video from Teams desktop clients, which offer their video section differently from Teams web (a renegotiation path exists for that).

**Not there yet**

- Several videos at once (a grid): one remote camera and one shared screen are shown.
- Teams' server-side message search (only recent messages are searched locally).
- Adaptive Cards and other app/bot content (shown as plain text or empty).
- Message formatting toolbar, forwarding, link previews.
- Meeting lobby, hand raising, in-meeting chat; hold and transfer; call keep-alive on very long calls.
- Sounds in the settings page (only the microphone, speakers and camera are there).

**Known limits**

- The protocol is Microsoft's own, undocumented one, learned from captures and from Teams web's code: a change on Microsoft's side can break a feature without notice.
- One account at a time.

## Install

Arch Linux (Omarchy, x86_64 and aarch64): `cd packaging/arch && makepkg -fsi` builds the working copy and installs it. Details in `packaging/README.md`.

From source (any distribution with Qt 6.5+, KF6 IdleTime, GStreamer 1.22+ with webrtcbin; notifications need Omarchy's `omarchy-notification-send`):

    cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=~/.local
    cmake --build native/build
    cmake --install native/build     # menu entry, icon

Then "OmaTeams" from the menu, or `omateams`.

## When something goes wrong

- Logs are in `~/.cache/omateams/omateams/omateams.log` (no tokens or secrets in them). Live: `QT_FORCE_STDERR_LOGGING=1 omateams`.
- During calls the log prints a `stats:` line every 5 seconds with the packets sent and received: "received" stuck at 0 means a network (TURN) or negotiation problem.
- "Sign out" in the tray menu really quits; closing the window keeps the app in the tray.
- Signing out of the account clears the cache and the token.

## For developers

- `native/`: the client. `src/` C++ (backend, Teams HTTP client, Trouter push channel, calls: `nativecall.*` signaling, `callengine.*` media), `qml/` the Qt Quick interface, `translations/` the Qt Linguist files (source strings are English; after changing strings: `cmake --build native/build --target update_translations`, then fill every `.ts`).
- Tests: Qt Test suites in `native/tests/` (message content, models, cache, demo mode), built by default and run with `ctest --test-dir native/build --output-on-failure`; coverage with `-DOMATEAMS_COVERAGE=ON` and the `coverage` target (gcovr).
- `native/docs/calling-protocol.md`: the Teams calling protocol as we understand it (Microsoft's SDP dialect, video source requests, meetings).
- `native/tests/offer_dump.cpp` → `omateams-offer-test`: prints the SDP offer, turns the camera on, and with `loop` runs a call between two engines in one process, without calling anyone; `share-error` checks that a screen share whose source fails stops without ending the call. `cmake --build native/build --target omateams-offer-test`.
- Screenshots and promo material: `OMATEAMS_SHOWCASE=showcase` runs the app on a made-up company with no network, account or keychain (`showcase/README.md`); `showcase/screenshots.sh` makes `docs/screenshots/` and `showcase/banners.sh` the banners in `docs/branding/`.
- `native/call/`: `omateams-capture`, Teams web in a QtWebEngine window, a developer tool only (`-DBUILD_CALL_HELPER=ON`): with `--capture` it records the protocol traffic, secrets masked. The app does not use it.
- The chat protocol comes from purple-teams; the calling one from captures and Teams web's code. Nothing is invented: every field was seen in a capture or in the code.

## License and disclaimer

OmaTeams is free software, released under the **GNU General Public License, version 3 or later** (see `LICENSE`). Kollega, which it is a fork of, is written and maintained by Andrea Cimino with the help of AI assistants. `native/src/theme.*` is copied from omaci, under the MIT license (`LICENSES/omaci-MIT.txt`).

OmaTeams is an **unofficial** client. It is not affiliated with, endorsed by or supported by Microsoft. "Microsoft Teams" and "Microsoft" are trademarks of Microsoft Corporation. The program talks to Teams through the same services the official clients use; those services are not publicly documented and may change at any time, which can stop the program from working without notice. Use it at your own risk and in accordance with the terms of service of your organization's Microsoft 365 subscription: the authors accept no liability for any damage, data loss or policy breach resulting from its use. The program is provided "as is", without warranty of any kind, as stated in the license.

No usage data is collected: the program exchanges data only with Microsoft's services, on your behalf, and keeps its cache and your session on your computer.
