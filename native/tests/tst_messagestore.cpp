// The message database (src/messagestore.cpp): messages kept with no cap and updated in place, a
// chat's newest and older pages, a channel's posts with their replies, a thread, full-text search
// that matches inside words, the old JSON cache imported once, the file readable by the user only,
// and deleted on sign-out. Every test uses a database of its own in a temporary folder.
#include "messagestore.h"
#include "statecache.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

using namespace StateCache;

namespace {
MessageItem msg(const QString &id, qint64 ts, const QString &text, const QString &root = {}, const QString &from = QStringLiteral("Ada Lovelace"))
{
    MessageItem m;
    m.id = id;
    m.timestamp = ts;
    m.content = text;
    m.richText = text.toHtmlEscaped();
    m.rootId = root;
    m.from = from;
    m.fromId = QStringLiteral("8:orgid:") + from.section(QLatin1Char(' '), 0, 0).toLower();
    return m;
}
QStringList ids(const QVector<MessageItem> &items)
{
    QStringList out;
    for (const auto &m : items) out << m.id;
    return out;
}
QStringList hitIds(const QVariantList &hits)
{
    QStringList out;
    for (const QVariant &h : hits) out << h.toMap().value(QStringLiteral("messageId")).toString();
    return out;
}
}

class MessageStoreTest : public QObject
{
    Q_OBJECT
private slots:
    void everyMessageIsKeptWithNoCapAndTheNewestComeFirst()
    {
        QTemporaryDir dir;
        MessageStore store(dir.filePath("messages.db"));
        QVERIFY(store.isOpen());
        QVector<MessageItem> page;
        for (int i = 1; i <= 500; ++i) page << msg(QString::number(i), i, QStringLiteral("message %1").arg(i));
        store.save("19:chat", page);
        QCOMPARE(store.newest("19:chat", 1000).size(), 500);
        QCOMPARE(ids(store.newest("19:chat", 3)), (QStringList{"500", "499", "498"}));
        // Older than a message: the next page up.
        QCOMPARE(ids(store.newest("19:chat", 2, 498)), (QStringList{"497", "496"}));
        QVERIFY(store.has("19:chat"));
        QVERIFY(!store.has("19:other"));
    }

    void aMessageFetchedAgainIsUpdatedNotDoubled()
    {
        QTemporaryDir dir;
        MessageStore store(dir.filePath("messages.db"));
        store.save("19:chat", {msg("1", 1, "first try")});
        MessageItem edited = msg("1", 1, "second try");
        edited.edited = true;
        edited.reactions = {QVariantMap{{"key", "like"}, {"count", 2}}};
        store.save("19:chat", {edited});
        const QVector<MessageItem> kept = store.newest("19:chat", 10);
        QCOMPARE(kept.size(), 1);
        QCOMPARE(kept[0].content, QStringLiteral("second try"));
        QVERIFY(kept[0].edited);
        QCOMPARE(kept[0].reactions.size(), 1);
        // The search follows the edit.
        QVERIFY(store.search("first", 10).isEmpty());
        QCOMPARE(store.search("second", 10).size(), 1);
    }

    void everyFieldComesBackAsSaved()
    {
        QTemporaryDir dir;
        MessageStore store(dir.filePath("messages.db"));
        MessageItem m = msg("7", 70, "look", "5");
        m.clientMessageId = "c7";
        m.time = "2026-11-30T12:00:00Z";
        m.mine = true;
        m.images = {"https://x/a.png", "https://x/b.png"};
        m.files = {QVariantMap{{"name", "a.pdf"}, {"url", "https://x/a.pdf"}}};
        m.mentionsMe = true;
        m.quoteFrom = "Sean";
        m.quoteText = "dang";
        m.quoteTime = 60;
        store.save("19:c@thread.tacv2", {m});
        const MessageItem back = store.newest("19:c@thread.tacv2", 1).value(0);
        QCOMPARE(back.rootId, m.rootId); QCOMPARE(back.clientMessageId, m.clientMessageId); QCOMPARE(back.time, m.time);
        QCOMPARE(back.from, m.from); QCOMPARE(back.fromId, m.fromId); QCOMPARE(back.mine, true); QCOMPARE(back.richText, m.richText);
        QCOMPARE(back.images, m.images); QCOMPARE(back.files, m.files); QCOMPARE(back.mentionsMe, true);
        QCOMPARE(back.quoteFrom, m.quoteFrom); QCOMPARE(back.quoteText, m.quoteText); QCOMPARE(back.quoteTime, m.quoteTime);
    }

    void aChannelGivesItsNewestPostsEachWithAllItsReplies()
    {
        QTemporaryDir dir;
        MessageStore store(dir.filePath("messages.db"));
        // Posts 10, 20, 30 (newest), replies to 10 and 30.
        store.save("19:dev@thread.tacv2", {msg("10", 10, "post a", "10"), msg("11", 11, "reply a", "10"), msg("20", 20, "post b", "20"),
                                           msg("30", 30, "post c", "30"), msg("35", 35, "reply c", "30"), msg("36", 36, "reply c2", "30")});
        QCOMPARE(ids(store.newestPosts("19:dev@thread.tacv2", 2)), (QStringList{"36", "35", "30", "20"}));
        // Older than post 20: post 10 and its reply.
        QCOMPARE(ids(store.newestPosts("19:dev@thread.tacv2", 5, 20)), (QStringList{"11", "10"}));
        // A thread: the post and its replies, oldest first.
        QCOMPARE(ids(store.thread("19:dev@thread.tacv2", "30")), (QStringList{"30", "35", "36"}));
        // A new reply to the oldest post makes it the newest activity, as Teams orders a channel:
        // it comes first, and paging below post 30's activity (36) gives post 20, not post 10.
        store.save("19:dev@thread.tacv2", {msg("40", 40, "late reply a", "10")});
        QCOMPARE(ids(store.newestPosts("19:dev@thread.tacv2", 1)), (QStringList{"40", "11", "10"}));
        QCOMPARE(ids(store.newestPosts("19:dev@thread.tacv2", 1, 36)), (QStringList{"20"}));
    }

    void searchMatchesInsideWordsNewestFirst()
    {
        QTemporaryDir dir;
        MessageStore store(dir.filePath("messages.db"));
        store.save("19:a", {msg("1", 1, "We redeployed the sandbox"), msg("2", 2, "Deploy is green", {}, "Sean Daigneault")});
        store.save("19:b", {msg("3", 3, "nothing here")});
        QCOMPARE(hitIds(store.search("deploy", 10)), (QStringList{"2", "1"})); // inside "redeployed", any case
        // Every word must be there, in the text or the author.
        QCOMPARE(hitIds(store.search("deploy sean", 10)), QStringList{"2"});
        QCOMPARE(hitIds(store.search("deploy nothing", 10)), QStringList{});
        // A hit says where it is.
        const QVariantMap hit = store.search("sandbox", 10).value(0).toMap();
        QCOMPARE(hit.value("conversationId").toString(), QStringLiteral("19:a"));
        QCOMPARE(hit.value("who").toString(), QStringLiteral("Ada Lovelace"));
        QCOMPARE(hit.value("text").toString(), QStringLiteral("We redeployed the sandbox"));
        QCOMPARE(hit.value("timestamp").toLongLong(), qint64(1));
    }

    void shortWordsAndQuotesAreSearchedSafely()
    {
        QTemporaryDir dir;
        MessageStore store(dir.filePath("messages.db"));
        store.save("19:a", {msg("1", 1, "go to the QA env"), msg("2", 2, "100% done \"quoted\""), msg("3", 3, "under_score")});
        // Under three letters: matched as typed, not through the trigram index.
        QCOMPARE(hitIds(store.search("qa", 10)), QStringList{"1"});
        QCOMPARE(hitIds(store.search("qa env", 10)), QStringList{"1"});
        // Quotes and LIKE's wildcards are only text.
        QCOMPARE(hitIds(store.search("\"quoted\"", 10)), QStringList{"2"});
        QCOMPARE(hitIds(store.search("0%", 10)), QStringList{"2"});
        // "_" is not "any letter": "e_" would match the "er" of "under" if it were.
        QCOMPARE(hitIds(store.search("e_", 10)), QStringList{});
        QCOMPARE(hitIds(store.search("r_", 10)), QStringList{"3"});
        QVERIFY(store.search("   ", 10).isEmpty());
    }

    void searchInOneConversationCoversAllOfItsHistory()
    {
        // Ctrl+F in a chat: every message kept for it, however old, and no other chat's.
        QTemporaryDir dir;
        MessageStore store(dir.filePath("messages.db"));
        QVector<MessageItem> chat;
        for (int i = 1; i <= 600; ++i) chat << msg(QString::number(i), i * 1000, i % 100 == 0 ? QString("redeployed the cluster %1").arg(i) : QString("chatter %1").arg(i));
        store.save("19:devops", chat);
        store.save("19:other", {msg("x", 999'000, "deploy elsewhere")});
        int total = 0;
        const QVector<MessageItem> hits = store.searchConversation("19:devops", "deploy", 4, &total);
        QCOMPARE(total, 6);                                         // 100, 200 ... 600
        QCOMPARE(ids(hits), (QStringList{"600", "500", "400", "300"})); // newest first, at most the limit
        QCOMPARE(hits.first().content, QString("redeployed the cluster 600")); // whole messages, ready to show
        QCOMPARE(store.searchConversation("19:devops", "chatter 1", 1000, &total).size(), total);
        QVERIFY(total >= 1);                                        // a short word goes through LIKE
        QVERIFY(store.searchConversation("19:devops", "  ", 10, &total).isEmpty());
        QCOMPARE(total, 0);
    }

    void replyCountsOfChannelPosts()
    {
        QTemporaryDir dir;
        MessageStore store(dir.filePath("messages.db"));
        store.save("19:ch@thread.tacv2", {msg("p1", 1, "post one", "p1"), msg("r1", 2, "a reply", "p1"), msg("r2", 3, "another", "p1"),
                                          msg("p2", 4, "post two", "p2")});
        const QHash<QString, int> counts = store.replyCounts("19:ch@thread.tacv2", {"p1", "p2"});
        QCOMPARE(counts.value("p1"), 2);
        QVERIFY(!counts.contains("p2"));
    }

    void theStretchAfterAMessageForJumpingToIt()
    {
        QTemporaryDir dir;
        MessageStore store(dir.filePath("messages.db"));
        QVector<MessageItem> chat;
        for (int i = 1; i <= 10; ++i) chat << msg(QString::number(i), i * 1000, QString("m%1").arg(i));
        store.save("19:a", chat);
        // The three after message 4, newest first; then the last ones, fewer than asked.
        QCOMPARE(ids(store.newer("19:a", 4000, 3)), (QStringList{"7", "6", "5"}));
        QCOMPARE(ids(store.newer("19:a", 8000, 5)), (QStringList{"10", "9"}));
        QVERIFY(store.newer("19:a", 10000, 5).isEmpty());
        QCOMPARE(store.message("19:a", "6")->content, QString("m6"));
        QVERIFY(!store.message("19:a", "nope"));
        QVERIFY(!store.message("19:b", "6"));

        // A channel: the posts after a time, each with its replies (even replies older than it).
        store.save("19:ch@thread.tacv2", {msg("p1", 1000, "post 1", "p1"), msg("p2", 2000, "post 2", "p2"), msg("r2", 5000, "reply to 2", "p2"),
                                          msg("p3", 3000, "post 3", "p3"), msg("p4", 4000, "post 4", "p4")});
        // By activity: p3 (3000) and p4 (4000) come before p2, whose reply r2 is at 5000.
        QCOMPARE(ids(store.newerPosts("19:ch@thread.tacv2", 1000, 2)), (QStringList{"p4", "p3"}));
        QCOMPARE(ids(store.newerPosts("19:ch@thread.tacv2", 4000, 2)), (QStringList{"r2", "p2"}));
    }

    void deletedMessagesAreNeverFound()
    {
        QTemporaryDir dir;
        MessageStore store(dir.filePath("messages.db"));
        MessageItem gone = msg("1", 1, "secret plans");
        gone.deleted = true;
        store.save("19:a", {gone});
        QVERIFY(store.search("secret", 10).isEmpty());
    }

    void theOldJsonCacheIsImportedOnceAndDeleted()
    {
        QTemporaryDir dir;
        const QString folder = dir.filePath("messages");
        QDir().mkpath(folder);
        QJsonArray arr{messageToJson(msg("2", 2, "newer")), messageToJson(msg("1", 1, "older"))};
        QFile file(folder + "/" + cacheFileName("19:chat"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(QJsonObject{{"conversation", "19:chat"}, {"messages", arr}}).toJson());
        file.close();

        MessageStore store(dir.filePath("messages.db"));
        QCOMPARE(store.importJsonFolder(folder), 2);
        QCOMPARE(ids(store.newest("19:chat", 10)), (QStringList{"2", "1"}));
        QVERIFY(!QDir(folder).exists());
        QCOMPARE(store.importJsonFolder(folder), 0); // nothing left to import
    }

    void theDatabaseIsReadableByTheUserOnly()
    {
        QTemporaryDir dir;
        MessageStore store(dir.filePath("omateams/messages.db"));
        store.save("19:a", {msg("1", 1, "hi")});
        QCOMPARE(QFile::permissions(store.path()) & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther), QFile::Permissions());
        QCOMPARE(QFile::permissions(dir.filePath("omateams")) & (QFile::ReadGroup | QFile::ReadOther | QFile::ExeOther), QFile::Permissions());
    }

    void itSurvivesARestart()
    {
        QTemporaryDir dir;
        { MessageStore store(dir.filePath("messages.db")); store.save("19:a", {msg("1", 1, "kept")}); }
        MessageStore again(dir.filePath("messages.db"));
        QCOMPARE(ids(again.newest("19:a", 10)), QStringList{"1"});
        QCOMPARE(again.search("kept", 10).size(), 1);
    }

    void keptConversationsAndHowFarTheyAreWholeAreRemembered()
    {
        QTemporaryDir dir;
        {
            MessageStore store(dir.filePath("messages.db"));
            QVERIFY(!store.keepsFullHistory("19:a"));
            store.setKeepFullHistory("19:dev@thread.tacv2", true);
            store.setKeepFullHistory("19:a", true);
            HistoryState s;
            s.newest = 900; s.oldest = 100; s.beginning = true; s.gapBefore = 950; s.gapTop = 990; s.checkedAt = 42;
            store.setHistory("19:a", s);
            store.setKeepFullHistory("19:a", false); // unmarked: what was gathered stays
            store.setKeepFullHistory("19:a", true);
        }
        MessageStore again(dir.filePath("messages.db"));
        QVERIFY(again.keepsFullHistory("19:a"));
        QCOMPARE(again.keptConversations(), (QStringList{"19:dev@thread.tacv2", "19:a"})); // in the order marked
        QCOMPARE(again.history("19:a").oldest, qint64(100));
        QVERIFY(again.history("19:a").beginning);
        QCOMPARE(again.history("19:a").gapTop, qint64(990));
        QCOMPARE(again.history("19:none"), HistoryState());
    }

    void aDatabaseOfTheFirstSchemaIsUpgraded()
    {
        // Version 1 (installed 2026-11-30) had another history table, never written to.
        QTemporaryDir dir;
        {
            MessageStore store(dir.filePath("messages.db"));
            store.save("19:a", {msg("1", 1, "kept across the upgrade")});
        }
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "v1");
            db.setDatabaseName(dir.filePath("messages.db"));
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec("DROP TABLE history"));
            QVERIFY(q.exec("CREATE TABLE history (conversation_id TEXT PRIMARY KEY, complete_back_to INTEGER NOT NULL DEFAULT 0, "
                           "reached_beginning INTEGER NOT NULL DEFAULT 0, crawl_before INTEGER NOT NULL DEFAULT 0)"));
            QVERIFY(q.exec("PRAGMA user_version = 1"));
            db.close();
        }
        QSqlDatabase::removeDatabase("v1");
        MessageStore upgraded(dir.filePath("messages.db"));
        QVERIFY(upgraded.isOpen());
        HistoryState s;
        s.oldest = 5;
        upgraded.setHistory("19:a", s);
        QCOMPARE(upgraded.history("19:a").oldest, qint64(5));
        QCOMPARE(upgraded.newest("19:a", 10).size(), 1);
    }

    void signingOutDeletesIt()
    {
        QTemporaryDir dir;
        MessageStore store(dir.filePath("messages.db"));
        store.save("19:a", {msg("1", 1, "hi")});
        store.destroy();
        QVERIFY(!store.isOpen());
        QVERIFY(!QFile::exists(store.path()));
        QVERIFY(!QFile::exists(store.path() + "-wal"));
        QVERIFY(store.newest("19:a", 10).isEmpty());
    }
};

QTEST_GUILESS_MAIN(MessageStoreTest)
#include "tst_messagestore.moc"
