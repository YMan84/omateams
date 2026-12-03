---
date: 2026-12-02
summary: Screenshots, banners and promo videos come from showcase mode, the real app on a made-up company answered in-process from showcase/showcase.json, with no network, account, keychain or real data
status: active
---
# Showcase mode for screenshots and promo material

Demo mode (`OMATEAMS_DEMO=1`) disguises real data: it still signs in and fetches the operator's chats, then swaps names and texts. The chat list's shape, the channels, the timing and the reactions stay real, pictures are dropped, and the result changes from run to run. Promo material needs content that is made up from end to end, rich (pictures, a GIF, files, threads, mentions, reactions) and the same every time.

Showcase mode (`OMATEAMS_SHOWCASE=<folder>`) runs the real app with every network request answered in-process from `showcase/showcase.json` (`context/showcase.md`). The connect sequence, the parsers, the models and the interface are the ones in daily use, so what the pictures show is what the app does, and a change to the app shows up in the next screenshots without touching the showcase. A scene's timeline is handed to Trouter as pushes, so typing, arriving messages and reactions play live for a video. The run is isolated: temporary XDG folders, a session in memory instead of the keychain, its own app id, no D-Bus in the scripts.

The company is Quarry Labs, a small software team at work with a light touch of humor. Its people are illustrated portraits from an image model (no photos, no real people), and the screenshots are taken on a headless Hyprland output because the offscreen platform cannot draw the avatars.

Rejected:
- Demo mode, for the reasons above.
- A local HTTP server speaking the Teams endpoints (FakeServer-style), with the app pointed at it: the same answers with more moving parts (ports, hosts, TLS-free URLs), and Trouter's websocket would still need faking.
- Feeding the backend's handlers directly: every fetch the interface starts (opening a chat, paging, sending) would have needed its own bypass in the backend.
