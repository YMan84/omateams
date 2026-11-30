#include "websignin.h"

#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QUrlQuery>

namespace {
// A random URL-safe string (RFC 7636: 43 to 128 characters of the unreserved set).
QString randomToken(int bytes)
{
    QByteArray raw(bytes, Qt::Uninitialized);
    for (int i = 0; i < bytes; ++i) raw[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
    return QString::fromLatin1(raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

// A value of the answer, decoded as a form value: "+" is a space, %XX a byte.
QString formValue(const QUrlQuery &params, const QString &name)
{
    QString raw = params.queryItemValue(name, QUrl::FullyEncoded);
    raw.replace(QLatin1Char('+'), QLatin1Char(' '));
    return QUrl::fromPercentEncoding(raw.toUtf8());
}
}

QString WebSignIn::challengeFor(const QString &verifier)
{
    const QByteArray digest = QCryptographicHash::hash(verifier.toLatin1(), QCryptographicHash::Sha256);
    return QString::fromLatin1(digest.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

WebSignIn WebSignIn::create(const QString &authority, bool silent)
{
    return createWith(authority, silent, randomToken(48), randomToken(24));
}

WebSignIn WebSignIn::createWith(const QString &authority, bool silent, const QString &verifier, const QString &state)
{
    WebSignIn s;
    s.m_verifier = verifier;
    s.m_state = state;
    QUrl url(authority + QStringLiteral("/oauth2/v2.0/authorize"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("client_id"), QString::fromLatin1(websignin::kClientId));
    q.addQueryItem(QStringLiteral("scope"), QString::fromLatin1(websignin::kScope));
    q.addQueryItem(QStringLiteral("redirect_uri"), QString::fromLatin1(websignin::kRedirectUri));
    q.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
    q.addQueryItem(QStringLiteral("response_mode"), QStringLiteral("fragment"));
    q.addQueryItem(QStringLiteral("code_challenge"), challengeFor(verifier));
    q.addQueryItem(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
    q.addQueryItem(QStringLiteral("state"), state);
    q.addQueryItem(QStringLiteral("client_info"), QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("prompt"), silent ? QStringLiteral("none") : QStringLiteral("select_account"));
    url.setQuery(q);
    s.m_url = url;
    return s;
}

bool WebSignIn::isRedirect(const QString &url)
{
    return url.startsWith(QLatin1String(websignin::kRedirectUri));
}

WebSignIn::Answer WebSignIn::answerFrom(const QString &returnUrl) const
{
    Answer a;
    if (!isRedirect(returnUrl)) {
        a.error = QStringLiteral("Unexpected sign-in return address");
        return a;
    }
    const QUrl url(returnUrl);
    // MSAL asks for the answer in the fragment; the query is accepted too.
    QUrlQuery params(url.fragment(QUrl::FullyEncoded));
    if (params.isEmpty()) params = QUrlQuery(url.query(QUrl::FullyEncoded));
    const QString error = formValue(params, QStringLiteral("error"));
    if (!error.isEmpty()) {
        const QString description = formValue(params, QStringLiteral("error_description")).section(QLatin1Char('\n'), 0, 0).trimmed();
        a.error = description.isEmpty() ? error : error + QStringLiteral(": ") + description.left(200);
        a.loginRequired = error == QLatin1String("login_required") || error == QLatin1String("interaction_required")
            || error == QLatin1String("consent_required") || error == QLatin1String("account_selection_required");
        return a;
    }
    if (formValue(params, QStringLiteral("state")) != m_state) {
        a.error = QStringLiteral("The sign-in answer does not belong to this sign-in");
        return a;
    }
    a.code = formValue(params, QStringLiteral("code"));
    if (a.code.isEmpty()) a.error = QStringLiteral("The sign-in returned no code");
    return a;
}
