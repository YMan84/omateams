// Microsoft sign-in (src/oauth.cpp): device code flow, browser sign-in (Teams on the web's), token refresh
// and caching, session loss.
// A fake login server on loopback and a token store in memory; the system keychain is never used.
#include "fakeserver.h"
#include "oauth.h"
#include "websignin.h"

#include <QSignalSpy>
#include <QtTest>

namespace {
const QString kSpaces = QStringLiteral("https://api.spaces.skype.com");

class MemoryStore : public TokenStore
{
public:
    QString stored;
    QStringList writes;
    int removed = 0;
    QString writeError;
    void read(std::function<void(const QString &)> done) override { done(stored); }
    void write(const QString &token, std::function<void(const QString &)> done) override
    {
        writes << token;
        stored = token;
        done(writeError);
    }
    void remove() override { ++removed; stored.clear(); }
};

// A MigratingTokenStore over three stores kept in memory: the current one, then two legacy
// ones, newer first.
struct Migrating
{
    MemoryStore *current, *newer, *older;
    std::unique_ptr<MigratingTokenStore> store;
};
Migrating migrating()
{
    auto current = std::make_unique<MemoryStore>();
    auto newer = std::make_unique<MemoryStore>();
    auto older = std::make_unique<MemoryStore>();
    Migrating m{current.get(), newer.get(), older.get(), nullptr};
    std::vector<std::unique_ptr<TokenStore>> legacy;
    legacy.push_back(std::move(newer));
    legacy.push_back(std::move(older));
    m.store = std::make_unique<MigratingTokenStore>(std::move(current), std::move(legacy));
    return m;
}
QString readFrom(TokenStore &store)
{
    QString got = QStringLiteral("<not called>");
    store.read([&got](const QString &token) { got = token; });
    return got;
}
}

class OAuthTest : public QObject
{
    Q_OBJECT
    FakeServer server;
    MemoryStore *store = nullptr; // owned by oauth
    std::unique_ptr<OAuth> oauth;

    void signedInWith(const QString &refreshToken)
    {
        store->stored = refreshToken;
        QSignalSpy ready(oauth.get(), &OAuth::ready);
        oauth->loadStoredSession();
        QCOMPARE(ready.count(), 1);
        QVERIFY(ready[0].at(0).toBool());
    }

private slots:
    void initTestCase() { QVERIFY(server.start()); }

    void init()
    {
        server.reset();
        oauth = std::make_unique<OAuth>();
        auto memory = std::make_unique<MemoryStore>();
        store = memory.get();
        oauth->setTokenStore(std::move(memory));
        oauth->setAuthority(server.base());
    }

    // --- stored session -------------------------------------------------------------------

    void storedSessionIsReported()
    {
        QSignalSpy ready(oauth.get(), &OAuth::ready);
        oauth->loadStoredSession();
        QCOMPARE(ready.count(), 1);
        QVERIFY(!ready[0].at(0).toBool()); // nothing stored yet
        signedInWith("refresh-1");
    }

    // --- device code ----------------------------------------------------------------------

    void deviceCodeIsRequestedAndShown()
    {
        server.answer = R"({"device_code":"dc","user_code":"ABCD-1234","verification_url":"https://microsoft.com/devicelogin","message":"Go there","interval":"5","expires_in":"900"})";
        QSignalSpy shown(oauth.get(), &OAuth::deviceCodeReceived);
        oauth->startDeviceLogin();
        QVERIFY(shown.wait(5000));
        const Request &r = server.requests.first();
        QCOMPARE(r.method, QByteArray("POST"));
        QCOMPARE(r.path(), QStringLiteral("/oauth2/devicecode"));
        QCOMPARE(r.headers.value("content-type"), QByteArray("application/x-www-form-urlencoded"));
        QCOMPARE(r.form("client_id"), QStringLiteral("1fec8e78-bce4-4aaf-ab1b-5451cc387264"));
        QCOMPARE(r.form("resource"), kSpaces);
        QCOMPARE(shown[0].at(0).toString(), QStringLiteral("ABCD-1234"));
        QCOMPARE(shown[0].at(1).toString(), QStringLiteral("https://microsoft.com/devicelogin"));
        QCOMPARE(shown[0].at(2).toString(), QStringLiteral("Go there"));
        oauth->cancelDeviceLogin();
    }

    void verificationUriIsAcceptedToo()
    {
        server.answer = R"({"device_code":"dc","user_code":"X","verification_uri":"https://microsoft.com/other","interval":5,"expires_in":900})";
        QSignalSpy shown(oauth.get(), &OAuth::deviceCodeReceived);
        oauth->startDeviceLogin();
        QVERIFY(shown.wait(5000));
        QCOMPARE(shown[0].at(1).toString(), QStringLiteral("https://microsoft.com/other"));
        oauth->cancelDeviceLogin();
    }

    void aRefusedDeviceCodeIsAFailure()
    {
        server.status = 400;
        server.answer = R"({"error":"invalid_client","error_description":"unknown client"})";
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        oauth->startDeviceLogin();
        QVERIFY(failed.wait(5000));
        QCOMPARE(failed[0].at(0).toString(), QStringLiteral("Sign-in not started: unknown client"));
        QCOMPARE(failed[0].at(1).toBool(), false);
    }

    void signInCompletesAfterThePendingAnswers()
    {
        int polls = 0;
        server.respond = [&](const Request &r) -> QByteArray {
            if (r.path() == QStringLiteral("/oauth2/devicecode"))
                return R"({"device_code":"dc","user_code":"X","verification_url":"https://microsoft.com/devicelogin","interval":1,"expires_in":900})";
            return ++polls < 2 ? QByteArray(R"({"error":"authorization_pending"})")
                               : QByteArray(R"({"access_token":"at-1","refresh_token":"rt-1","expires_in":"3600"})");
        };
        QSignalSpy signedIn(oauth.get(), &OAuth::signedIn);
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        oauth->startDeviceLogin();
        QVERIFY(signedIn.wait(8000));
        QCOMPARE(failed.count(), 0);
        QCOMPARE(polls, 2);
        const Request &poll = server.requests.last();
        QCOMPARE(poll.path(), QStringLiteral("/oauth2/token"));
        QCOMPARE(poll.form("grant_type"), QStringLiteral("urn:ietf:params:oauth:grant-type:device_code"));
        QCOMPARE(poll.form("code"), QStringLiteral("dc"));
        QCOMPARE(store->writes, QStringList{QStringLiteral("rt-1")});

        // The first token is for the login resource: kept, so no new request is needed.
        const qsizetype before = server.requests.size();
        QString got;
        oauth->accessToken(kSpaces, [&](const QString &t) { got = t; });
        QCOMPARE(got, QStringLiteral("at-1"));
        QCOMPARE(server.requests.size(), before);
    }

    void aFinalErrorEndsTheSignIn()
    {
        server.respond = [](const Request &r) -> QByteArray {
            if (r.path() == QStringLiteral("/oauth2/devicecode"))
                return R"({"device_code":"dc","user_code":"X","verification_url":"u","interval":1,"expires_in":900})";
            return R"({"error":"authorization_declined","error_description":"user said no"})";
        };
        QSignalSpy signedIn(oauth.get(), &OAuth::signedIn);
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        oauth->startDeviceLogin();
        QVERIFY(failed.wait(8000));
        QCOMPARE(failed[0].at(0).toString(), QStringLiteral("Sign-in failed: user said no"));
        QCOMPARE(signedIn.count(), 0);
        QVERIFY(store->writes.isEmpty());
    }

    void anExpiredCodeStopsThePolling()
    {
        server.answer = R"({"device_code":"dc","user_code":"X","verification_url":"u","interval":1,"expires_in":0})";
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        oauth->startDeviceLogin();
        QVERIFY(failed.wait(8000));
        QCOMPARE(failed[0].at(0).toString(), QStringLiteral("The code has expired: try again."));
        QCOMPARE(server.requests.size(), 1); // no token request was made
    }

    void cancellingStopsThePolling()
    {
        server.answer = R"({"device_code":"dc","user_code":"X","verification_url":"u","interval":1,"expires_in":900})";
        QSignalSpy shown(oauth.get(), &OAuth::deviceCodeReceived);
        oauth->startDeviceLogin();
        QVERIFY(shown.wait(5000));
        oauth->cancelDeviceLogin();
        QTest::qWait(1500);
        QCOMPARE(server.requests.size(), 1);
    }

    // --- access tokens --------------------------------------------------------------------

    void accessTokenIsRefreshedAndCached()
    {
        signedInWith("rt-old");
        server.answer = R"({"access_token":"at-2","refresh_token":"rt-new","expires_in":"3600"})";
        QString got;
        oauth->accessToken("https://presence.teams.microsoft.com", [&](const QString &t) { got = t; });
        QVERIFY(server.waitForRequests(1));
        QTRY_COMPARE(got, QStringLiteral("at-2"));
        const Request &r = server.requests.first();
        QCOMPARE(r.path(), QStringLiteral("/oauth2/v2.0/token"));
        QCOMPARE(r.form("grant_type"), QStringLiteral("refresh_token"));
        QCOMPARE(r.form("refresh_token"), QStringLiteral("rt-old"));
        QCOMPARE(r.form("scope"), QStringLiteral("https://presence.teams.microsoft.com/.default openid profile offline_access"));
        QCOMPARE(r.form("client_id"), QStringLiteral("1fec8e78-bce4-4aaf-ab1b-5451cc387264"));
        QCOMPARE(store->writes, QStringList{QStringLiteral("rt-new")}); // the rotated refresh token is kept

        got.clear();
        oauth->accessToken("https://presence.teams.microsoft.com", [&](const QString &t) { got = t; });
        QCOMPARE(got, QStringLiteral("at-2")); // from the cache
        QCOMPARE(server.requests.size(), 1);
    }

    void callersAskingTogetherShareOneRequest()
    {
        signedInWith("rt");
        server.answer = R"({"access_token":"shared","expires_in":3600})";
        QStringList got;
        for (int i = 0; i < 3; ++i) oauth->accessToken(kSpaces, [&](const QString &t) { got << t; });
        QTRY_COMPARE(got.size(), 3);
        QCOMPARE(got, (QStringList{"shared", "shared", "shared"}));
        QCOMPARE(server.requests.size(), 1);
        QVERIFY(store->writes.isEmpty()); // no refresh token in the answer: nothing to store
    }

    void aTokenAboutToExpireIsNotReused()
    {
        signedInWith("rt");
        server.answer = R"({"access_token":"short","expires_in":100})"; // inside the renewal margin
        QString got;
        oauth->accessToken(kSpaces, [&](const QString &t) { got = t; });
        QTRY_COMPARE(got, QStringLiteral("short"));
        oauth->accessToken(kSpaces, [&](const QString &t) { got = t; });
        QTRY_COMPARE(server.requests.size(), 2);
    }

    void aSameRefreshTokenIsNotWrittenAgain()
    {
        signedInWith("rt");
        server.answer = R"({"access_token":"a","refresh_token":"rt","expires_in":3600})";
        QString got;
        oauth->accessToken(kSpaces, [&](const QString &t) { got = t; });
        QTRY_VERIFY(!got.isEmpty());
        QVERIFY(store->writes.isEmpty());
    }

    // --- losing the session ---------------------------------------------------------------

    void withoutASessionThereIsNothingToRefresh()
    {
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        bool called = false;
        oauth->accessToken(kSpaces, [&](const QString &) { called = true; });
        QCOMPARE(failed.count(), 1);
        QCOMPARE(failed[0].at(0).toString(), QStringLiteral("No session: sign in again."));
        QCOMPARE(failed[0].at(1).toBool(), true);
        QVERIFY(!called);
        QVERIFY(server.requests.isEmpty());
    }

    void aRevokedSessionSignsOut()
    {
        signedInWith("rt");
        server.status = 400;
        server.answer = R"({"error":"invalid_grant","error_description":"AADSTS700082: expired\nTrace ID: 1"})";
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        bool called = false;
        oauth->accessToken("https://presence.teams.microsoft.com", [&](const QString &) { called = true; });
        QVERIFY(failed.wait(5000));
        QCOMPARE(failed[0].at(0).toString(), QStringLiteral("Token for https://presence.teams.microsoft.com not obtained: AADSTS700082: expired"));
        QCOMPARE(failed[0].at(1).toBool(), true); // session lost
        QVERIFY(!called);
        QCOMPARE(store->removed, 1);
        // And the next call does not even try.
        const qsizetype before = server.requests.size();
        oauth->accessToken(kSpaces, [](const QString &) {});
        QCOMPARE(server.requests.size(), before);
    }

    void otherErrorsKeepTheSession()
    {
        signedInWith("rt");
        server.status = 500;
        server.answer = R"({"error":"temporarily_unavailable","error_description":"try later"})";
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        oauth->accessToken(kSpaces, [](const QString &) {});
        QVERIFY(failed.wait(5000));
        QCOMPARE(failed[0].at(1).toBool(), false);
        QCOMPARE(store->removed, 0);
        QCOMPARE(store->stored, QStringLiteral("rt"));
    }

    void signOutForgetsEverything()
    {
        signedInWith("rt");
        server.answer = R"({"access_token":"a","expires_in":3600})";
        QString got;
        oauth->accessToken(kSpaces, [&](const QString &t) { got = t; });
        QTRY_VERIFY(!got.isEmpty());
        oauth->signOut();
        QCOMPARE(store->removed, 1);
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        oauth->accessToken(kSpaces, [](const QString &) {}); // the cached token is gone too
        QCOMPARE(failed.count(), 1);
        QCOMPARE(failed[0].at(1).toBool(), true);
    }

    void aStoreThatCannotWriteIsReported()
    {
        signedInWith("rt");
        store->writeError = "locked wallet";
        server.answer = R"({"access_token":"a","refresh_token":"rt-2","expires_in":3600})";
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        oauth->accessToken(kSpaces, [](const QString &) {});
        QVERIFY(failed.wait(5000));
        QCOMPARE(failed[0].at(0).toString(), QStringLiteral("Cannot save the session in the keychain: locked wallet"));
        QCOMPARE(failed[0].at(1).toBool(), false);
    }
    // --- session kept under an earlier app name -----------------------------------------

    void keychainServiceNamesFollowTheRename()
    {
        // Written by hand: dropping an earlier name would sign the user out after an update.
        QCOMPARE(OAuth::keychainService(), QStringLiteral("omateams"));
        QCOMPARE(OAuth::legacyKeychainServices(), (QStringList{QStringLiteral("kollega"), QStringLiteral("ac-teams-native")}));
    }

    void currentTokenIsReadWithoutTouchingTheLegacyOnes()
    {
        Migrating m = migrating();
        m.current->stored = "new";
        m.newer->stored = "old";

        QCOMPARE(readFrom(*m.store), QString("new"));
        QCOMPARE(m.newer->stored, QString("old"));
        QCOMPARE(m.newer->removed, 0);
    }

    void legacyTokenIsMovedToTheCurrentStore()
    {
        Migrating m = migrating();
        m.newer->stored = "from-newer";

        QCOMPARE(readFrom(*m.store), QString("from-newer"));
        QCOMPARE(m.current->stored, QString("from-newer"));
        QCOMPARE(m.newer->removed, 1);
    }

    void olderLegacyStoreIsTriedWhenTheNewerIsEmpty()
    {
        Migrating m = migrating();
        m.older->stored = "from-older";

        QCOMPARE(readFrom(*m.store), QString("from-older"));
        QCOMPARE(m.current->stored, QString("from-older"));
        QCOMPARE(m.older->removed, 1);
        QCOMPARE(m.newer->removed, 0);
    }

    void legacyTokenIsKeptWhenTheCopyFails()
    {
        Migrating m = migrating();
        m.newer->stored = "from-newer";
        m.current->writeError = "keychain locked";

        QCOMPARE(readFrom(*m.store), QString("from-newer")); // this run still signs in
        QCOMPARE(m.newer->removed, 0);
        QCOMPARE(m.newer->stored, QString("from-newer"));
    }

    void nothingStoredAnywhereReadsEmpty()
    {
        Migrating m = migrating();

        QCOMPARE(readFrom(*m.store), QString());
        QVERIFY(m.current->writes.isEmpty());
    }

    void writesAndRemovalsGoToTheCurrentStore()
    {
        Migrating m = migrating();
        m.newer->stored = "old";
        QString error = "<not called>";

        m.store->write("fresh", [&error](const QString &e) { error = e; });
        m.store->remove();

        QCOMPARE(error, QString());
        QCOMPARE(m.current->writes, QStringList{"fresh"});
        QCOMPARE(m.current->removed, 1);
        QCOMPARE(m.newer->stored, QString("old"));
    }

    // --- browser sign-in (Teams on the web's identity) --------------------------------------

private:
    static QString webToken(qint64 secondsAgo, const QString &refresh)
    {
        return QStringLiteral("web1|%1|%2").arg(QDateTime::currentSecsSinceEpoch() - secondsAgo).arg(refresh);
    }
    // A sign-in helper that answers like Microsoft: the return address with a code and the state it was given.
    // `opened` and `silent` record what the helper was asked; `answer` replaces the address when set.
    struct Helper
    {
        QUrl opened;
        bool silent = false;
        int runs = 0;
        QString answer;
        QString error;
        bool cancelled = false;
    };
    void useHelper(Helper &h)
    {
        oauth->setHelperRunner([&h](const QUrl &url, bool silent, SignInHelper::Done done) {
            ++h.runs;
            h.opened = url;
            h.silent = silent;
            if (h.cancelled) { done(QString(), QStringLiteral("cancelled"), true); return; }
            if (!h.error.isEmpty()) { done(QString(), h.error, false); return; }
            const QString state = QUrlQuery(url).queryItemValue(QStringLiteral("state"), QUrl::FullyDecoded);
            done(h.answer.isEmpty() ? QString::fromLatin1(websignin::kRedirectUri) + QStringLiteral("#code=the-code&state=") + state : h.answer, QString(), false);
        });
    }

private slots:
    void webLoginRedeemsTheCodeLikeTeamsOnTheWeb()
    {
        Helper h;
        useHelper(h);
        server.answer = R"({"access_token":"at-spaces","refresh_token":"rt-web","expires_in":3600})";
        QSignalSpy started(oauth.get(), &OAuth::webLoginStarted);
        QSignalSpy signedIn(oauth.get(), &OAuth::signedIn);

        oauth->startWebLogin();

        QTRY_COMPARE(signedIn.count(), 1);
        QCOMPARE(started.count(), 1);
        QVERIFY(!h.silent);
        // The page opened is the login server's authorize page, with this sign-in's challenge.
        QVERIFY(h.opened.toString().startsWith(server.base() + "/oauth2/v2.0/authorize"));
        QCOMPARE(QUrlQuery(h.opened).queryItemValue("client_id"), QString(websignin::kClientId));
        // The code is redeemed from the Teams origin, with the verifier of that challenge.
        QCOMPARE(server.requests.size(), 1);
        const Request &r = server.requests.last();
        QCOMPARE(r.path(), QString("/oauth2/v2.0/token"));
        QCOMPARE(r.headers.value("origin"), QByteArray(websignin::kOrigin));
        QCOMPARE(r.form("grant_type"), QString("authorization_code"));
        QCOMPARE(r.form("client_id"), QString(websignin::kClientId));
        QCOMPARE(r.form("code"), QString("the-code"));
        QCOMPARE(r.form("redirect_uri"), QString(websignin::kRedirectUri));
        QVERIFY(r.form("scope").contains("https://api.spaces.skype.com/.default"));
        QCOMPARE(WebSignIn::challengeFor(r.form("code_verifier")), QUrlQuery(h.opened).queryItemValue("code_challenge"));
        // Kept as a browser session, with the sign-in time.
        QVERIFY(oauth->isWebSession());
        QVERIFY(store->stored.startsWith("web1|"));
        QVERIFY(store->stored.endsWith("|rt-web"));
        QVERIFY(oauth->webSignedInAt().secsTo(QDateTime::currentDateTimeUtc()) < 5);
        // The first access token is kept: no second request for the Teams middle tier.
        QString got;
        oauth->accessToken(kSpaces, [&got](const QString &token) { got = token; });
        QCOMPARE(got, QString("at-spaces"));
        QCOMPARE(server.requests.size(), 1);
    }

    void webSessionRefreshesAsTheWebClientFromTheTeamsOrigin()
    {
        signedInWith(webToken(3600, "rt-web"));
        QVERIFY(oauth->isWebSession());
        server.answer = R"({"access_token":"at-presence","refresh_token":"rt-web-2","expires_in":3600})";
        QString got;

        oauth->accessToken("https://presence.teams.microsoft.com", [&got](const QString &token) { got = token; });

        QTRY_COMPARE(got, QString("at-presence"));
        const Request &r = server.requests.last();
        QCOMPARE(r.form("client_id"), QString(websignin::kClientId));
        QCOMPARE(r.headers.value("origin"), QByteArray(websignin::kOrigin));
        QCOMPARE(r.form("refresh_token"), QString("rt-web")); // without the storage prefix
        QCOMPARE(r.form("grant_type"), QString("refresh_token"));
        // The rotated token is kept, still as a browser session, with the original sign-in time.
        QVERIFY(store->stored.startsWith("web1|"));
        QVERIFY(store->stored.endsWith("|rt-web-2"));
        QVERIFY(oauth->webSignedInAt().secsTo(QDateTime::currentDateTimeUtc()) >= 3600);
    }

    void deviceSessionRefreshesAsBefore()
    {
        signedInWith("rt-device");
        QVERIFY(!oauth->isWebSession());
        server.answer = R"({"access_token":"at","refresh_token":"rt-device","expires_in":3600})";
        QString got;

        oauth->accessToken(kSpaces, [&got](const QString &token) { got = token; });

        QTRY_COMPARE(got, QString("at"));
        const Request &r = server.requests.last();
        QCOMPARE(r.form("client_id"), QString("1fec8e78-bce4-4aaf-ab1b-5451cc387264"));
        QVERIFY(!r.headers.contains("origin"));
    }

    void malformedWebTokensAreNotASession()
    {
        // A prefix without a time or a token: not a usable session.
        store->stored = "web1|nonsense";
        QSignalSpy ready(oauth.get(), &OAuth::ready);
        oauth->loadStoredSession();
        QCOMPARE(ready.count(), 1);
        QVERIFY(!ready[0].at(0).toBool());
        QVERIFY(!oauth->isWebSession());
    }

    void webLoginReportsAWindowThatFailed()
    {
        Helper h;
        h.error = "The sign-in window ended without an answer (exit 1).";
        useHelper(h);
        QSignalSpy failed(oauth.get(), &OAuth::failed);

        oauth->startWebLogin();

        QCOMPARE(failed.count(), 1);
        QVERIFY(failed[0].at(0).toString().contains("exit 1"));
        QVERIFY(!failed[0].at(1).toBool());
        QVERIFY(server.requests.isEmpty());
        QVERIFY(!oauth->isWebSession());
    }

    void webLoginReportsMicrosoftsError()
    {
        Helper h;
        h.answer = QString(websignin::kRedirectUri) + "#error=access_denied&error_description=AADSTS65004%3A+The+user+declined.&state=whatever";
        useHelper(h);
        QSignalSpy failed(oauth.get(), &OAuth::failed);

        oauth->startWebLogin();

        QCOMPARE(failed.count(), 1);
        QVERIFY(failed[0].at(0).toString().contains("access_denied"));
        QVERIFY(server.requests.isEmpty());
    }

    void webLoginRefusesAnAnswerForAnotherSignIn()
    {
        Helper h;
        h.answer = QString(websignin::kRedirectUri) + "#code=stolen&state=not-this-one";
        useHelper(h);
        QSignalSpy failed(oauth.get(), &OAuth::failed);

        oauth->startWebLogin();

        QCOMPARE(failed.count(), 1);
        QVERIFY(server.requests.isEmpty()); // the code is never redeemed
    }

    void webLoginReportsACodeMicrosoftRefuses()
    {
        Helper h;
        useHelper(h);
        server.status = 400;
        server.answer = R"({"error":"invalid_grant","error_description":"AADSTS54005: The code was already redeemed.\r\nTrace ID: x"})";
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        QSignalSpy signedIn(oauth.get(), &OAuth::signedIn);

        oauth->startWebLogin();

        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(failed[0].at(0).toString().contains("AADSTS54005"));
        QVERIFY(!failed[0].at(0).toString().contains("Trace ID")); // only the first line
        QCOMPARE(signedIn.count(), 0);
        QVERIFY(store->writes.isEmpty());
    }

    void closingTheWebLoginWindowIsNotAnError()
    {
        Helper h;
        h.cancelled = true;
        useHelper(h);
        QSignalSpy cancelled(oauth.get(), &OAuth::webLoginCancelled);
        QSignalSpy failed(oauth.get(), &OAuth::failed);

        oauth->startWebLogin();

        QCOMPARE(cancelled.count(), 1);
        QCOMPARE(failed.count(), 0);
    }

    void aSecondWebLoginWaitsForTheFirst()
    {
        // The helper never answers: the sign-in stays open and a second start does nothing.
        int runs = 0;
        oauth->setHelperRunner([&runs](const QUrl &, bool, SignInHelper::Done) { ++runs; });
        QSignalSpy started(oauth.get(), &OAuth::webLoginStarted);

        oauth->startWebLogin();
        oauth->startWebLogin();

        QCOMPARE(runs, 1);
        QCOMPARE(started.count(), 1);
    }

    void cancellingAWebLoginStopsTheHelper()
    {
        int cancels = 0;
        oauth->setHelperRunner([](const QUrl &, bool, SignInHelper::Done) {}, [&cancels] { ++cancels; });

        oauth->cancelWebLogin(); // nothing open: nothing to stop
        QCOMPARE(cancels, 0);
        oauth->startWebLogin();
        oauth->cancelWebLogin();

        QCOMPARE(cancels, 1);
    }

    void aBrowserSessionOlderThanTwelveHoursIsRenewedSilently()
    {
        Helper h;
        useHelper(h);
        server.answer = R"({"access_token":"at-new","refresh_token":"rt-new","expires_in":3600})";
        signedInWith(webToken(13 * 3600, "rt-old"));
        QSignalSpy signedIn(oauth.get(), &OAuth::signedIn);
        QSignalSpy failed(oauth.get(), &OAuth::failed);

        oauth->renewWebSessionIfDue();

        QTRY_COMPARE(store->writes.size(), 1);
        QVERIFY(h.silent);
        QVERIFY(QUrlQuery(h.opened).queryItemValue("prompt") == "none");
        QCOMPARE(server.requests.last().form("grant_type"), QString("authorization_code"));
        QCOMPARE(server.requests.last().headers.value("origin"), QByteArray(websignin::kOrigin));
        // Renewed: a new token and a new sign-in time; the app is not told to reconnect.
        QVERIFY(store->stored.endsWith("|rt-new"));
        QVERIFY(oauth->webSignedInAt().secsTo(QDateTime::currentDateTimeUtc()) < 5);
        QCOMPARE(signedIn.count(), 0);
        QCOMPARE(failed.count(), 0);
    }

    void aRecentBrowserSessionIsLeftAlone()
    {
        Helper h;
        useHelper(h);
        signedInWith(webToken(3600, "rt-web"));

        oauth->renewWebSessionIfDue();

        QCOMPARE(h.runs, 0);
    }

    void aDeviceCodeSessionIsNeverRenewedThroughTheBrowser()
    {
        Helper h;
        useHelper(h);
        signedInWith("rt-device");

        oauth->renewWebSessionIfDue();

        QCOMPARE(h.runs, 0);
    }

    void aFailedSilentRenewalKeepsTheSession()
    {
        Helper h;
        h.answer = QString(websignin::kRedirectUri) + "#error=login_required&error_description=AADSTS50058%3A+A+silent+sign-in+request+was+sent&state=x";
        useHelper(h);
        const QString old = webToken(13 * 3600, "rt-old");
        signedInWith(old);
        QSignalSpy failed(oauth.get(), &OAuth::failed);

        oauth->renewWebSessionIfDue();

        QCOMPARE(h.runs, 1);
        QCOMPARE(failed.count(), 0); // the old token still works until it dies
        QVERIFY(store->writes.isEmpty());
        QCOMPARE(store->stored, old);
        QVERIFY(oauth->isWebSession());
    }

    // --- a browser session whose 24-hour token died (the laptop slept over a weekend) ----------

private:
    // A login server for such a session: the old refresh token is refused as at 24 hours, a code is redeemed for
    // "rt-new", and "rt-new" refreshes into "at-refreshed".
    void serveAnExpiredSession()
    {
        server.statusOf = [](const Request &r) { return r.form("refresh_token") == "rt-old" ? 400 : 200; };
        server.respond = [](const Request &r) -> QByteArray {
            if (r.form("grant_type") == "authorization_code")
                return R"({"access_token":"at-spaces-new","refresh_token":"rt-new","expires_in":3600})";
            if (r.form("refresh_token") == "rt-old")
                return R"({"error":"invalid_grant","error_description":"AADSTS700084: The refresh token was issued to a single page application (SPA), and therefore has a fixed, limited lifetime of 1.00:00:00."})";
            return R"({"access_token":"at-refreshed","refresh_token":"rt-new","expires_in":3600})";
        };
    }
    static QString loginRequiredAnswer()
    {
        return QString(websignin::kRedirectUri) + "#error=login_required&error_description=AADSTS50058%3A+A+silent+sign-in+request+was+sent&state=x";
    }

private slots:
    void anExpiredBrowserSessionIsRenewedSilentlyBeforeGivingUp()
    {
        serveAnExpiredSession();
        Helper h;
        useHelper(h);
        signedInWith(webToken(25 * 3600, "rt-old"));
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        QString got;

        oauth->accessToken("https://presence.teams.microsoft.com", [&got](const QString &token) { got = token; });

        QTRY_COMPARE(got, QString("at-refreshed")); // the request that failed went through, no sign-in screen
        QCOMPARE(h.runs, 1);
        QVERIFY(h.silent);
        QCOMPARE(failed.count(), 0);
        QVERIFY(oauth->isWebSession());
        QVERIFY(store->stored.endsWith("|rt-new"));
        QVERIFY(oauth->webSignedInAt().secsTo(QDateTime::currentDateTimeUtc()) < 5);
    }

    void anExpiredBrowserSessionEndsWhenMicrosoftsSessionIsGoneToo()
    {
        serveAnExpiredSession();
        Helper h;
        h.answer = loginRequiredAnswer();
        useHelper(h);
        signedInWith(webToken(25 * 3600, "rt-old"));
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        bool called = false;

        oauth->accessToken(kSpaces, [&called](const QString &) { called = true; });

        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(failed[0].at(1).toBool()); // the session is lost: the login page
        QVERIFY(failed[0].at(0).toString().contains("AADSTS700084")); // the reason of the original failure
        QVERIFY(!called);
        QVERIFY(!oauth->isWebSession());
        QCOMPARE(store->removed, 1);
        QCOMPARE(h.runs, 1);
    }

    void anExpiredBrowserSessionEndsWhenTheHelperCannotRun()
    {
        serveAnExpiredSession();
        Helper h;
        h.error = "The sign-in helper (omateams-signin) was not found.";
        useHelper(h);
        signedInWith(webToken(25 * 3600, "rt-old"));
        QSignalSpy failed(oauth.get(), &OAuth::failed);

        oauth->accessToken(kSpaces, [](const QString &) {});

        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(failed[0].at(1).toBool());
        QVERIFY(!oauth->isWebSession());
    }

    void requestsThatFailTogetherShareOneSilentSignIn()
    {
        serveAnExpiredSession();
        Helper h;
        useHelper(h);
        signedInWith(webToken(25 * 3600, "rt-old"));
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        QStringList got;

        oauth->accessToken("https://presence.teams.microsoft.com", [&got](const QString &t) { got << "presence:" + t; });
        oauth->accessToken("https://chatsvcagg.teams.microsoft.com", [&got](const QString &t) { got << "chats:" + t; });

        QTRY_COMPARE(got.size(), 2);
        QCOMPARE(h.runs, 1);
        QCOMPARE(failed.count(), 0);
    }

    void aSilentSignInAlreadyUnderWayAnswersAFailingRequest()
    {
        // The start-up of an app that slept for a weekend: the renewal is asked for at once, and a request fails
        // while the helper is still running. It must wait for the helper, not sign the user out and cancel it.
        serveAnExpiredSession();
        SignInHelper::Done finish;
        QString state;
        int runs = 0;
        oauth->setHelperRunner([&](const QUrl &url, bool, SignInHelper::Done done) {
            ++runs;
            finish = std::move(done);
            state = QUrlQuery(url).queryItemValue("state", QUrl::FullyDecoded);
        });
        signedInWith(webToken(25 * 3600, "rt-old"));
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        QString got;

        oauth->renewWebSessionIfDue();
        QCOMPARE(runs, 1);
        oauth->accessToken("https://presence.teams.microsoft.com", [&got](const QString &t) { got = t; });
        QTRY_VERIFY(server.requests.size() >= 1);
        QTest::qWait(100); // the refusal arrives
        QCOMPARE(failed.count(), 0);
        QVERIFY(got.isEmpty());
        QVERIFY(oauth->isWebSession());
        QCOMPARE(runs, 1);

        finish(QString(websignin::kRedirectUri) + "#code=the-code&state=" + state, QString(), false); // the helper is done

        QTRY_COMPARE(got, QString("at-refreshed"));
        QCOMPARE(runs, 1);
        QCOMPARE(failed.count(), 0);
    }

    void aSessionThatDiesRightAfterASilentSignInIsGivenUp()
    {
        // Microsoft hands out a new session and refuses it at once: the requests must not circle forever.
        server.statusOf = [](const Request &r) { return r.form("grant_type") == "authorization_code" ? 200 : 400; };
        server.respond = [](const Request &r) -> QByteArray {
            if (r.form("grant_type") == "authorization_code") return R"({"access_token":"at","refresh_token":"rt-new","expires_in":3600})";
            return R"({"error":"invalid_grant","error_description":"AADSTS700084: expired"})";
        };
        Helper h;
        useHelper(h);
        signedInWith(webToken(25 * 3600, "rt-old"));
        QSignalSpy failed(oauth.get(), &OAuth::failed);

        oauth->accessToken("https://presence.teams.microsoft.com", [](const QString &) {});

        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(failed[0].at(1).toBool());
        QCOMPARE(h.runs, 1); // one silent sign-in, not a loop
        QVERIFY(!oauth->isWebSession());
    }

    void aRequestRefusedWithAReplacedTokenIsAskedAgain()
    {
        // A request goes out with rt-old; before the refusal arrives, the session is replaced (a silent sign-in
        // finished meanwhile). The refusal says nothing about the new session: the request is made again.
        serveAnExpiredSession();
        Helper h;
        useHelper(h);
        signedInWith(webToken(25 * 3600, "rt-old"));
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        QString got;

        oauth->accessToken("https://presence.teams.microsoft.com", [&got](const QString &t) { got = t; });
        store->stored = webToken(60, "rt-new");
        oauth->loadStoredSession(); // the session is replaced while the request is on its way

        QTRY_COMPARE(got, QString("at-refreshed"));
        QCOMPARE(h.runs, 0); // no silent sign-in was needed
        QCOMPARE(failed.count(), 0);
    }

    void signingOutWhileRequestsWaitForASilentSignInDropsThem()
    {
        serveAnExpiredSession();
        SignInHelper::Done finish;
        int cancels = 0;
        oauth->setHelperRunner([&](const QUrl &, bool, SignInHelper::Done done) { finish = std::move(done); }, [&cancels] { ++cancels; });
        signedInWith(webToken(25 * 3600, "rt-old"));
        bool called = false;
        oauth->accessToken(kSpaces, [&called](const QString &) { called = true; });
        QTRY_VERIFY(server.requests.size() >= 1);
        QTest::qWait(100);

        oauth->signOut();
        finish(QString(), QString("cancelled"), true);

        QVERIFY(!called);
        QCOMPARE(cancels, 1);
        QVERIFY(!oauth->isWebSession());
    }

    void signingOutForgetsABrowserSession()
    {
        signedInWith(webToken(3600, "rt-web"));

        oauth->signOut();

        QVERIFY(!oauth->isWebSession());
        QCOMPARE(store->removed, 1);
        QString got = "<called>";
        QSignalSpy failed(oauth.get(), &OAuth::failed);
        oauth->accessToken(kSpaces, [&got](const QString &token) { got = token; });
        QCOMPARE(got, QString("<called>")); // no session: not called
        QCOMPARE(failed.count(), 1);
        QVERIFY(failed[0].at(1).toBool());
    }
};

QTEST_GUILESS_MAIN(OAuthTest)
#include "tst_oauth.moc"
