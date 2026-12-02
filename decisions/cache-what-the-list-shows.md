---
date: 2026-12-01
summary: The saved state keeps everything the start-up window shows (pins, mutes, the last known presence), so nothing moves when the live data replaces it
status: active
---
# Save what the start-up window shows

`start-from-cache` opens on saved data and replaces it with live data a second or two later. Anything the saved copy lacks makes the window jump at that moment. The saved chat list (`state.json`, `StateCache::conversationToJson`) did not keep pinned or muted, so the pinned chats jumped to the top; presence was not kept, so the availability rings and the own status appeared late. Now the saved state keeps pins, mutes and everyone's last known availability (`presenceToJson`), saved again whenever presence changes, and the live data replaces it when it comes.

The rule that follows: when the window shows something new at start-up, it is saved too, or it moves. The same reasoning made message order match between the database and live pages (`messages-in-written-order`, `channel-post-order-by-activity`).

Trade-off accepted: a saved availability can be stale for the few seconds until the live presence arrives.
