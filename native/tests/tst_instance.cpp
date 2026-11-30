// One window per user (src/instance.cpp): a second start hands "show" or "open-chat <id>" to the
// window listening, and finds nobody when none is.
#include "instance.h"

#include <QSignalSpy>
#include <QUuid>
#include <QtTest>

class InstanceTest : public QObject
{
    Q_OBJECT
    // A name of its own per test, never the real omateams-<user>.
    static QString uniqueName() { return QStringLiteral("omateams-test-") + QUuid::createUuid().toString(QUuid::Id128); }

private slots:
    void withNoWindowListeningTheStartIsTheWindow()
    {
        QVERIFY(!Instance::handOver(QStringLiteral("show"), uniqueName()));
    }

    void aSecondStartAsksTheWindowToShow()
    {
        const QString name = uniqueName();
        Instance window(name);
        QVERIFY(window.listen());
        QSignalSpy shown(&window, &Instance::showRequested);
        QVERIFY(Instance::handOver(QStringLiteral("show"), name));
        QTRY_COMPARE(shown.count(), 1);
    }

    void aChatIsHandedOverByItsId()
    {
        const QString name = uniqueName();
        Instance window(name);
        QVERIFY(window.listen());
        QSignalSpy chats(&window, &Instance::chatRequested);
        QVERIFY(Instance::handOver(QStringLiteral("open-chat 19:abc@thread.v2"), name));
        QTRY_COMPARE(chats.count(), 1);
        QCOMPARE(chats[0].at(0).toString(), QStringLiteral("19:abc@thread.v2"));
    }

    void anUnknownRequestDoesNothing()
    {
        const QString name = uniqueName();
        Instance window(name);
        QVERIFY(window.listen());
        QSignalSpy shown(&window, &Instance::showRequested);
        QSignalSpy chats(&window, &Instance::chatRequested);
        QVERIFY(Instance::handOver(QStringLiteral("rm -rf /"), name));
        QVERIFY(Instance::handOver(QStringLiteral("open-chat "), name));
        QTest::qWait(200);
        QCOMPARE(shown.count(), 0);
        QCOMPARE(chats.count(), 0);
    }
};

QTEST_GUILESS_MAIN(InstanceTest)
#include "tst_instance.moc"
