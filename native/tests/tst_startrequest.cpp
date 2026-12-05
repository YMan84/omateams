// What a start of omateams asks the open window, and what that window does with a request
// (src/startrequest.*). omawarp's Instance carries the request (its own tests cover the socket); these
// cover OmaTeams' requests going through it: a plain start shows, --open-chat opens a chat by its id,
// and the receiving side ignores anything else.
#include "instance.h"
#include "startrequest.h"

#include <QSignalSpy>
#include <QUuid>
#include <QtTest>

class StartRequestTest : public QObject
{
    Q_OBJECT

    static QString uniqueName() { return QStringLiteral("omateams-test-") + QUuid::createUuid().toString(QUuid::Id128); }

private slots:
    void aPlainStartAsksToShowAndOpenChatNamesTheChat()
    {
        QCOMPARE(StartRequest::fromArguments({"omateams"}), QStringList());
        QCOMPARE(StartRequest::fromArguments({"omateams", "--open-chat", "19:abc@thread.v2"}), QStringList({"open-chat", "19:abc@thread.v2"}));
        QCOMPARE(StartRequest::fromArguments({"omateams", "--open-chat"}), QStringList()); // no id: just show
        QCOMPARE(StartRequest::fromArguments({"omateams", "--open-chat", "  "}), QStringList());
    }

    void onlyAConversationIdOpensAChat()
    {
        QVERIFY(StartRequest::isConversationId("19:abc@thread.v2"));
        QVERIFY(StartRequest::isConversationId("19:0175622f-ba4b_9d5e5c90-d849@unq.gbl.spaces"));
        QVERIFY(StartRequest::isConversationId("48:notes"));
        QVERIFY(!StartRequest::isConversationId(""));
        QVERIFY(!StartRequest::isConversationId("rm -rf /"));
        QVERIFY(!StartRequest::isConversationId("19:abc def"));
        QVERIFY(!StartRequest::isConversationId("abc@thread.v2"));
        QVERIFY(!StartRequest::isConversationId("19:" + QString(600, 'a')));

        QCOMPARE(StartRequest::chatToOpen({"open-chat", "19:abc@thread.v2"}), QStringLiteral("19:abc@thread.v2"));
        QCOMPARE(StartRequest::chatToOpen({}), QString());
        QCOMPARE(StartRequest::chatToOpen({"open-chat", "not an id"}), QString());
        QCOMPARE(StartRequest::chatToOpen({"open-chat", "19:abc@thread.v2", "more"}), QString());
        QVERIFY(StartRequest::isUnderstood({}));
        QVERIFY(StartRequest::isUnderstood({"open-chat", "19:abc@thread.v2"}));
        QVERIFY(!StartRequest::isUnderstood({"open-chat"}));
        QVERIFY(!StartRequest::isUnderstood({"rm -rf /"}));
    }

    void aSecondStartsRequestReachesTheWindowAsItWasMade()
    {
        // Through omawarp's Instance, as two starts of omateams would: the window gets the list the
        // second start made from its arguments, and makes the chat of it.
        const QString name = uniqueName();
        Instance window(name);
        QVERIFY(window.listen());
        QSignalSpy requests(&window, &Instance::requested);
        QVERIFY(Instance::handOver(StartRequest::fromArguments({"omateams", "--open-chat", "19:abc@thread.v2"}), name));
        QTRY_COMPARE(requests.count(), 1);
        const QStringList request = requests.first().first().toStringList();
        QCOMPARE(StartRequest::chatToOpen(request), QStringLiteral("19:abc@thread.v2"));
        // A plain start: an empty request, which shows the window.
        QVERIFY(Instance::handOver(StartRequest::fromArguments({"omateams"}), name));
        QTRY_COMPARE(requests.count(), 2);
        QVERIFY(requests.last().first().toStringList().isEmpty());
        QVERIFY(StartRequest::isUnderstood(requests.last().first().toStringList()));
        // Something else on the socket arrives, and the window ignores it.
        QVERIFY(Instance::handOver({"open-chat", "$(rm -rf /)"}, name));
        QTRY_COMPARE(requests.count(), 3);
        QVERIFY(!StartRequest::isUnderstood(requests.last().first().toStringList()));
    }
};

QTEST_GUILESS_MAIN(StartRequestTest)
#include "tst_startrequest.moc"
