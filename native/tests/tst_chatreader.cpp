// omateams-read (src/chatreader.cpp, the read-only MessageStore, read-only-reader-command): a store
// opened read-only never makes or changes the database and reads beside a writer; a conversation is
// found by its id or the words of its title, a one-to-one chat or a channel winning as asked; last,
// threads, thread and search print what an agent needs, and --json the same as JSON.
#include "chatreader.h"
#include "messagestore.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>

namespace {
const qint64 kBase = 1764781500000; // 2025-12-03, minutes are added
const QString kSean = QStringLiteral("19:me_sean@unq.gbl.spaces");
const QString kGroup = QStringLiteral("19:group@thread.v2");
const QString kChannel = QStringLiteral("19:devops@thread.skype");
const QString kMeeting = QStringLiteral("19:meeting_round@thread.v2");
const QString kUntitled = QStringLiteral("19:old@thread.v2");
const QString kNamedSean = QStringLiteral("19:named@thread.v2"); // a group chat called just "Sean"
const QString kEmptyChannel = QStringLiteral("19:general@thread.skype"); // nothing kept

MessageItem msg(const QString &id, int minute, const QString &text, const QString &from = QStringLiteral("Sean Daigneault"), const QString &root = {})
{
    MessageItem m;
    m.id = id;
    m.timestamp = kBase + minute * 60000LL;
    m.content = text;
    m.from = from;
    m.rootId = root;
    return m;
}

QString at(int minute) { return ChatReader::when(kBase + minute * 60000LL); }
}

class ChatReaderTest : public QObject
{
    Q_OBJECT
    QTemporaryDir dir;
    std::unique_ptr<MessageStore> store;
    std::unique_ptr<ChatReader> reader;

    QString db() const { return dir.filePath("messages.db"); }
    QString chatsFile() const { return dir.filePath("chats.tsv"); }

private slots:
    void initTestCase()
    {
        QVERIFY(dir.isValid());
        {
            MessageStore writer(db());
            QVERIFY(writer.isOpen());
            QVector<MessageItem> sean;
            for (int i = 1; i <= 11; ++i) sean << msg(QString::number(i), i, QStringLiteral("message %1").arg(i));
            MessageItem plan = msg("12", 12, "see the plan");
            plan.images = {"https://pictures.example/1"};
            plan.files = {QVariantMap{{"name", "plan.txt"}, {"url", "https://files.example/plan.txt"}}};
            plan.reactions = {QVariantMap{{"emoji", "❤️"}, {"count", 1}, {"names", "Lindsey Wilson"}}};
            plan.edited = true;
            MessageItem gone = msg("14", 14, "never shown");
            gone.deleted = true;
            MessageItem mine = msg("15", 15, "first line\nsecond line", "Yuriy Zinchuk");
            mine.mine = true;
            mine.quoteFrom = "Sean Daigneault";
            mine.quoteText = "plain";
            sean << plan << msg("13", 13, "plain") << gone << mine;
            writer.save(kSean, sean);
            writer.save(kGroup, {msg("g1", 1, "hello all, the deploy is done", "Nisha Bhambhani")});
            // Threads by activity: p1 (its reply at 50), p3 (its reply at 45), p2 (no reply, 30).
            writer.save(kChannel, {msg("p1", 10, "deploy window tonight?", "Eddie George", "p1"), msg("r1", 50, "yes, at nine", "Sean Daigneault", "p1"),
                                   msg("p2", 30, "certificates renewed", "Eddie George", "p2"), msg("p3", 40, "who owns the runner?", "Ada Lovelace", "p3"),
                                   msg("r3", 45, "I do", "Yuriy Zinchuk", "p3")});
            writer.save(kMeeting, {msg("m1", 5, "agenda attached")});
            writer.save(kUntitled, {msg("o1", 1, "an old chat")});
            writer.save(kNamedSean, {msg("n1", 1, "a chat someone named Sean", "Kenneth Eisner")});
        }
        QFile file(chatsFile());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QStringLiteral("Sean Daigneault\tfirst line\t\t%1\nDevOps › DEVOPS\tI do\t●\t%2\nNisha, Eddie and Sean\thello\t\t%3\n"
                                  "DevOPS Round Table\tagenda\t\t%4\nSean\tnamed\t\t%5\nDevOps › General\t\t\t%6\n")
                       .arg(kSean, kChannel, kGroup, kMeeting, kNamedSean, kEmptyChannel)
                       .toUtf8());
        file.close();
        store = std::make_unique<MessageStore>(db(), MessageStore::Access::ReadOnly);
        QVERIFY(store->isOpen());
        reader = std::make_unique<ChatReader>(*store, chatsFile());
    }

    void cleanupTestCase()
    {
        reader.reset();
        store.reset();
    }

    void aReadOnlyStoreNeverMakesTheDatabase()
    {
        const QString missing = dir.filePath("none/messages.db");
        MessageStore none(missing, MessageStore::Access::ReadOnly);
        QVERIFY(!none.isOpen());
        QVERIFY(!QFile::exists(missing));
        QVERIFY(!QFile::exists(dir.filePath("none")));
    }

    void aReadOnlyStoreChangesNothing()
    {
        store->save(kSean, {msg("99", 99, "written by a reader")});
        QVERIFY(!store->message(kSean, "99"));
        QCOMPARE(store->keptConversationsStats().value(kSean).count, 14); // 15 saved, one deleted
    }

    void itReadsBesideTheAppWritingTheDatabase()
    {
        MessageStore writer(db()); // the app, running
        QVERIFY(writer.isOpen());
        writer.save(kGroup, {msg("g2", 2, "a second message", "Eddie George")});
        QVERIFY(store->message(kGroup, "g2"));
        QCOMPARE(reader->find(kGroup, ChatReader::Prefer::Chats).conversation.kept, 2);
    }

    void aConversationIsFoundByIdOrTitle()
    {
        using P = ChatReader::Prefer;
        // Several titles hold "sean", one is just "Sean": the only one-to-one chat still wins.
        QCOMPARE(reader->find("sean", P::Chats).conversation.id, kSean);
        QCOMPARE(reader->find("Nisha, Eddie and Sean", P::Chats).conversation.id, kGroup); // the title itself
        QCOMPARE(reader->find(kMeeting, P::Chats).conversation.kind, QStringLiteral("meeting chat"));
        // "devops" is a channel, a meeting chat and a channel with nothing kept (left out): the
        // channel only when channels are wanted.
        const ChatReader::Found chats = reader->find("devops", P::Chats);
        QVERIFY(!chats.ok);
        QCOMPARE(chats.candidates.size(), 2);
        QCOMPARE(reader->find("devops", P::Channels).conversation.id, kChannel);
        QVERIFY(!reader->find("nobody", P::Chats).ok);
        QVERIFY(reader->find("nobody", P::Chats).candidates.isEmpty());
        // Known only to the database: listed last, found by its id.
        QCOMPARE(reader->conversations().last().id, kUntitled);
        QCOMPARE(reader->find(kUntitled, P::Chats).conversation.kind, QStringLiteral("group chat"));
    }

    void lastPrintsTheNewestMessagesOldestFirst()
    {
        const ChatReader::Output out = reader->last("sean", 3, false);
        QCOMPARE(out.status, 0);
        // The deleted message is left out; what is attached and the quote go on lines of their own.
        QCOMPARE(out.text, QStringLiteral("Sean Daigneault (one-to-one chat, %1)\n"
                                          "The 3 newest messages kept, oldest first.\n\n"
                                          "%2  Sean Daigneault: see the plan\n"
                                          "    [picture]  [file plan.txt https://files.example/plan.txt]  reactions: ❤️ Lindsey Wilson  (edited)\n"
                                          "%3  Sean Daigneault: plain\n"
                                          "%4  Yuriy Zinchuk (me): first line\n"
                                          "    second line\n"
                                          "    > Sean Daigneault: plain\n")
                                .arg(kSean, at(12), at(13), at(15)));
    }

    void lastSaysWhenEverythingKeptIsShown()
    {
        const ChatReader::Output out = reader->last("DevOPS Round Table", 5, false);
        QVERIFY2(out.text.contains("The 1 newest messages kept, oldest first (all that are kept"), qPrintable(out.text));
    }

    void lastInAChannelMarksPostsAndReplies()
    {
        const ChatReader::Output out = reader->last(kChannel, 2, false);
        QVERIFY2(out.text.endsWith(QStringLiteral("↳ #p3  %1  Yuriy Zinchuk: I do\n↳ #p1  %2  Sean Daigneault: yes, at nine\n").arg(at(45), at(50))), qPrintable(out.text));
    }

    void severalMatchesAreListedWithStatusTwo()
    {
        const ChatReader::Output out = reader->last("devops", 5, false);
        QCOMPARE(out.status, 2);
        QVERIFY(out.text.startsWith("\"devops\" matches 2 conversations"));
        QVERIFY(out.text.contains(kChannel));
        QVERIFY(out.text.contains(kMeeting));
    }

    void threadsAreInTheOrderOfTheirActivity()
    {
        const ChatReader::Output out = reader->threads("devops", 10, false);
        QCOMPARE(out.status, 0);
        const qsizetype p1 = out.text.indexOf("#p1  "), p3 = out.text.indexOf("#p3  "), p2 = out.text.indexOf("#p2  ");
        QVERIFY2(p1 > 0 && p1 < p3 && p3 < p2, qPrintable(out.text));
        QVERIFY(out.text.contains(QStringLiteral("deploy window tonight?\n    1 replies, the newest %1 by Sean Daigneault").arg(at(50))));
        QVERIFY(out.text.contains("certificates renewed\n    no replies"));
    }

    void aThreadIsThePostAndItsReplies()
    {
        // With no post named, the one of the newest activity.
        QCOMPARE(reader->thread("devops", {}, false).text,
                 QStringLiteral("DevOps › DEVOPS (channel, %1)\nThread #p1: the post and its 1 replies, oldest first.\n\n"
                                "%2  Eddie George: deploy window tonight?\n%3  Sean Daigneault: yes, at nine\n")
                     .arg(kChannel, at(10), at(50)));
        QVERIFY(reader->thread("devops", "#p3", false).text.contains("who owns the runner?"));
        QCOMPARE(reader->thread("devops", "#nope", false).status, 1);
        // A chat has no threads.
        QCOMPARE(reader->threads("Sean Daigneault", 5, false).status, 1);
    }

    void searchFindsWordsInOneConversationOrAll()
    {
        const ChatReader::Output all = reader->search("deploy", {}, 20, false);
        QCOMPARE(all.status, 0);
        QVERIFY2(all.text.contains(QStringLiteral("[DevOps › DEVOPS] #p1  %1  Eddie George: deploy window tonight?").arg(at(10))), qPrintable(all.text));
        QVERIFY(all.text.contains("[Nisha, Eddie and Sean]"));
        const ChatReader::Output one = reader->search("deploy", "nisha", 20, false);
        QVERIFY2(one.text.contains("The 1 newest of 1 messages kept that hold \"deploy\""), qPrintable(one.text));
        QVERIFY(!one.text.contains("DEVOPS"));
    }

    void jsonCarriesTheSame()
    {
        const ChatReader::Output out = reader->last("sean", 3, true);
        const QJsonObject o = QJsonDocument::fromJson(out.text.toUtf8()).object();
        QCOMPARE(o.value("conversation").toObject().value("id").toString(), kSean);
        const QJsonArray messages = o.value("messages").toArray();
        QCOMPARE(messages.size(), 3);
        QCOMPARE(messages[0].toObject().value("files").toArray()[0].toObject().value("name").toString(), QStringLiteral("plan.txt"));
        QCOMPARE(messages[2].toObject().value("quote").toObject().value("text").toString(), QStringLiteral("plain"));
        QVERIFY(messages[2].toObject().value("mine").toBool());
        const QJsonObject ambiguous = QJsonDocument::fromJson(reader->last("devops", 1, true).text.toUtf8()).object();
        QCOMPARE(ambiguous.value("candidates").toArray().size(), 2);
    }
};

QTEST_GUILESS_MAIN(ChatReaderTest)
#include "tst_chatreader.moc"
