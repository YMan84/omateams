---
date: 2026-11-30
summary: Keep full history (the open chat's ⋮ menu) slowly crawls a marked conversation back to its first message, 25 messages every 10 seconds while connected, with backoff and catch-up checks
status: active
---
# Keep full history: a slow crawl of marked conversations

Only conversations marked with "Keep full history" (an entry of the open chat's ⋮ menu, and only there) get their whole history fetched; others keep what is fetched as they are used. Choosing it again switches it off, and what was gathered stays.

The crawl (`native/src/historycrawler.*`) is slow and low-impact, meant to run in the background: one request at a time, a page of 25 messages at most every 10 seconds, only while connected, back to the beginning, going on after a restart where it stopped. A failed page (throttled, offline) waits 1, 2, 4, 8 and then 10 minutes; an answer that never comes is asked again after 2 minutes. Every 5 minutes each marked conversation's newest page is checked, and a gap (more new messages than a page holds) is filled page by page, so the stored stretch stays whole up to now. How far each conversation is whole (`HistoryState`: newest, oldest, beginning reached, gap) is in the `history` table. A 10,000-message chat takes about an hour.

A quiet line under the chat's title says how far it has got ("Keeping full history: back to 3 March 2024", then "Full history kept"). Within the whole stretch, scrolling up reads the database even online.

Rejected: crawling every chat and channel, or the one-on-ones by default (crawls conversations nobody reads back; marking is explicit), and a faster crawl (the service throttles, and the history is wanted eventually, not now).
