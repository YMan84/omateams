---
date: 2026-11-30
summary: A search hit's Show in chat shows the stretch of history around it from the database; a reply's Show in thread also scrolls the thread to the reply
status: active
---
# Jump to a message from search

Each Ctrl+F hit has a "Show in chat" chip. Clicking it closes the search and loads about 40 messages on each side of the hit from the database (20 posts in a channel, around the post's place in `channel-post-order-by-activity`), outlined for a moment. While that older stretch is shown (`awayFromNewest`), new messages are kept in the database but not merged into the view; scrolling down loads the next ones until it meets the newest, and "Jump to newest" goes straight back. A reply found in a channel shows "Show in thread": the chat jumps to its post, the thread opens beside it, and the thread scrolls to the reply and outlines it.

The chat view was built to load only from the newest backwards; jumping years back needed the view to hold a stretch in the middle of history and load forward from it.

Rejected: a context panel beside the chat with the hit and a few messages around it (simpler, but not the chat itself, and no scrolling on from there).
