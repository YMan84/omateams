#pragma once

#include <QString>
#include <QUrl>

// Teams on the web's sign-in: the authorization code flow with PKCE, as a single-page app (what
// MSAL.js does in the browser). Used where the tenant blocks the device code flow.
//
// The identity is Teams on the web's (client id 5e3ce6c0-...), whose only return address is
// https://teams.cloud.microsoft/v2/authv2. A normal browser would load the real Teams page there, so
// the answer is caught by an embedded browser (the omateams-signin helper) before the page loads.
// Microsoft redeems a single-page app's codes and refresh tokens only from the Teams origin, so the
// token requests carry `Origin: https://teams.cloud.microsoft`. Such a refresh token lasts 24 hours
// from the sign-in; after that the sign-in has to be repeated (silently, with the helper's session).
namespace websignin {
inline constexpr auto kClientId = "5e3ce6c0-2b1f-4285-8d4b-75ee78787346";
inline constexpr auto kRedirectUri = "https://teams.cloud.microsoft/v2/authv2";
inline constexpr auto kOrigin = "https://teams.cloud.microsoft";
// What the sign-in asks for: the Teams middle tier (the first access token) and a refresh token.
inline constexpr auto kScope = "https://api.spaces.skype.com/.default openid profile offline_access";
}

class WebSignIn
{
public:
    // A new sign-in with a random verifier and state. `authority` is the login server's base
    // (https://login.microsoftonline.com/organizations). `silent` = prompt=none: Microsoft answers
    // at once from the browser session, or with login_required.
    static WebSignIn create(const QString &authority, bool silent);
    // The same with given verifier and state (the tests).
    static WebSignIn createWith(const QString &authority, bool silent, const QString &verifier, const QString &state);

    // The page to open in the browser.
    QUrl url() const { return m_url; }
    // The PKCE verifier, for redeeming the code.
    QString verifier() const { return m_verifier; }
    QString state() const { return m_state; }

    // Whether `url` is the return address (where the browser has to stop).
    static bool isRedirect(const QString &url);

    struct Answer
    {
        QString code;  // set on success
        QString error; // set otherwise: Microsoft's error (and its first description line), or why the answer is unusable
        bool loginRequired = false; // a silent attempt found no session (login_required, interaction_required...)
    };
    // The code in the return address (MSAL asks for the fragment; the query is accepted too).
    Answer answerFrom(const QString &returnUrl) const;

    // A PKCE challenge: base64url(sha256(verifier)) without padding.
    static QString challengeFor(const QString &verifier);

private:
    QString m_verifier;
    QString m_state;
    QUrl m_url;
};
