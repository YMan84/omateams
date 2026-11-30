// What the window shows while the app connects (src/connection.cpp): the cached list unless there
// is no session at all, the status line, and how often a failed connection is tried again.
#include "connection.h"

#include <QtTest>

class ConnectionTest : public QObject
{
    Q_OBJECT
private slots:
    void theCachedListShowsWhileConnecting()
    {
        // Starting, connecting, connected: never the login page.
        QVERIFY(!Connection::showLoginPage(false, false, false));
    }
    void withoutASessionTheLoginPageShows()
    {
        QVERIFY(Connection::showLoginPage(true, false, false));
    }
    void aSessionThatEndedKeepsTheListForTheBanner()
    {
        QVERIFY(!Connection::showLoginPage(true, true, false));
    }
    void aDeviceCodeAlwaysNeedsTheLoginPage()
    {
        QVERIFY(Connection::showLoginPage(true, true, true));
        QVERIFY(Connection::showLoginPage(true, false, true));
    }

    void retriesAreQuickFirstThenEveryThirtySeconds()
    {
        QCOMPARE(Connection::retryDelaySecs(1), 3);
        QCOMPARE(Connection::retryDelaySecs(2), 5);
        QCOMPARE(Connection::retryDelaySecs(4), 20);
        QCOMPARE(Connection::retryDelaySecs(5), 30);
        QCOMPARE(Connection::retryDelaySecs(100), 30);
        QCOMPARE(Connection::retryDelaySecs(0), 3);
    }

    void aRequestBeforeTheTokenIsNotAFailedConnection()
    {
        QVERIFY(Connection::isNotConnectedYet(QStringLiteral("missing chat token")));
        QVERIFY(Connection::isNotConnectedYet(QStringLiteral("missing skypetoken")));
        QVERIFY(!Connection::isNotConnectedYet(QStringLiteral("Host amer.ng.msg.teams.microsoft.com not found")));
    }

    void theStatusLineSaysWhatHappensUntilTheListIsFetched()
    {
        QCOMPARE(Connection::statusLine(true, false, false, false, QStringLiteral("Loading profile...")), QStringLiteral("Loading profile..."));
        QCOMPARE(Connection::statusLine(true, false, false, false, QString()), QStringLiteral("Connecting..."));
        // Connected and the list fetched: the line goes away, whatever the backend says later.
        QCOMPARE(Connection::statusLine(true, true, false, false, QStringLiteral("Refreshing...")), QString());
        QCOMPARE(Connection::statusLine(false, false, false, false, QStringLiteral("x")), QString());
    }
    void offlineIsSaidUntilTheConnectionIsUp()
    {
        QVERIFY(Connection::statusLine(true, false, true, false, QStringLiteral("Connecting...")).startsWith(QStringLiteral("Offline")));
        QVERIFY(Connection::statusLine(true, true, true, false, QString()).startsWith(QStringLiteral("Offline")));
    }
    void anEndedSessionHasTheBannerNotTheLine()
    {
        QCOMPARE(Connection::statusLine(true, false, true, true, QStringLiteral("Connecting...")), QString());
    }
};

QTEST_GUILESS_MAIN(ConnectionTest)
#include "tst_connection.moc"
