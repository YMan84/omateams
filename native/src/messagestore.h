#pragma once

#include "models.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <optional>

// How much of a conversation's history is kept whole, for "Keep full history" (historycrawler.h):
// every message from `newest` back to `oldest` is in the database, back to the first one when
// `beginning`. A gap (more new messages arrived than a page holds) is filled from `gapBefore` down to
// `newest`; `gapTop` becomes `newest` once it is closed. All times are ms since the epoch; 0 is none.
struct HistoryState {
    qint64 newest = 0;
    qint64 oldest = 0;
    bool beginning = false;
    qint64 gapBefore = 0;
    qint64 gapTop = 0;
    qint64 checkedAt = 0; // the last look for new messages above `newest`
    bool operator==(const HistoryState &) const = default;
};

// Every message OmaTeams has fetched, kept in an SQLite database (~/.local/share/omateams/omateams/
// messages.db, readable by the user only), with no cap: what was scrolled to, crawled ("Keep full
// history") or fetched for search stays, for reading offline and for searching. Messages are kept
// as fetched: a channel's posts and their replies side by side, a reply's rootId naming its post (a
// post's is its own id or empty, and a chat's messages have none). Search is FTS5 with the trigram tokenizer, so a word matches
// inside other words ("deploy" finds "redeployed").
//
// Tables: messages (one row per conversation and message id), messages_fts (the index, kept in step
// by triggers), conversations and history (for "Keep full history"), and the view threads (each post
// with its reply count and last reply).
class MessageStore
{
public:
    // ReadOnly is for omateams-read (read-only-reader-command): SQLite opens the file read-only, a
    // missing file is not made, nothing is upgraded, and the store is open only for the schema this
    // build knows. Every write then fails, and the queries read beside the app's own store (WAL).
    enum class Access { ReadWrite, ReadOnly };
    // Opens (or makes) the database at `path`. isOpen() says whether that worked.
    explicit MessageStore(const QString &path, Access access = Access::ReadWrite);
    ~MessageStore();
    MessageStore(const MessageStore &) = delete;
    MessageStore &operator=(const MessageStore &) = delete;

    // The app's database: ~/.local/share/omateams/omateams/messages.db (history to keep, not a cache).
    static QString defaultPath();

    bool isOpen() const { return m_open; }
    QString path() const { return m_path; }

    // Adds the messages, or updates those already kept (an edit, a deletion, new reactions).
    void save(const QString &conversationId, const QVector<MessageItem> &messages);

    // A chat's newest messages, newest first, at most `limit`; with `before` > 0, those older than it.
    QVector<MessageItem> newest(const QString &conversationId, int limit, qint64 before = 0) const;
    // A channel's posts of the newest activity (with `before` > 0, activity older than it), at most
    // `limit`, each with all its replies: ready for splitChannelMessages (which orders them). A
    // post's activity is its newest reply's time, its own without one: the order Teams shows.
    QVector<MessageItem> newestPosts(const QString &conversationId, int limit, qint64 before = 0) const;
    // The `limit` messages right after `after` (a chat's; for a channel newerPosts), newest first:
    // the next page down from a stretch of history shown (jump to a message).
    QVector<MessageItem> newer(const QString &conversationId, qint64 after, int limit) const;
    // A channel's `limit` posts of activity right after `after`, each with all its replies.
    QVector<MessageItem> newerPosts(const QString &conversationId, qint64 after, int limit) const;
    // One message, if kept.
    std::optional<MessageItem> message(const QString &conversationId, const QString &id) const;
    // A thread: the post `rootId` and its replies, oldest first.
    QVector<MessageItem> thread(const QString &conversationId, const QString &rootId) const;
    bool has(const QString &conversationId) const;

    // Messages holding every word of `query` (in their text or author), newest first, at most
    // `limit`; deleted ones never. Each is {conversationId, messageId, rootId, who, fromMri, text, timestamp}.
    QVariantList search(const QString &query, int limit) const;
    // The same search in one conversation (Ctrl+F): its matching messages, newest first, at most
    // `limit`; `total` gets how many match in all.
    QVector<MessageItem> searchConversation(const QString &conversationId, const QString &query, int limit, int *total = nullptr) const;
    // How many replies are kept for each of these channel posts (those with none are left out).
    QHash<QString, int> replyCounts(const QString &conversationId, const QStringList &postIds) const;
    // Every conversation with messages kept: how many (deleted ones not counted) and the newest's time.
    struct Kept { int count = 0; qint64 newest = 0; };
    QHash<QString, Kept> keptConversationsStats() const;

    // The old JSON cache (one file per conversation, statecache.h): every file in `folder` is
    // imported and then deleted, and the folder with it. Returns how many messages came in.
    int importJsonFolder(const QString &folder);

    // "Keep full history": the conversations marked (in the order they were), and how far each is kept.
    // Unmarking keeps what was gathered.
    void setKeepFullHistory(const QString &conversationId, bool keep);
    bool keepsFullHistory(const QString &conversationId) const;
    QStringList keptConversations() const;
    HistoryState history(const QString &conversationId) const;
    void setHistory(const QString &conversationId, const HistoryState &state);

    // Deletes the database and its journal (signing out), leaving the store closed.
    void destroy();

private:
    bool exec(const QString &sql) const;

    QString m_path;
    QString m_connection;
    bool m_open = false;
};
