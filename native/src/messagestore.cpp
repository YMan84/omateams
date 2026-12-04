#include "messagestore.h"

#include "statecache.h"

#include <QAtomicInt>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>

Q_LOGGING_CATEGORY(lcStore, "omateams.store", QtInfoMsg)

using namespace StateCache;

namespace {
QAtomicInt g_connections;

// The tables, in the order they are made (PRAGMA user_version counts the schema's versions).
const char *const kSchema[] = {
    R"(CREATE TABLE IF NOT EXISTS messages (
        rowid INTEGER PRIMARY KEY,
        conversation_id TEXT NOT NULL,
        id TEXT NOT NULL,
        root_id TEXT NOT NULL DEFAULT '',
        client_message_id TEXT NOT NULL DEFAULT '',
        timestamp INTEGER NOT NULL DEFAULT 0,
        time TEXT NOT NULL DEFAULT '',
        author TEXT NOT NULL DEFAULT '',
        author_id TEXT NOT NULL DEFAULT '',
        mine INTEGER NOT NULL DEFAULT 0,
        content TEXT NOT NULL DEFAULT '',
        rich_text TEXT NOT NULL DEFAULT '',
        images TEXT NOT NULL DEFAULT '[]',
        files TEXT NOT NULL DEFAULT '[]',
        reactions TEXT NOT NULL DEFAULT '[]',
        edited INTEGER NOT NULL DEFAULT 0,
        deleted INTEGER NOT NULL DEFAULT 0,
        mentions_me INTEGER NOT NULL DEFAULT 0,
        quote_from TEXT NOT NULL DEFAULT '',
        quote_text TEXT NOT NULL DEFAULT '',
        quote_time INTEGER NOT NULL DEFAULT 0,
        UNIQUE (conversation_id, id)))",
    "CREATE INDEX IF NOT EXISTS messages_by_time ON messages (conversation_id, timestamp)",
    "CREATE INDEX IF NOT EXISTS messages_by_root ON messages (conversation_id, root_id, timestamp)",
    "CREATE VIRTUAL TABLE IF NOT EXISTS messages_fts USING fts5(content, author, content='messages', content_rowid='rowid', tokenize='trigram')",
    R"(CREATE TRIGGER IF NOT EXISTS messages_ai AFTER INSERT ON messages BEGIN
        INSERT INTO messages_fts (rowid, content, author) VALUES (new.rowid, new.content, new.author); END)",
    R"(CREATE TRIGGER IF NOT EXISTS messages_ad AFTER DELETE ON messages BEGIN
        INSERT INTO messages_fts (messages_fts, rowid, content, author) VALUES ('delete', old.rowid, old.content, old.author); END)",
    R"(CREATE TRIGGER IF NOT EXISTS messages_au AFTER UPDATE ON messages BEGIN
        INSERT INTO messages_fts (messages_fts, rowid, content, author) VALUES ('delete', old.rowid, old.content, old.author);
        INSERT INTO messages_fts (rowid, content, author) VALUES (new.rowid, new.content, new.author); END)",
    // For "Keep full history": which conversations are crawled (the history table: kUpgrade2).
    "CREATE TABLE IF NOT EXISTS conversations (id TEXT PRIMARY KEY, keep_full_history INTEGER NOT NULL DEFAULT 0)",
    // Each post (a chat's message is its own post) with its reply count and last reply.
    R"(CREATE VIEW IF NOT EXISTS threads AS
        SELECT p.conversation_id, p.id AS root_id, p.author, p.timestamp, p.content,
               (SELECT count(*) FROM messages r WHERE r.conversation_id = p.conversation_id AND r.root_id = p.id AND r.id <> p.id) AS replies,
               (SELECT max(r.timestamp) FROM messages r WHERE r.conversation_id = p.conversation_id AND r.root_id = p.id AND r.id <> p.id) AS last_reply
        FROM messages p WHERE p.root_id = p.id OR p.root_id = '')",
    "PRAGMA user_version = 1",
};

// Version 2: how far each kept conversation is whole (HistoryState); version 1's history table was
// never written to.
const char *const kUpgrade2[] = {
    "DROP TABLE IF EXISTS history",
    R"(CREATE TABLE history (conversation_id TEXT PRIMARY KEY, newest INTEGER NOT NULL DEFAULT 0, oldest INTEGER NOT NULL DEFAULT 0,
        beginning INTEGER NOT NULL DEFAULT 0, gap_before INTEGER NOT NULL DEFAULT 0, gap_top INTEGER NOT NULL DEFAULT 0,
        checked_at INTEGER NOT NULL DEFAULT 0))",
    "PRAGMA user_version = 2",
};
// The schema this build writes and reads (PRAGMA user_version).
constexpr int kSchemaVersion = 2;

const char kColumns[] = "conversation_id, id, root_id, client_message_id, timestamp, time, author, author_id, mine, content, rich_text, "
                        "images, files, reactions, edited, deleted, mentions_me, quote_from, quote_text, quote_time";

// Qt binds an empty QString as SQL NULL, which the columns refuse: an empty text instead.
QVariant text(const QString &s) { return s.isNull() ? QVariant(QStringLiteral("")) : QVariant(s); }

QString json(const QVariantList &list) { return QString::fromUtf8(QJsonDocument(QJsonArray::fromVariantList(list)).toJson(QJsonDocument::Compact)); }
QVariantList list(const QString &json) { return QJsonDocument::fromJson(json.toUtf8()).array().toVariantList(); }

MessageItem fromRow(const QSqlQuery &q)
{
    MessageItem m;
    m.id = q.value(QStringLiteral("id")).toString();
    m.rootId = q.value(QStringLiteral("root_id")).toString();
    m.clientMessageId = q.value(QStringLiteral("client_message_id")).toString();
    m.timestamp = q.value(QStringLiteral("timestamp")).toLongLong();
    m.time = q.value(QStringLiteral("time")).toString();
    m.from = q.value(QStringLiteral("author")).toString();
    m.fromId = q.value(QStringLiteral("author_id")).toString();
    m.mine = q.value(QStringLiteral("mine")).toBool();
    m.content = q.value(QStringLiteral("content")).toString();
    m.richText = q.value(QStringLiteral("rich_text")).toString();
    for (const QVariant &i : list(q.value(QStringLiteral("images")).toString())) m.images << i.toString();
    m.files = list(q.value(QStringLiteral("files")).toString());
    m.reactions = list(q.value(QStringLiteral("reactions")).toString());
    m.edited = q.value(QStringLiteral("edited")).toBool();
    m.deleted = q.value(QStringLiteral("deleted")).toBool();
    m.mentionsMe = q.value(QStringLiteral("mentions_me")).toBool();
    m.quoteFrom = q.value(QStringLiteral("quote_from")).toString();
    m.quoteText = q.value(QStringLiteral("quote_text")).toString();
    m.quoteTime = q.value(QStringLiteral("quote_time")).toLongLong();
    return m;
}

QVector<MessageItem> rows(QSqlQuery &q)
{
    QVector<MessageItem> out;
    while (q.next()) out.push_back(fromRow(q));
    return out;
}

// A word for an FTS5 match: quoted, a quote inside doubled.
QString ftsWord(QString word) { return QLatin1Char('"') + word.replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"'); }
// A word for LIKE: its wildcards and the escape character taken literally.
QString likeWord(QString word)
{
    word.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('%'), QStringLiteral("\\%")).replace(QLatin1Char('_'), QStringLiteral("\\_"));
    return QLatin1Char('%') + word + QLatin1Char('%');
}
}

MessageStore::MessageStore(const QString &path, Access access) : m_path(path), m_connection(QStringLiteral("omateams-store-%1").arg(++g_connections))
{
    if (access == Access::ReadOnly) {
        if (!QFileInfo::exists(path)) return; // a reader never makes the database
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connection);
            db.setDatabaseName(path);
            db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
            if (!db.open()) {
                qCWarning(lcStore) << "cannot read the message database:" << db.lastError().text();
                return;
            }
        }
        QSqlQuery version(QSqlDatabase::database(m_connection));
        const int schema = version.exec(QStringLiteral("PRAGMA user_version")) && version.next() ? version.value(0).toInt() : -1;
        if (schema != kSchemaVersion) {
            qCWarning(lcStore) << "the message database has schema" << schema << "and this build reads" << kSchemaVersion;
            return;
        }
        m_open = true;
        return;
    }
    const QString folder = QFileInfo(path).absolutePath();
    QDir().mkpath(folder);
    QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connection);
        db.setDatabaseName(path);
        if (!db.open()) {
            qCWarning(lcStore) << "cannot open the message database:" << db.lastError().text();
            return;
        }
    }
    // The account's messages: readable by the user only (the journal files take the same rights).
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    exec(QStringLiteral("PRAGMA journal_mode = WAL")); // a reader process can read beside the writer
    exec(QStringLiteral("PRAGMA synchronous = NORMAL"));
    QSqlQuery version(QSqlDatabase::database(m_connection));
    const int schema = version.exec(QStringLiteral("PRAGMA user_version")) && version.next() ? version.value(0).toInt() : 0;
    version.finish(); // a statement left open would lock the tables the upgrade drops
    if (schema < 1)
        for (const char *sql : kSchema)
            if (!exec(QString::fromUtf8(sql))) return;
    if (schema < 2)
        for (const char *sql : kUpgrade2)
            if (!exec(QString::fromUtf8(sql))) return;
    m_open = true;
}

MessageStore::~MessageStore()
{
    if (QSqlDatabase::contains(m_connection)) {
        QSqlDatabase::database(m_connection, false).close();
        QSqlDatabase::removeDatabase(m_connection);
    }
}

bool MessageStore::exec(const QString &sql) const
{
    QSqlQuery q(QSqlDatabase::database(m_connection));
    if (q.exec(sql)) return true;
    qCWarning(lcStore).noquote() << "database:" << q.lastError().text() << "in" << sql.simplified().left(80);
    return false;
}

void MessageStore::save(const QString &conversationId, const QVector<MessageItem> &messages)
{
    if (!m_open || messages.isEmpty()) return;
    QSqlDatabase db = QSqlDatabase::database(m_connection);
    db.transaction();
    QSqlQuery q(db);
    q.prepare(QStringLiteral("INSERT INTO messages (%1) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
                             "ON CONFLICT (conversation_id, id) DO UPDATE SET root_id = excluded.root_id, "
                             "client_message_id = excluded.client_message_id, timestamp = excluded.timestamp, time = excluded.time, "
                             "author = excluded.author, author_id = excluded.author_id, mine = excluded.mine, content = excluded.content, "
                             "rich_text = excluded.rich_text, images = excluded.images, files = excluded.files, reactions = excluded.reactions, "
                             "edited = excluded.edited, deleted = excluded.deleted, mentions_me = excluded.mentions_me, "
                             "quote_from = excluded.quote_from, quote_text = excluded.quote_text, quote_time = excluded.quote_time")
                  .arg(QLatin1String(kColumns)));
    for (const MessageItem &m : messages) {
        if (m.id.isEmpty()) continue;
        QVariantList images;
        for (const QString &i : m.images) images << i;
        const QVariantList values{text(conversationId), text(m.id), text(m.rootId), text(m.clientMessageId), m.timestamp, text(m.time),
                                  text(m.from), text(m.fromId), m.mine, text(m.content), text(m.richText), json(images), json(m.files),
                                  json(m.reactions), m.edited, m.deleted, m.mentionsMe, text(m.quoteFrom), text(m.quoteText), m.quoteTime};
        for (int i = 0; i < values.size(); ++i) q.bindValue(i, values[i]);
        if (!q.exec()) qCWarning(lcStore) << "cannot keep a message:" << q.lastError().text();
    }
    db.commit();
}

QString MessageStore::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/messages.db");
}

QHash<QString, MessageStore::Kept> MessageStore::keptConversationsStats() const
{
    QHash<QString, Kept> out;
    if (!m_open) return out;
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.exec(QStringLiteral("SELECT conversation_id, COUNT(*), MAX(timestamp) FROM messages WHERE deleted = 0 GROUP BY conversation_id"));
    while (q.next()) out.insert(q.value(0).toString(), {q.value(1).toInt(), q.value(2).toLongLong()});
    return out;
}

QVector<MessageItem> MessageStore::newest(const QString &conversationId, int limit, qint64 before) const
{
    if (!m_open) return {};
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("SELECT * FROM messages WHERE conversation_id = ? %1 ORDER BY timestamp DESC, id DESC LIMIT ?")
                  .arg(before > 0 ? QStringLiteral("AND timestamp < ?") : QString()));
    q.addBindValue(conversationId);
    if (before > 0) q.addBindValue(before);
    q.addBindValue(limit);
    q.exec();
    return rows(q);
}

namespace {
// A channel's posts with their activity (the newest reply's time, the post's own without one),
// the order Teams shows them in.
const char kPostsByActivity[] =
    "posts AS (SELECT p.id, MAX(p.timestamp, IFNULL((SELECT MAX(r.timestamp) FROM messages r WHERE r.conversation_id = p.conversation_id "
    "AND r.root_id = p.id AND r.id != p.id), 0)) AS activity FROM messages p WHERE p.conversation_id = ? AND (p.root_id = '' OR p.root_id = p.id))";
}

QVector<MessageItem> MessageStore::newestPosts(const QString &conversationId, int limit, qint64 before) const
{
    if (!m_open) return {};
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("WITH %1, chosen AS (SELECT id FROM posts %2 ORDER BY activity DESC, id DESC LIMIT ?) "
                             "SELECT * FROM messages WHERE conversation_id = ? AND (id IN chosen OR root_id IN chosen) ORDER BY timestamp DESC, id DESC")
                  .arg(QLatin1String(kPostsByActivity), before > 0 ? QStringLiteral("WHERE activity < ?") : QString()));
    q.addBindValue(conversationId);
    if (before > 0) q.addBindValue(before);
    q.addBindValue(limit);
    q.addBindValue(conversationId);
    q.exec();
    return rows(q);
}

QVector<MessageItem> MessageStore::newer(const QString &conversationId, qint64 after, int limit) const
{
    if (!m_open) return {};
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("SELECT * FROM (SELECT * FROM messages WHERE conversation_id = ? AND timestamp > ? ORDER BY timestamp, id LIMIT ?) "
                             "ORDER BY timestamp DESC, id DESC"));
    q.addBindValue(conversationId);
    q.addBindValue(after);
    q.addBindValue(limit);
    q.exec();
    return rows(q);
}

QVector<MessageItem> MessageStore::newerPosts(const QString &conversationId, qint64 after, int limit) const
{
    if (!m_open) return {};
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("WITH %1, chosen AS (SELECT id FROM posts WHERE activity > ? ORDER BY activity, id LIMIT ?) "
                             "SELECT * FROM messages WHERE conversation_id = ? AND (id IN chosen OR root_id IN chosen) ORDER BY timestamp DESC, id DESC")
                  .arg(QLatin1String(kPostsByActivity)));
    q.addBindValue(conversationId);
    q.addBindValue(after);
    q.addBindValue(limit);
    q.addBindValue(conversationId);
    q.exec();
    return rows(q);
}

std::optional<MessageItem> MessageStore::message(const QString &conversationId, const QString &id) const
{
    if (!m_open) return std::nullopt;
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("SELECT * FROM messages WHERE conversation_id = ? AND id = ?"));
    q.addBindValue(conversationId);
    q.addBindValue(id);
    q.exec();
    const QVector<MessageItem> found = rows(q);
    if (found.isEmpty()) return std::nullopt;
    return found.first();
}

QVector<MessageItem> MessageStore::thread(const QString &conversationId, const QString &rootId) const
{
    if (!m_open) return {};
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("SELECT * FROM messages WHERE conversation_id = ? AND (id = ? OR root_id = ?) ORDER BY timestamp, id"));
    q.addBindValue(conversationId);
    q.addBindValue(rootId);
    q.addBindValue(rootId);
    q.exec();
    return rows(q);
}

bool MessageStore::has(const QString &conversationId) const
{
    if (!m_open) return false;
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("SELECT 1 FROM messages WHERE conversation_id = ? LIMIT 1"));
    q.addBindValue(conversationId);
    return q.exec() && q.next();
}

namespace {
// The FROM and WHERE of a search for every word of `query` (deleted messages never), in one
// conversation when `conversationId` is set, and the values to bind in order. Words of three
// letters or more go through the trigram index; shorter ones (which it cannot match) are looked
// for in the text and the author as they are. Empty when there is no word.
struct SearchSql {
    QString fromWhere;
    QVariantList binds;
};
SearchSql searchSql(const QString &query, const QString &conversationId)
{
    QStringList match, likes;
    for (const QString &word : query.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        if (word.size() >= 3) match << ftsWord(word);
        else likes << likeWord(word);
    }
    if (match.isEmpty() && likes.isEmpty()) return {};
    SearchSql s;
    s.fromWhere = match.isEmpty()
        ? QStringLiteral("FROM messages m WHERE m.deleted = 0")
        : QStringLiteral("FROM messages_fts f JOIN messages m ON m.rowid = f.rowid WHERE messages_fts MATCH ? AND m.deleted = 0");
    if (!match.isEmpty()) s.binds << match.join(QLatin1Char(' '));
    if (!conversationId.isEmpty()) {
        s.fromWhere += QStringLiteral(" AND m.conversation_id = ?");
        s.binds << conversationId;
    }
    for (const QString &like : std::as_const(likes)) {
        s.fromWhere += QStringLiteral(" AND (m.content LIKE ? ESCAPE '\\' OR m.author LIKE ? ESCAPE '\\')");
        s.binds << like << like;
    }
    return s;
}
} // namespace

QVector<MessageItem> MessageStore::searchConversation(const QString &conversationId, const QString &query, int limit, int *total) const
{
    if (total) *total = 0;
    if (!m_open || conversationId.isEmpty()) return {};
    const SearchSql s = searchSql(query, conversationId);
    if (s.fromWhere.isEmpty()) return {};
    QSqlQuery q(QSqlDatabase::database(m_connection));
    if (total) {
        q.prepare(QStringLiteral("SELECT count(*) ") + s.fromWhere);
        for (const QVariant &v : s.binds) q.addBindValue(v);
        if (q.exec() && q.next()) *total = q.value(0).toInt();
    }
    q.prepare(QStringLiteral("SELECT m.* ") + s.fromWhere + QStringLiteral(" ORDER BY m.timestamp DESC, m.id DESC LIMIT ?"));
    for (const QVariant &v : s.binds) q.addBindValue(v);
    q.addBindValue(limit);
    if (!q.exec()) {
        qCWarning(lcStore) << "search in a conversation:" << q.lastError().text();
        return {};
    }
    return rows(q);
}

QHash<QString, int> MessageStore::replyCounts(const QString &conversationId, const QStringList &postIds) const
{
    QHash<QString, int> counts;
    if (!m_open || postIds.isEmpty()) return counts;
    QSqlQuery q(QSqlDatabase::database(m_connection));
    QStringList marks;
    for (qsizetype i = 0; i < postIds.size(); ++i) marks << QStringLiteral("?");
    q.prepare(QStringLiteral("SELECT root_id, count(*) FROM messages WHERE conversation_id = ? AND root_id != id AND root_id IN (%1) GROUP BY root_id")
                  .arg(marks.join(QLatin1Char(','))));
    q.addBindValue(conversationId);
    for (const QString &id : postIds) q.addBindValue(id);
    if (q.exec())
        while (q.next()) counts.insert(q.value(0).toString(), q.value(1).toInt());
    return counts;
}

QVariantList MessageStore::search(const QString &query, int limit) const
{
    if (!m_open) return {};
    const SearchSql s = searchSql(query, {});
    if (s.fromWhere.isEmpty()) return {};
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("SELECT m.* ") + s.fromWhere + QStringLiteral(" ORDER BY m.timestamp DESC LIMIT ?"));
    for (const QVariant &v : s.binds) q.addBindValue(v);
    q.addBindValue(limit);
    if (!q.exec()) {
        qCWarning(lcStore) << "search:" << q.lastError().text();
        return {};
    }
    QVariantList hits;
    while (q.next())
        hits << QVariantMap{{QStringLiteral("conversationId"), q.value(QStringLiteral("conversation_id"))},
                            {QStringLiteral("messageId"), q.value(QStringLiteral("id"))},
                            {QStringLiteral("rootId"), q.value(QStringLiteral("root_id"))},
                            {QStringLiteral("who"), q.value(QStringLiteral("author"))},
                            {QStringLiteral("fromMri"), q.value(QStringLiteral("author_id"))},
                            {QStringLiteral("text"), q.value(QStringLiteral("content")).toString().simplified()},
                            {QStringLiteral("timestamp"), q.value(QStringLiteral("timestamp"))}};
    return hits;
}

int MessageStore::importJsonFolder(const QString &folder)
{
    const QDir dir(folder);
    if (!m_open || !dir.exists()) return 0;
    int count = 0;
    for (const QString &name : dir.entryList({QStringLiteral("*.json")}, QDir::Files)) {
        QString conversationId;
        const QVector<MessageItem> items = readMessagesFile(dir.filePath(name), &conversationId);
        if (!conversationId.isEmpty() && !items.isEmpty()) {
            save(conversationId, items);
            count += int(items.size());
        }
        QFile::remove(dir.filePath(name));
    }
    QDir().rmdir(folder);
    return count;
}

void MessageStore::setKeepFullHistory(const QString &conversationId, bool keep)
{
    if (!m_open) return;
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("INSERT INTO conversations (id, keep_full_history) VALUES (?, ?) "
                             "ON CONFLICT (id) DO UPDATE SET keep_full_history = excluded.keep_full_history"));
    q.addBindValue(text(conversationId));
    q.addBindValue(keep);
    q.exec();
}

bool MessageStore::keepsFullHistory(const QString &conversationId) const
{
    if (!m_open) return false;
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("SELECT keep_full_history FROM conversations WHERE id = ?"));
    q.addBindValue(conversationId);
    return q.exec() && q.next() && q.value(0).toBool();
}

QStringList MessageStore::keptConversations() const
{
    if (!m_open) return {};
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.exec(QStringLiteral("SELECT id FROM conversations WHERE keep_full_history = 1 ORDER BY rowid"));
    QStringList out;
    while (q.next()) out << q.value(0).toString();
    return out;
}

HistoryState MessageStore::history(const QString &conversationId) const
{
    HistoryState s;
    if (!m_open) return s;
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("SELECT newest, oldest, beginning, gap_before, gap_top, checked_at FROM history WHERE conversation_id = ?"));
    q.addBindValue(conversationId);
    if (q.exec() && q.next()) {
        s.newest = q.value(0).toLongLong();
        s.oldest = q.value(1).toLongLong();
        s.beginning = q.value(2).toBool();
        s.gapBefore = q.value(3).toLongLong();
        s.gapTop = q.value(4).toLongLong();
        s.checkedAt = q.value(5).toLongLong();
    }
    return s;
}

void MessageStore::setHistory(const QString &conversationId, const HistoryState &s)
{
    if (!m_open) return;
    QSqlQuery q(QSqlDatabase::database(m_connection));
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO history (conversation_id, newest, oldest, beginning, gap_before, gap_top, checked_at) "
                             "VALUES (?, ?, ?, ?, ?, ?, ?)"));
    for (const QVariant &v : {text(conversationId), QVariant(s.newest), QVariant(s.oldest), QVariant(s.beginning), QVariant(s.gapBefore),
                              QVariant(s.gapTop), QVariant(s.checkedAt)})
        q.addBindValue(v);
    q.exec();
}

void MessageStore::destroy()
{
    if (QSqlDatabase::contains(m_connection)) {
        QSqlDatabase::database(m_connection, false).close();
        QSqlDatabase::removeDatabase(m_connection);
    }
    m_open = false;
    for (const QString &suffix : {QString(), QStringLiteral("-wal"), QStringLiteral("-shm")}) QFile::remove(m_path + suffix);
}
