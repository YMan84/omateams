---
date: 2026-11-30
summary: Ctrl+F in a chat searches all of that chat in the database, newest first, with the count of every match; Search older too turns on Keep full history
status: active
---
# Ctrl+F searches the whole chat

Ctrl+F used to filter only the messages loaded in the view, so a fully crawled chat could not be searched past its newest page. It now searches the open conversation in the database (`MessageStore::searchConversation`, the same full-text search as `trigram-search`): the chat view shows the matching messages, newest first, at most 500, and the count line gives every match ("742 found, newest 500 shown"). In a channel, a reply found links to its thread. Searching one chat takes a few milliseconds even with thousands of messages.

In a conversation whose full history is not kept, a "Search older too" button next to the count turns on `keep-full-history-crawl`, and matches grow as the crawl brings older messages in.

The results show as hits, not in place; moving to a hit in its context is `jump-to-message`.
