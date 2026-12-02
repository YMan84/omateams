---
date: 2026-11-30
summary: Every message fetched is kept in SQLite at ~/.local/share/omateams/omateams/messages.db (mode 600), with no cap; the old JSON cache is imported once; signing out deletes it
status: active
---
# Keep every message in SQLite

The message cache was one JSON file per conversation, capped at a chat's newest 200 messages and a channel's newest 60 posts, so history scrolled to was dropped and search could only see what was loaded in memory. Now every message OmaTeams fetches is kept in one SQLite database (`native/src/messagestore.*`, Qt's QSQLITE driver on the system SQLite, WAL mode), with no cap: text, rich text, quotes, reactions, file and picture links (pictures stay in the picture cache). Edits and deletions update the stored message. A channel's posts and replies sit side by side, each message's `root_id` naming its post. The schema version is `PRAGMA user_version`, and upgrades run on open.

It lives in `~/.local/share/omateams/omateams/`, not the cache folder, because it is history to keep rather than something to rebuild, and it is readable only by the user (folder 700, file 600). Signing out deletes it, with the saved state, so the account's messages do not stay on disk. The 49 JSON files were imported once and deleted.

Opening a conversation shows its newest messages from the database at once; scrolling up reads older ones from it offline, and online wherever the stretch is known to be whole (see `keep-full-history-crawl`).

Rejected: raising or removing the JSON cap (each file read whole on open, search still in memory, history never complete), and keeping the database after sign-out (the account's messages would stay on disk).
