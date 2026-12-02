# Message store

Every message the app fetches is kept in a SQLite database, with no cap, so a conversation opens from disk, scrolling up works offline, Ctrl+F and the chat list's search find anything ever seen, and a "Keep full history" crawler can fill a conversation back to its first message (`sqlite-message-store`). This file covers the database and its queries, the crawler, how `Backend` uses both, and where the UI exposes them. How a message is parsed and drawn is `context/messages.md`; the chat list's own saved state is `context/conversations.md`.

## Files

- `native/src/messagestore.h`, `native/src/messagestore.cpp`: `MessageStore` (schema, every query), `HistoryState`.
- `native/src/historycrawler.h`, `native/src/historycrawler.cpp`: `HistoryCrawler`, "Keep full history".
- `native/src/backend.cpp`: `handleMessages`, `loadMessagesCache`, `loadOlder`, `loadOlderFromStore`, `storeCoversOlder`, `runSearch`, `runChatSearch`, `jumpToMessage`, `loadNewer`, `jumpToNewest`, `showNewest`.
- `native/qml/ChatPage.qml`, `native/qml/ConversationsPage.qml`, `native/qml/MessageBubble.qml`: the ⋮ menu entry, the line under the title, Ctrl+F, the hit chips, "Jump to newest", the chat list's message results.
- `native/tests/tst_messagestore.cpp`, `native/tests/tst_historycrawler.cpp`: the store on a temporary file, the crawler against a fake conversation on the test's clock.

## The database

The file is `~/.local/share/omateams/omateams/messages.db` (`Backend::storePath`). Its folder is mode 700 and the file mode 600, journal files included; it is opened in WAL mode with `synchronous = NORMAL` so another reader can open it beside the writer. Signing out calls `MessageStore::destroy`, which closes it and deletes the file, `-wal` and `-shm`, and `Backend::logout` opens a fresh empty store and hands it to the crawler. It is history to keep, not a cache to rebuild.

`PRAGMA user_version` counts the schema's versions; opening an older file runs the missing steps. Version 1: `messages` (one row per conversation and message id, `UNIQUE (conversation_id, id)`: ids, `root_id`, `timestamp`, author, `mine`, `content`, `rich_text`, `images`, `files` and `reactions` as JSON text, the edited, deleted and mentions-me flags, the quote fields), indexes `messages_by_time` and `messages_by_root`, the FTS5 table `messages_fts` over `content` and `author` with the trigram tokenizer (`trigram-search`) kept in step by insert, delete and update triggers, the table `conversations` (`keep_full_history`, in the order marked) and the view `threads` (each post with its reply count and last reply). Version 2: the table `history`, one row per conversation with `newest`, `oldest`, `beginning`, `gap_before`, `gap_top` and `checked_at`, replacing a version 1 table that was never written to. Messages are kept as fetched: a channel's posts and replies side by side, a reply's `root_id` naming its post, a chat's message with an empty `root_id`.

An old install's per-conversation JSON files are imported once, at construction, and then deleted (`importJsonFolder`, reading with `StateCache::readMessagesFile`).

## Queries

All are plain `QSqlQuery` calls on the GUI thread; each returns nothing when the store is not open.

- `save`: one transaction, an upsert on `(conversation_id, id)` that updates every column, so an edit, a deletion or new reactions overwrite the row. `Backend::handleMessages` saves every page fetched (newest, older, or fetched only for the search index) before anything else, and the crawler's pages too; the Activity feed is not saved.
- `newest(cid, limit, before)`: a chat's newest messages, newest first (`timestamp`, then `id`), older than `before` when given. `newer(cid, after, limit)` is the next page toward now, also returned newest first.
- `newestPosts` and `newerPosts`: a channel's posts by activity, the newer of a post's own time and its newest reply's (`kPostsByActivity`), each with all its replies, ready for `splitChannelMessages` (`channel-post-order-by-activity`).
- `message(cid, id)`, `thread(cid, rootId)` (the post and its replies, oldest first), `has(cid)`.
- `search(query, limit)` across all conversations, `searchConversation(cid, query, limit, &total)` in one with the count of every match; both newest first, deleted messages never, text and author both searched. Every word must match. Words of three letters or more go through the trigram index as quoted FTS5 terms, so "deploy" finds "redeployed"; shorter words, which the index cannot match, are `LIKE` conditions with their wildcards escaped. `search` returns `{conversationId, messageId, rootId, who, fromMri, text, timestamp}`.
- `replyCounts(cid, postIds)`: how many replies are kept for each post.
- `setKeepFullHistory`, `keepsFullHistory`, `keptConversations`, `history`, `setHistory`: the crawler's marks and progress. Unmarking keeps what was gathered.

## Keep full history

The ⋮ menu of a chat has "Keep full history" (`Backend::setKeepFullHistory`, `HistoryCrawler::setKeep`); choosing it again stops. `HistoryCrawler` runs only while connected with the list loaded and not offline (`Backend::updateConnection` calls `setActive`), makes one request at a time, at most one every 10 seconds (its timer, plus a tick when a conversation is marked), with pages of 25 (`keep-full-history-crawl`). `HistoryState` says how far a conversation is whole: every message from `newest` back to `oldest` is in the database, back to the first one when `beginning`; a gap (more new messages than a page holds arrived between looks) is filled from `gapBefore` down to the messages kept, and `gapTop` becomes `newest` once it closes. It lives in the `history` table, so a restart goes on from there.

`nextRequest` picks the first of: a look at the newest page of a conversation already started, every 5 minutes (`Kind::Check`, by `checkedAt`); the newest page when nothing is kept yet (`Newest`); the next page of a gap (`Gap`); the page before the oldest message kept (`Back`). Conversations are taken in the order they were marked. `pageArrived` saves the page whatever it was for, then updates the state by kind; a short or empty page, or one that goes no further back, means the first message was reached. A failed request (`Backend::onClientError` context `history`, `pageFailed`) waits 1, 2, 4, 8, then 10 minutes at most, reset by a success or by reconnecting; an answer that never comes is asked again after 2 minutes. `HistoryCrawler::statusText` gives the words under the chat's title (`backend.fullHistoryStatus`): "Keeping full history: starting", "…: back to 3 March 2024", "…: catching up", "Full history kept".

## How Backend uses it

Opening a conversation (`selectConversation`) calls `loadMessagesCache`: a chat's newest 100 messages, a channel's newest 40 posts with their replies, shown at once and marked as from the cache so the first live page replaces them without a reorder. Older messages, `loadOlder`: with no connection the next 50 messages (20 posts) come from the database (`loadOlderFromStore`); connected, they come from the database too while the conversation is kept whole that far back (`storeCoversOlder`: `before <= newest` and either `beginning` or `before > oldest`), and past that from the service with `endTime` at the oldest message loaded. A channel pages by its posts' activity, a chat by time.

`runSearch` backs the chat list's message results (`context/conversations.md`). Ctrl+F in a chat sets `backend.chatFilter`; `runChatSearch` fills the `chatHits` model (`MessageModel`) with up to 500 hits of that conversation and `chatHitCount` with the total, and in a channel adds the reply counts of the posts found (`ctrl-f-searches-database`). `ChatPage.qml` shows `chatHits` instead of `messages` while the filter is not empty, the count ("N found, newest M shown"), and "Search older too", which turns on Keep full history. Each hit's chip says "Show in chat", or "Show in thread" for a channel reply (`jump-to-message`).

`jumpToMessage(id)` reads the message and shows the stretch around it from the database: 40 messages up to and including it and 40 after in a chat, 20 posts each side in a channel, around the post's activity. A reply opens its thread beside its post (a post not loaded is read with `thread`). The search closes, `jumpedTo` tells the page where to scroll and which message to outline for 2.5 seconds, and `awayFromNewest` is true while the stretch shown does not reach the newest messages kept. In that state live pages are saved but not merged into the view, `markCurrentRead` does nothing, and the "Jump to newest" button shows. Reaching the bottom calls `loadNewer` (the next 40 messages, merged at the top); when fewer than that come back it has met the newest and `showNewest` fetches the current page. `jumpToNewest` clears the view and does the same.

## Known gaps

- Words under three letters are matched by a scan of the messages (`LIKE`), not the index, so they get slower as the database grows; every query runs on the GUI thread.
- A conversation that is not marked is searchable only in what was fetched while it was open, scrolled, or read by the first chat search of a session (its newest page); "Search older too" is the way to widen it.
