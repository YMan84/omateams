# Showcase mode

The app on a made-up company (`showcase/showcase.json`) for screenshots, banners and promo videos: the real interface and code paths, fed from a dataset instead of Teams, with no network, account, keychain or real data involved (`showcase-mode`). Using it, the dataset's format and the scripts are `showcase/README.md`; this file is how it works inside the app.

## Files

- `native/src/showcase.h`, `native/src/showcase.cpp`: `Showcase::` (switched on by `OMATEAMS_SHOWCASE=<folder>`: `isolate`, `themeDirectory`, `tokenStore`, `startTimeline`, the `Hub` of pushes), `ShowcaseData` (the dataset answering requests) and `NetworkAccess`.
- `native/src/main.cpp`, `backend.cpp`, `trouter.cpp`: the few places that know about it.
- `native/tests/tst_showcase.cpp`: the repository's dataset read whole through the app's own parsers.
- `showcase/`: the dataset, avatars, media, `screenshots.sh` and `banners.sh`.

## How it is wired

- **The network.** Every client that talks to the network (`TeamsClient`, `OAuth`, `MediaCache`, `AvatarCache`, `FileUploader`, `Trouter`, `NativeCall`, `Backend`'s downloads) holds a `NetworkAccess`, a `QNetworkAccessManager` whose `createRequest` hands the request to `ShowcaseData::respond` in showcase mode and to the real manager otherwise. The answer comes back as a reply that finishes on the next turn of the event loop, as a network reply would. So the whole connect sequence runs unchanged: token, Skype token, self, the conversations, chats and teams, profiles, presence, the Activity feed, read markers, the calendar, the team rosters, pictures.
- **What it answers.** `ShowcaseData` builds Teams-shaped JSON from the dataset: conversation ids in Teams' forms (`19:<a>_<b>@unq.gbl.spaces`, `@thread.v2`, `@thread.tacv2`), MRIs and ids from UUIDv5 of the keys, so every run has the same ids; message ids are their times in milliseconds, as Teams' are; text through `Content::textToHtml`, mentions as Teams' spans and `properties.mentions`, quotes through `Content::replyQuoteHtml`, pictures as `https://showcase.invalid/showcase/<file>` served from the folder (nothing outside it: a path that climbs out is 404). Sends, reactions (`PUT`/`DELETE` of `emotions`) and read markers change its state, so the next fetch shows them. Anything it does not know (presence reports, endpoints, notes) gets `200 {}`.
- **Sign-in.** The backend gives `OAuth` `Showcase::tokenStore()`, a session in memory, before `loadStoredSession`: the keychain is never read or written.
- **Pushes.** `Trouter::start` does not connect: it reports itself connected and forwards `Showcase::Hub`'s `eventMessage` and `presence`. `startTimeline` (from `main`, after the window loads) plays the scene's steps on timers: typing, a message (added to the data, then pushed as `NewMessage` with the full message), a reaction (pushed as `MessageUpdate`), presence. `Hub::openConversation` reaches `Backend::openConversationRequested`, as a notification's Open does; `Hub::openThread` opens the thread and emits `jumpedTo` so the chat page shows the thread column.
- **Isolation.** `Showcase::isolate()` runs before `QApplication`: fresh temporary `XDG_CONFIG_HOME`, `XDG_CACHE_HOME`, `XDG_DATA_HOME` and `XDG_STATE_HOME` for the run, removed at exit, so the message database, saved state, settings, caches and the launcher's chats file are the run's own. A showcase run is `alone` (it neither listens on nor hands over to the single-instance socket), and its window's app id is `omateams-showcase`, so Super+T and other class-based shortcuts never find it. The scripts also cut it off from D-Bus (no tray, no desktop notifications).
- **Theme.** The window follows the live Omarchy theme, or `OMATEAMS_SHOWCASE_THEME=<name>`'s `colors.toml` (from `~/.config/omarchy/themes/` or `/usr/share/omarchy/themes/`), copied into the run's folder and given to `Theme` as its folder.

## Screenshots

`OMATEAMS_SCREENSHOT` (`context/window.md`) saves the window and quits; `showcase/themes.sh` runs it once per theme and cuts the pictures into slanted bands. `showcase/screenshots.sh` runs one showcase per picture on a headless Hyprland output it creates and removes, started with `hl.dsp.exec_cmd(..., { workspace = "<id> silent" })` so no window shows and the focus stays. The offscreen platform cannot be used: it does not draw `MultiEffect`, so the round avatars come out empty. The headless output is 1920x1080 at scale 2, and `QT_SCALE_FACTOR=0.75` lays the window out at 1280x688 drawn at 1.5x. The banners take their own shot at `OMATEAMS_SHOWCASE_SCALE=1` (a 960x516 window at 2x): shrunk into a banner, a 1280-point window's text went soft, a 960-point one's stays near its real size.

## Known gaps

- No video recording yet (`showcase/README.md` says how it would go).
- Calls, file uploads and the people search answer `{}`: a call cannot start, an upload goes nowhere, and the new-chat search finds nobody.
- The organization's emoji list is empty.
