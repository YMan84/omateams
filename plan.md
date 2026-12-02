# OmaTeams plan

The contract: what OmaTeams is aiming at and what is left. What has been decided, and why, is in `decisions/`; how things work today is in `context/`.

## Goals

- Be the operator's daily Microsoft Teams client on Omarchy (Arch Linux with Hyprland), for a work account, in place of Teams for Linux, at a fraction of its memory: about 145 MiB against 1.3 GB (`fork-of-kollega`).
- Native: Qt 6 Quick and C++, talking to the Teams services directly, with no browser engine in the app; the sign-in helper is the only WebEngine code that runs, and only while signing in (`web-signin-helper`).
- Cover what is used every day: one-to-one and group chats, channels with threads, presence and status, pictures and files, reactions, mentions, the Activity feed, notifications and the tray; calls and screen sharing when needed.
- Fit the desktop: the live Omarchy theme, one window per user raised through Hyprland, the atom launcher's `ot`, scrolling at the desktop's speed (`live-omarchy-theme`, `one-window-per-user`, `launcher-chats-file`).
- Open instantly and never rearrange itself at start-up: the saved state holds what the window shows (`start-from-cache`, `cache-what-the-list-shows`).
- Keep history the operator cares about, readable offline and searchable at once, inside words (`sqlite-message-store`, `trigram-search`, `keep-full-history-crawl`).
- Look and behave like Teams where the operator's colleagues see the result: reactions sent with Teams' ids, code blocks in Teams' format, quotes and posts in Teams' order and look.

## Open questions

- Notification sounds: `omateams.notifyrc` points at KDE's Ocean sounds (`ocean-sound-theme`, an optional dependency), which Omarchy does not install, so notifications are silent without them. Install the theme, point the sounds at the freedesktop theme that is installed, or keep them silent.
- Camera and screen sharing in a call with another person: Teams' Echo test call carried audio and a screen share out, but whether a colleague sees the screen and the camera is not confirmed (`calls-need-gstreamer-plugins`).
- A channel's post order against Teams' own window: OmaTeams orders by the newest reply (`channel-post-order-by-activity`); worth one side-by-side look at a busy channel.

## Non-goals

- Translations: the source is English and upstream's 11 languages are kept but not maintained (`english-only`).
- Flatpak, AppStream, an AUR package or GitHub workflows; one PKGBUILD from the checkout is enough (`arch-pkgbuild-from-checkout`).
- Pushing the fork anywhere or contributing upstream; cherry-picking from upstream's `develop` stays possible.
- Building, running or fixing OST; it is a reference for the Teams protocol only (`protocol-from-known-sources`).
- More than one account at a time.
- A rich-text editor in the message box, or an Insert link popup; plain text with Markdown and pasted links is enough (`markdown-message-box`).
- Meeting extras (lobby control, hand raising, in-meeting chat), hold and transfer; meetings can be joined, nothing more is planned.
- Teams' server-side message search; the local database is searched instead.

## Architecture anchors

- `native/` is one CMake project; everything but `main.cpp` is the static library `omateams_core`, linked by the app and every test.
- One `Backend` object owns the session and state and is what QML sees as `backend`; the interface is plain Qt Quick that talks only to context objects (`backend`, `desktop`, `theme`, `preferences`, `emojis`).
- The Teams protocol lives in `TeamsClient` (HTTP) and `Trouter` (push), with pure parsing modules (`chatparser`, `content`, `calljson`, `sdpdialect`, `trouterframes`) that are tested without the network.
- Messages are kept in SQLite (`MessageStore`); the saved chat list and presence are a JSON state file; pictures are a file cache.
- The theme is omaci's `Theme` class, followed live; nothing in QML has a fixed color or size.
- Calls are GStreamer webrtcbin in `CallEngine`, signaled by `NativeCall`.

## Roadmap

Built (with tests):

- The fork: browser sign-in with silent renewal, the rename to OmaTeams with the session kept, one PKGBUILD, English only.
- The plain Qt Quick interface on the live Omarchy theme: every screen, the columns that fold, the resizable thread column, scrolling at the desktop's speed, no drawing while idle.
- Start-up from the saved state with the connection in the background, nothing rearranging when the live data arrives, the floating connection status.
- One window per user, `--open-chat`, the launcher's chats file.
- Every message in SQLite with trigram search, Keep full history, Ctrl+F over a chat's whole history, jumping to a hit in the chat or its thread.
- Messages drawn as in Teams: reactions as chips, quotes and code blocks, my picture beside my messages, availability rings on every avatar; the floating message box with Markdown, Teams' code blocks and links, colored as typed.
- The emoji picker on Teams' own list, with quick reactions learned from use.
- The Activity feed's per-entry read state; the picture viewer at full resolution, sharp on a 2x screen.
- Calls: audio and screen sharing checked with Teams' Echo, a failing share or camera no longer ending the call, the call bar clearing after an ordinary end.
- The docs in this layout (`docs-layout`).

Left:

- The open questions above.
