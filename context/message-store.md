# Message store

Every message the app fetches is kept in a SQLite database, with no cap, so a conversation opens from disk, scrolling up works offline, Ctrl+F and the chat list's search find anything ever seen, and a "Keep full history" crawler can fill a conversation back to its first message (`sqlite-message-store`). This file covers the database and its queries, the crawler, how `Backend` uses both, and where the UI exposes them. How a message is parsed and drawn is `context/messages.md`; the chat list's own saved state is `context/conversations.md`.

## Files

- `native/src/messagestore.h`, `native/src/messagestore.cpp`: `MessageStore` (schema, every query), `HistoryState`.
- `native/src/historycrawler.h`, `native/src/historycrawler.cpp`: `HistoryCrawler`, "Keep full history".
- `native/src/backend.cpp`: `handleMessages`, `loadMessagesCache`, `loadOlder`, `loadOlderFromStore`, `storeCoversOlder`, `runSearch`, `runChatSearch`, `jumpToMessage`, `jumpToQuote`, `loadNewer`, `jumpToNewest`, `showNewest`.
- `native/qml/ChatPage.qml`, `native/qml/ConversationsPage.qml`, `native/qml/MessageBubble.qml`: the ⋮ menu entry, the line under the title, Ctrl+F, the hit chips, "Jump to newest", the chat list's message results.
- `native/src/chatreader.h`, `native/src/chatreader.cpp`, `native/read/main.cpp`: `omateams-read`, the read-only reader.
- `native/tests/tst_messagestore.cpp`, `native/tests/tst_historycrawler.cpp`: the store on a temporary file, the crawler against a fake conversation on the test's clock.

## The database

The file is `~/.local/share/omateams/omateams/messages.db` (`MessageStore::defaultPath`, which `Backend::storePath` and `omateams-read` both use). Its folder is mode 700 and the file mode 600, journal files included; it is opened in WAL mode, so another reader can open it beside the writer. Signing out calls `MessageStore::destroy`, which closes it and deletes the file with its `-wal` and `-shm`, and `Backend::logout` opens a fresh empty store and hands it to the crawler.

`PRAGMA user_version` counts the schema's versions; opening an older file runs the missing steps. Version 1 has the table `messages`, one row per conversation and message id, with its lists (pictures, files, reactions) as JSON text; the FTS5 table `messages_fts` over the text and the author with the trigram tokenizer (`trigram-search`), kept in step by triggers; the table `conversations`, which holds the Keep full history marks in the order marked; and the view `threads` (each post with its reply count and last reply). Version 2 replaces a version 1 table that was never written to with `history`, one row per conversation for the crawler's progress.

Messages are kept as fetched. A chat's messages have an empty `root_id`. In a channel, posts and replies sit side by side: a post's `root_id` is its own id (or empty) and a reply's names its post, which is how `splitChannelMessages` tells them apart.

An old install's per-conversation JSON files are imported once, at construction, and then deleted (`importJsonFolder`, reading with `StateCache::readMessagesFile`).

## Queries

All are plain `QSqlQuery` calls on the GUI thread; each returns nothing when the store is not open.

- `save`: one transaction, an upsert on the conversation and message id that updates every column, so an edit, a deletion or new reactions overwrite the row. Every page fetched is saved before anything else (`Backend::handleMessages`), also one fetched only for the search index and the crawler's; the Activity feed is not saved.
- `newest` and `newer`: a chat's messages by time, then id: the newest page (older than a given time when one is given) and the next page toward now. Both return newest first.
- `newestPosts` and `newerPosts`: a channel's posts by activity (`kPostsByActivity`), each with all its replies, ready for `splitChannelMessages` (`channel-post-order-by-activity`).
- `message`, `thread` (the post and its replies, oldest first), `has`, and `replyCounts` (how many replies are kept for each post).
- `search` across all conversations and `searchConversation` in one, with the count of every match; both newest first, deleted messages never, text and author both searched. Every word must match: words of three letters or more through the trigram index, so "deploy" finds "redeployed"; shorter ones, which the index cannot match, as `LIKE` conditions with their wildcards escaped.
- `setKeepFullHistory`, `keepsFullHistory`, `keptConversations`, `history`, `setHistory`: the crawler's marks and progress. Unmarking keeps what was gathered.

## Keep full history

The ⋮ menu of a chat has "Keep full history" (`Backend::setKeepFullHistory`, `HistoryCrawler::setKeep`); choosing it again stops. `HistoryCrawler` runs only while connected with the list loaded and not offline (`Backend::updateConnection` calls `setActive`) and makes one request at a time, at the slow pace and page size `keep-full-history-crawl` sets. `HistoryState` says how far a conversation is whole: every message from `newest` back to `oldest` is in the database, back to the first one when `beginning`; a gap (more new messages than a page holds arrived between looks) is filled from `gapBefore` down to the messages kept, and `gapTop` becomes `newest` once it closes. It lives in the `history` table, so a restart goes on from there.

`nextRequest` picks the first of: a periodic look at the newest page of a conversation already started (`Kind::Check`, by `checkedAt`); the newest page when nothing is kept yet (`Newest`); the next page of a gap (`Gap`); the page before the oldest message kept (`Back`). Conversations are taken in the order they were marked. `pageArrived` saves the page whatever it was for, then updates the state by kind; a short or empty page, or one that goes no further back, means the first message was reached. A failed request (`Backend::onClientError` context `history`, `pageFailed`) backs off, reset by a success or by reconnecting, and an answer that never comes is asked again. `HistoryCrawler::statusText` gives the words under the chat's title (`backend.fullHistoryStatus`).

## How Backend uses it

Opening a conversation (`selectConversation`) calls `loadMessagesCache`: a chat's newest messages, or a channel's newest posts with their replies, shown at once and marked as from the cache so the first live page replaces them without a reorder. Older messages, `loadOlder`: with no connection the next page comes from the database (`loadOlderFromStore`); connected, it comes from the database too while the conversation is kept whole that far back (`storeCoversOlder`: `before <= newest` and either `beginning` or `before > oldest`), and past that from the service with `endTime` at the oldest message loaded. A channel pages by its posts' activity, a chat by time.

`runSearch` backs the chat list's message results (`context/conversations.md`). Ctrl+F in a chat sets `backend.chatFilter`; `runChatSearch` fills the `chatHits` model (`MessageModel`) with the newest hits of that conversation, capped, and `chatHitCount` with the total, and in a channel adds the reply counts of the posts found (`ctrl-f-searches-database`). `ChatPage.qml` shows `chatHits` instead of `messages` while the filter is not empty, with the count and "Search older too", which turns on Keep full history. Each hit's chip says "Show in chat", or "Show in thread" for a channel reply (`jump-to-message`).

`jumpToMessage(id)` (also reached from an Activity entry, `openActivityItem` in `context/presence-and-activity.md`, and from a reply's quote, below) only scrolls to a message the chat already shows (`quoteTarget` says `Chat`): the search closes and `jumpedTo` names it, with nothing reloaded. Otherwise it reads the message and shows the stretch around it from the database: a page of messages each side in a chat, of posts in a channel, around the post's activity. A reply opens its thread beside its post (a post not loaded is read with `thread`). It returns false, and changes nothing, when the database does not have the message. The search closes, `jumpedTo` tells the page where to scroll and which message to outline for a moment (while it settles, below), and `awayFromNewest` is true while the stretch shown does not reach the newest messages kept. In that state live pages are saved but not merged into the view, `markCurrentRead` does nothing, and the "Jump to newest" button shows. Reaching the bottom calls `loadNewer` (the next page, merged at the top); when it comes back short it has met the newest and `showNewest` fetches the current page. `jumpToNewest` clears the view and does the same.

A jump settles before paging resumes. Closing the search and replacing the rows leave the view at the newest end of the stretch for a moment; asking for the next newer page from there once left a channel's view 36 posts past the hit. So `jumpToMessage` refuses `loadNewer` and `loadOlder` while it runs (`m_jumping`), and `ChatPage.qml` holds them, and its keep-at-the-newest rule (`atNewest`, `onHeightChanged`), while `settlingId` is set: it centers the message at once and again after 400 ms, when the rows around it have their sizes, unless the view was moved meanwhile, then asks for the next page if the view settled at an end of the stretch.

A click on a reply's quote card calls `jumpToQuote(id, fromThread)` (`quote-click-jumps`). `quoteTarget` (`models.cpp`) decides: from the thread pane, a message of the open thread (`Thread`) only emits `jumpedTo` with the reply, so the thread scrolls to it; anything else goes through `jumpToMessage`. When the database does not have the message, `quoteNotKept` makes the chat page's line under its title say it is older than what is saved and that Keep full history fetches it, or, with Keep full history on, that it is not saved yet.

## omateams-read

`omateams-read` (`native/read/main.cpp`, `native/src/chatreader.*`) prints the conversations kept here, for agents ("Ask agent", `context/desktop-integration.md`, and the operator's own skill) and for a person in a terminal (`read-only-reader-command`). It opens the database with `MessageStore::Access::ReadOnly`: SQLite's read-only flag, no file or folder made when it is missing, no upgrade, open only for the schema this build knows (`PRAGMA user_version`), so every write fails. WAL lets it read while the app writes. Titles come from the launcher's chats file (`chatRowsPath()`, `launcher-chats-file`); a conversation only the database knows has none.

Commands: `chats [words]`, `last <chat> [N]`, `threads <chat> [N]`, `thread <chat> [#post]`, `search <words> [--in <chat>] [-n N]`, each with `--json`. `<chat>` is an id or words of a title (`ChatReader::find`): the conversations whose title holds every word; those with nothing kept drop out unless none has anything; then the only one-to-one chat wins (the only channel for `threads` and `thread`), then the only title equal to the words; otherwise the candidates are printed and the status is 2. `last` reads `newest` (deleted messages left out, oldest first, with a note when fewer are kept than asked), `threads` reads `newestPosts` and orders by activity, `thread` reads `thread` (the post of the newest activity when none is named), `search` reads `search` or `searchConversation`. A message prints as its local time, author (`(me)` for mine) and text, with further lines, the quote and what is attached (pictures, files with their links, reactions, edited, mentions me) indented below; in a channel `#<id>` marks a post and `↳ #<id>` a reply. It links `omateams_core` with `--as-needed`, so it loads no GUI library and answers in tens of milliseconds.

## Known gaps

- Words under three letters are matched by a scan of the messages (`LIKE`), not the index, so they get slower as the database grows; every query runs on the GUI thread.
- A conversation that is not marked is searchable only in what was fetched while it was open, scrolled, or read by the first chat search of a session (its newest page); "Search older too" is the way to widen it.
