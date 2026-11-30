// Teams on the web's browser sign-in (src/websignin.cpp): the authorize page, the PKCE challenge and the
// answer in the return address. Pure functions, no network.
#include "websignin.h"

#include <QtTest>
#include <QUrlQuery>

namespace {
const QString kAuthority = QStringLiteral("https://login.example/organizations");
const QString kReturn = QString::fromLatin1(websignin::kRedirectUri);
}

class WebSignInTest : public QObject
{
    Q_OBJECT

private slots:
    // --- PKCE ---------------------------------------------------------------------------------

    void challengeIsTheBase64UrlSha256OfTheVerifier()
    {
        // The example of RFC 7636, appendix B.
        QCOMPARE(WebSignIn::challengeFor("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"), QString("E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"));
    }

    void aNewSignInHasARandomVerifierOfAllowedLength()
    {
        const WebSignIn a = WebSignIn::create(kAuthority, false);
        const WebSignIn b = WebSignIn::create(kAuthority, false);

        QVERIFY(a.verifier().size() >= 43 && a.verifier().size() <= 128);
        QVERIFY(QRegularExpression("^[A-Za-z0-9_-]+$").match(a.verifier()).hasMatch()); // unreserved characters only
        QVERIFY(a.verifier() != b.verifier());
        QVERIFY(a.state() != b.state());
        QVERIFY(!a.state().isEmpty());
    }

    // --- the sign-in page -----------------------------------------------------------------------

    void theSignInPageIsTeamsOnTheWebsAuthorizationRequest()
    {
        const WebSignIn s = WebSignIn::createWith(kAuthority, false, "ver", "st");
        const QUrl url = s.url();
        const QUrlQuery q(url);

        QCOMPARE(url.scheme() + "://" + url.host() + url.path(), QString("https://login.example/organizations/oauth2/v2.0/authorize"));
        QCOMPARE(q.queryItemValue("client_id"), QString("5e3ce6c0-2b1f-4285-8d4b-75ee78787346"));
        QCOMPARE(q.queryItemValue("redirect_uri", QUrl::FullyDecoded), QString("https://teams.cloud.microsoft/v2/authv2"));
        QCOMPARE(q.queryItemValue("response_type"), QString("code"));
        QCOMPARE(q.queryItemValue("response_mode"), QString("fragment"));
        QCOMPARE(q.queryItemValue("code_challenge_method"), QString("S256"));
        QCOMPARE(q.queryItemValue("code_challenge"), WebSignIn::challengeFor("ver"));
        QCOMPARE(q.queryItemValue("state"), QString("st"));
        QCOMPARE(q.queryItemValue("prompt"), QString("select_account"));
        QVERIFY(q.queryItemValue("scope", QUrl::FullyDecoded).contains("https://api.spaces.skype.com/.default"));
        QVERIFY(q.queryItemValue("scope", QUrl::FullyDecoded).contains("offline_access"));
        QCOMPARE(s.verifier(), QString("ver"));
    }

    void aSilentSignInAsksMicrosoftNotToShowAnything()
    {
        const WebSignIn s = WebSignIn::createWith(kAuthority, true, "ver", "st");

        QCOMPARE(QUrlQuery(s.url()).queryItemValue("prompt"), QString("none"));
    }

    // --- the return address ----------------------------------------------------------------------

    void onlyTheTeamsReturnAddressStopsTheBrowser()
    {
        QVERIFY(WebSignIn::isRedirect(kReturn));
        QVERIFY(WebSignIn::isRedirect(kReturn + "#code=abc&state=st"));
        QVERIFY(!WebSignIn::isRedirect("https://teams.cloud.microsoft/v2/other"));
        QVERIFY(!WebSignIn::isRedirect("https://login.microsoftonline.com/common/oauth2/v2.0/authorize?x=1"));
        QVERIFY(!WebSignIn::isRedirect(QString()));
    }

    void theCodeIsInTheFragment()
    {
        const WebSignIn s = WebSignIn::createWith(kAuthority, false, "ver", "st");

        const auto a = s.answerFrom(kReturn + "#code=abc.def&client_info=x&state=st&session_state=y");

        QCOMPARE(a.code, QString("abc.def"));
        QVERIFY(a.error.isEmpty());
    }

    void aQueryAnswerIsAcceptedToo()
    {
        const WebSignIn s = WebSignIn::createWith(kAuthority, false, "ver", "st");

        QCOMPARE(s.answerFrom(kReturn + "?code=abc&state=st").code, QString("abc"));
    }

    void percentEncodedCodesAreDecoded()
    {
        const WebSignIn s = WebSignIn::createWith(kAuthority, false, "ver", "st");

        QCOMPARE(s.answerFrom(kReturn + "#code=a%2Bb%2Fc&state=st").code, QString("a+b/c"));
    }

    void anAnswerForAnotherSignInIsRefused()
    {
        const WebSignIn s = WebSignIn::createWith(kAuthority, false, "ver", "st");

        const auto a = s.answerFrom(kReturn + "#code=abc&state=other");

        QVERIFY(a.code.isEmpty());
        QVERIFY(!a.error.isEmpty());
    }

    void anAnswerWithoutAStateIsRefused()
    {
        const WebSignIn s = WebSignIn::createWith(kAuthority, false, "ver", "st");

        QVERIFY(s.answerFrom(kReturn + "#code=abc").code.isEmpty());
    }

    void anAnswerWithoutACodeIsAnError()
    {
        const WebSignIn s = WebSignIn::createWith(kAuthority, false, "ver", "st");

        const auto a = s.answerFrom(kReturn + "#state=st");

        QVERIFY(a.code.isEmpty());
        QVERIFY(!a.error.isEmpty());
    }

    void microsoftsErrorIsReportedWithItsFirstDescriptionLine()
    {
        const WebSignIn s = WebSignIn::createWith(kAuthority, false, "ver", "st");

        const auto a = s.answerFrom(kReturn + "#error=access_denied&error_description=AADSTS65004%3A+The+user+declined.%0D%0ATrace+ID%3A+x&state=st");

        QVERIFY(a.code.isEmpty());
        QCOMPARE(a.error, QString("access_denied: AADSTS65004: The user declined."));
        QVERIFY(!a.loginRequired);
    }

    void aSilentAttemptWithoutASessionIsLoginRequired()
    {
        const WebSignIn s = WebSignIn::createWith(kAuthority, true, "ver", "st");

        for (const char *error : {"login_required", "interaction_required", "consent_required", "account_selection_required"}) {
            const auto a = s.answerFrom(kReturn + "#error=" + error + "&error_description=AADSTS50058%3A+no+session&state=st");
            QVERIFY2(a.loginRequired, error);
            QVERIFY(a.code.isEmpty());
        }
    }

    void somethingThatIsNotTheReturnAddressIsNotAnAnswer()
    {
        const WebSignIn s = WebSignIn::createWith(kAuthority, false, "ver", "st");

        const auto a = s.answerFrom("https://evil.example/v2/authv2#code=abc&state=st");

        QVERIFY(a.code.isEmpty());
        QVERIFY(!a.error.isEmpty());
    }
};

QTEST_GUILESS_MAIN(WebSignInTest)
#include "tst_websignin.moc"
