// The chats for the atom launcher's `ot` (src/chatrows.cpp): the chat list's order, then the
// channels, one clean line each.
#include "chatrows.h"

#include <QtTest>

namespace {
ConversationItem chat(const QString &id, const QString &title, const QString &preview, bool unread = false)
{
    ConversationItem c;
    c.id = id;
    c.title = title;
    c.preview = preview;
    c.unread = unread;
    return c;
}
ChannelItem channel(const QString &id, const QString &team, const QString &name, qint64 lastActivity, bool unread = false)
{
    ChannelItem ch;
    ch.id = id;
    ch.teamName = team;
    ch.name = name;
    ch.lastActivity = lastActivity;
    ch.unread = unread;
    return ch;
}
}

class ChatRowsTest : public QObject
{
    Q_OBJECT
private slots:
    void chatsInTheListsOrderThenChannelsNewestFirst()
    {
        const QString rows = chatRows({chat("19:a", "Ada Lovelace", "See you", true), chat("19:b", "Project Falcon", "Green again")},
                                      {channel("19:old@thread.tacv2", "Office", "Lunch", 100), channel("19:new@thread.tacv2", "DevOps", "DEVOPS", 200, true)},
                                      {{"19:new@thread.tacv2", "Sean: vet appt at 1"}});
        QCOMPARE(rows, QStringLiteral("Ada Lovelace\tSee you\t●\t19:a\n"
                                      "Project Falcon\tGreen again\t\t19:b\n"
                                      "DevOps › DEVOPS\tSean: vet appt at 1\t●\t19:new@thread.tacv2\n"
                                      "Office › Lunch\t\t\t19:old@thread.tacv2\n"));
    }

    void aChannelAlreadyAmongTheChatsIsListedOnce()
    {
        // Shown in the chat list ("Show in Chat list"): it keeps its place there.
        const QString rows = chatRows({chat("19:dev@thread.tacv2", "DevOps › DEVOPS", "hi")}, {channel("19:dev@thread.tacv2", "DevOps", "DEVOPS", 5)}, {});
        QCOMPARE(rows.count(QLatin1Char('\n')), 1);
    }

    void tabsAndLineBreaksNeverBreakALine()
    {
        const QString rows = chatRows({chat("19:a", "A\ttitle", "first line\nsecond\r\tthird")}, {}, {});
        QCOMPARE(rows, QStringLiteral("A title\tfirst line second third\t\t19:a\n"));
    }

    void chatsWeAreNoLongerInAreLeftOut()
    {
        ConversationItem gone = chat("19:gone", "Old team", "bye");
        gone.notMember = true;
        QVERIFY(chatRows({gone}, {}, {}).isEmpty());
    }
};

QTEST_GUILESS_MAIN(ChatRowsTest)
#include "tst_chatrows.moc"
