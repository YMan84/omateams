#include "oauth.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimeZone>
#include <QUrlQuery>
#include <qt6keychain/keychain.h>
#include <utility>

Q_LOGGING_CATEGORY(lcOAuth, "omateams.oauth", QtInfoMsg)

namespace {
// A browser sign-in is stored as "web1|<sign-in time, epoch seconds>|<refresh token>"; a device code
// session as the bare refresh token.
constexpr auto kWebPrefix = "web1|";
// purple-teams: TEAMS_WORK_OAUTH_CLIENT_ID, TEAMS_OAUTH_RESOURCE, teams_get_tenant_host() without a tenant.
constexpr auto kClientId = "1fec8e78-bce4-4aaf-ab1b-5451cc387264";
constexpr auto kLoginResource = "https://api.spaces.skype.com";
constexpr auto kAuthority = "https://login.microsoftonline.com/organizations";
constexpr auto kKeychainKey = "refresh_token";
// Renew access tokens a little before they expire.
constexpr int kExpirySlackSecs = 120;
// A browser session that dies this soon after a silent sign-in is not renewed again: Microsoft would only
// say the same, and the requests would go round in a circle.
constexpr int kRenewGuardSecs = 120;

QJsonObject readJson(QNetworkReply *reply)
{
    return QJsonDocument::fromJson(reply->readAll()).object();
}

int intField(const QJsonObject &o, const char *name)
{
    // The v1 endpoints return some numbers as strings.
    const QJsonValue v = o.value(QLatin1String(name));
    return v.isString() ? v.toString().toInt() : v.toInt();
}

// The system keychain (KWallet / Secret Service) through QtKeychain, under one service name.
class KeychainTokenStore : public TokenStore
{
public:
    KeychainTokenStore(QObject *owner, const QString &service) : m_owner(owner), m_service(service) {}

    void read(std::function<void(const QString &)> done) override
    {
        auto *job = new QKeychain::ReadPasswordJob(m_service, m_owner);
        job->setKey(QString::fromLatin1(kKeychainKey));
        QObject::connect(job, &QKeychain::Job::finished, m_owner, [job, done] {
            done(job->error() == QKeychain::NoError ? job->textData() : QString());
        });
        job->start();
    }

    void write(const QString &token, std::function<void(const QString &)> done) override
    {
        auto *job = new QKeychain::WritePasswordJob(m_service, m_owner);
        job->setKey(QString::fromLatin1(kKeychainKey));
        job->setTextData(token);
        QObject::connect(job, &QKeychain::Job::finished, m_owner, [job, done] {
            done(job->error() == QKeychain::NoError ? QString() : job->errorString());
        });
        job->start();
    }

    void remove() override
    {
        auto *job = new QKeychain::DeletePasswordJob(m_service, m_owner);
        job->setKey(QString::fromLatin1(kKeychainKey));
        job->start();
    }

private:
    QObject *m_owner;
    QString m_service;
};
}

MigratingTokenStore::MigratingTokenStore(std::unique_ptr<TokenStore> current, std::vector<std::unique_ptr<TokenStore>> legacy)
    : m_current(std::move(current)), m_legacy(std::move(legacy))
{
}

void MigratingTokenStore::read(std::function<void(const QString &)> done)
{
    m_current->read([this, done](const QString &token) {
        if (!token.isEmpty()) done(token);
        else readLegacy(0, done);
    });
}

void MigratingTokenStore::readLegacy(size_t index, std::function<void(const QString &)> done)
{
    if (index >= m_legacy.size()) { done(QString()); return; }
    m_legacy[index]->read([this, index, done](const QString &found) {
        const QString token = found; // a copy: removing the old entry may clear what `found` refers to
        if (token.isEmpty()) { readLegacy(index + 1, done); return; }
        // The old copy goes only once the new one is written: a failed write keeps it.
        m_current->write(token, [this, index](const QString &error) {
            if (error.isEmpty()) m_legacy[index]->remove();
        });
        done(token);
    });
}

void MigratingTokenStore::write(const QString &token, std::function<void(const QString &)> done) { m_current->write(token, std::move(done)); }

void MigratingTokenStore::remove() { m_current->remove(); }

QString OAuth::keychainService() { return QStringLiteral("omateams"); }

// Where earlier versions kept the refresh token, newest first: the app's previous names, Kollega and
// ac-teams-native.
QStringList OAuth::legacyKeychainServices() { return {QStringLiteral("kollega"), QStringLiteral("ac-teams-native")}; }

namespace {
std::unique_ptr<TokenStore> keychainStore(QObject *owner)
{
    std::vector<std::unique_ptr<TokenStore>> legacy;
    for (const QString &service : OAuth::legacyKeychainServices()) legacy.push_back(std::make_unique<KeychainTokenStore>(owner, service));
    return std::make_unique<MigratingTokenStore>(std::make_unique<KeychainTokenStore>(owner, OAuth::keychainService()), std::move(legacy));
}
}

OAuth::OAuth(QObject *parent)
    : QObject(parent), m_store(keychainStore(this)), m_authority(QString::fromLatin1(kAuthority)), m_helper(this)
{
    connect(&m_pollTimer, &QTimer::timeout, this, &OAuth::pollDeviceCode);
    // A browser sign-in lasts 24 hours: every half hour, see whether it is due for a silent renewal.
    m_renewTimer.setInterval(30 * 60 * 1000);
    connect(&m_renewTimer, &QTimer::timeout, this, &OAuth::renewWebSessionIfDue);
    m_runHelper = [this](const QUrl &url, bool silent, SignInHelper::Done done) { m_helper.run(url, silent, std::move(done)); };
    m_cancelHelper = [this] { m_helper.cancel(); };
}

QNetworkReply *OAuth::postForm(const QString &path, const QList<QPair<QString, QString>> &fields, bool spa)
{
    QUrlQuery form;
    for (const auto &f : fields)
        form.addQueryItem(f.first, QString::fromLatin1(QUrl::toPercentEncoding(f.second)));
    QNetworkRequest req(QUrl(m_authority + path));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    req.setRawHeader("Accept", "application/json");
    // Microsoft redeems a single-page app's codes and refresh tokens only from the app's own origin.
    if (spa) req.setRawHeader("Origin", websignin::kOrigin);
    return m_nam.post(req, form.toString(QUrl::FullyEncoded).toLatin1());
}

QString OAuth::clientId() const
{
    return QString::fromLatin1(m_web ? websignin::kClientId : kClientId);
}

QString OAuth::encodeToken(const QString &refreshToken) const
{
    if (!m_web) return refreshToken;
    return QString::fromLatin1(kWebPrefix) + QString::number(m_webSignedInAt.toSecsSinceEpoch()) + QLatin1Char('|') + refreshToken;
}

void OAuth::useStoredToken(const QString &stored)
{
    m_web = false;
    m_webSignedInAt = QDateTime();
    m_refreshToken.clear();
    if (stored.startsWith(QLatin1String(kWebPrefix))) {
        const QString rest = stored.mid(int(qstrlen(kWebPrefix)));
        const int bar = rest.indexOf(QLatin1Char('|'));
        bool ok = false;
        const qint64 secs = bar > 0 ? rest.left(bar).toLongLong(&ok) : 0;
        if (ok && bar + 1 < rest.size()) {
            m_web = true;
            m_webSignedInAt = QDateTime::fromSecsSinceEpoch(secs, QTimeZone::UTC);
            m_refreshToken = rest.mid(bar + 1);
        }
    } else {
        m_refreshToken = stored;
    }
}

void OAuth::setHelperRunner(HelperRunner run, std::function<void()> cancel)
{
    m_runHelper = std::move(run);
    m_cancelHelper = std::move(cancel);
}

void OAuth::startWebLogin()
{
    if (m_webBusy) return;
    m_waitingForRenewal.clear(); // they belong to a session that is over
    emit webLoginStarted();
    runHelper(false);
}

void OAuth::cancelWebLogin()
{
    if (m_webBusy && m_cancelHelper) m_cancelHelper();
}

void OAuth::runHelper(bool silent)
{
    m_webBusy = true;
    m_webSignIn = WebSignIn::create(m_authority, silent);
    m_runHelper(m_webSignIn.url(), silent, [this, silent](const QString &returnUrl, const QString &error, bool cancelled) {
        // A silent run stays busy until its code is redeemed (redeemWebCode): a request that fails in between
        // must wait for it, not start another one.
        if (!silent) m_webBusy = false;
        if (cancelled) {
            if (!silent) {
                emit webLoginCancelled();
            } else {
                m_webBusy = false;
                finishRenewal(false);
            }
            return;
        }
        QString why = error;
        QString code;
        if (why.isEmpty()) {
            const WebSignIn::Answer answer = m_webSignIn.answerFrom(returnUrl);
            why = answer.error;
            code = answer.code;
        }
        if (!why.isEmpty()) {
            qCWarning(lcOAuth) << (silent ? "silent renewal of the browser sign-in failed:" : "browser sign-in failed:") << why;
            if (!silent) {
                emit failed(tr("Sign-in failed: %1").arg(why), false);
            } else {
                m_webBusy = false;
                finishRenewal(false);
            }
            return;
        }
        redeemWebCode(code, silent);
    });
}

void OAuth::redeemWebCode(const QString &code, bool silent)
{
    QNetworkReply *reply = postForm(QStringLiteral("/oauth2/v2.0/token"),
                                    {{QStringLiteral("grant_type"), QStringLiteral("authorization_code")},
                                     {QStringLiteral("client_id"), QString::fromLatin1(websignin::kClientId)},
                                     {QStringLiteral("code"), code},
                                     {QStringLiteral("code_verifier"), m_webSignIn.verifier()},
                                     {QStringLiteral("redirect_uri"), QString::fromLatin1(websignin::kRedirectUri)},
                                     {QStringLiteral("scope"), QString::fromLatin1(websignin::kScope)},
                                     {QStringLiteral("client_info"), QStringLiteral("1")}},
                                    true);
    connect(reply, &QNetworkReply::finished, this, [this, reply, silent] {
        reply->deleteLater();
        m_webBusy = false;
        const QJsonObject o = readJson(reply);
        const QString refresh = o.value(QLatin1String("refresh_token")).toString();
        if (refresh.isEmpty()) {
            const QString why = o.value(QLatin1String("error_description")).toString(reply->errorString()).section(QLatin1Char('\n'), 0, 0).trimmed();
            qCWarning(lcOAuth) << "the sign-in code was not accepted:" << why;
            if (!silent) emit failed(tr("Sign-in failed: %1").arg(why), false);
            else finishRenewal(false);
            return;
        }
        m_web = true;
        m_webSignedInAt = QDateTime::currentDateTimeUtc();
        // This first token is for the Teams middle tier: keep it instead of asking again right away.
        const QString access = o.value(QLatin1String("access_token")).toString();
        if (!silent) m_cache.clear();
        if (!access.isEmpty())
            m_cache.insert(QString::fromLatin1(kLoginResource),
                           {access, QDateTime::currentDateTimeUtc().addSecs(intField(o, "expires_in") - kExpirySlackSecs)});
        storeRefreshToken(refresh, true);
        m_renewTimer.start();
        qCInfo(lcOAuth) << (silent ? "browser sign-in renewed" : "browser sign-in done");
        if (silent) m_lastSilentRenewal = QDateTime::currentDateTimeUtc();
        if (!silent) emit signedIn();
        finishRenewal(true); // requests that waited for this session carry on
    });
}

void OAuth::finishRenewal(bool ok)
{
    if (m_waitingForRenewal.isEmpty()) return;
    const QList<WaitingRequest> waiting = std::exchange(m_waitingForRenewal, {});
    if (ok) {
        for (const auto &w : waiting)
            for (const auto &cb : w.callbacks) accessToken(w.resource, cb);
        return;
    }
    // Microsoft's session is gone too, or the helper could not run: only a sign-in the user takes part in is left.
    qCInfo(lcOAuth) << "the silent sign-in did not work: the session is over";
    const QString message = waiting.first().message;
    signOut();
    emit failed(message, true);
}

void OAuth::renewWebSessionIfDue()
{
    if (!m_web || m_webBusy || m_refreshToken.isEmpty() || !m_webSignedInAt.isValid()) return;
    if (m_webSignedInAt.secsTo(QDateTime::currentDateTimeUtc()) < kWebRenewAfterSecs) return;
    qCInfo(lcOAuth) << "renewing the browser sign-in silently";
    runHelper(true);
}

void OAuth::startDeviceLogin()
{
    // purple-teams: teams_do_devicecode_login()
    QNetworkReply *reply = postForm(QStringLiteral("/oauth2/devicecode"),
                                    {{QStringLiteral("client_id"), QString::fromLatin1(kClientId)},
                                     {QStringLiteral("resource"), QString::fromLatin1(kLoginResource)}});
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QJsonObject o = readJson(reply);
        m_deviceCode = o.value(QLatin1String("device_code")).toString();
        if (m_deviceCode.isEmpty()) {
            emit failed(tr("Sign-in not started: %1").arg(o.value(QLatin1String("error_description")).toString(reply->errorString())), false);
            return;
        }
        QString url = o.value(QLatin1String("verification_url")).toString();
        if (url.isEmpty()) url = o.value(QLatin1String("verification_uri")).toString();
        const int interval = qMax(intField(o, "interval"), 1);
        m_deviceCodeExpiresAt = QDateTime::currentDateTimeUtc().addSecs(intField(o, "expires_in"));
        m_pollTimer.start(interval * 1000);
        emit deviceCodeReceived(o.value(QLatin1String("user_code")).toString(), url, o.value(QLatin1String("message")).toString());
    });
}

void OAuth::cancelDeviceLogin()
{
    m_pollTimer.stop();
    m_deviceCode.clear();
}

void OAuth::pollDeviceCode()
{
    if (m_deviceCode.isEmpty()) { m_pollTimer.stop(); return; }
    if (QDateTime::currentDateTimeUtc() > m_deviceCodeExpiresAt) {
        cancelDeviceLogin();
        emit failed(tr("The code has expired: try again."), false);
        return;
    }
    // purple-teams: teams_devicecode_login_poll()
    QNetworkReply *reply = postForm(QStringLiteral("/oauth2/token"),
                                    {{QStringLiteral("client_id"), QString::fromLatin1(kClientId)},
                                     {QStringLiteral("grant_type"), QStringLiteral("urn:ietf:params:oauth:grant-type:device_code")},
                                     {QStringLiteral("code"), m_deviceCode}});
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (m_deviceCode.isEmpty()) return; // cancelled meanwhile
        const QJsonObject o = readJson(reply);
        const QString error = o.value(QLatin1String("error")).toString();
        if (error == QLatin1String("authorization_pending") || error == QLatin1String("slow_down")) return;
        cancelDeviceLogin();
        const QString refresh = o.value(QLatin1String("refresh_token")).toString();
        if (refresh.isEmpty()) {
            emit failed(tr("Sign-in failed: %1").arg(o.value(QLatin1String("error_description")).toString(reply->errorString())), false);
            return;
        }
        // This first token is for kLoginResource: keep it instead of asking again right away.
        const QString access = o.value(QLatin1String("access_token")).toString();
        if (!access.isEmpty())
            m_cache.insert(QString::fromLatin1(kLoginResource),
                           {access, QDateTime::currentDateTimeUtc().addSecs(intField(o, "expires_in") - kExpirySlackSecs)});
        m_web = false; // a device code session, whatever was stored before
        m_webSignedInAt = QDateTime();
        m_renewTimer.stop();
        storeRefreshToken(refresh, true);
        emit signedIn();
    });
}

void OAuth::accessToken(const QString &resource, TokenCallback cb)
{
    const auto cached = m_cache.constFind(resource);
    if (cached != m_cache.cend() && cached->expiresAt > QDateTime::currentDateTimeUtc()) {
        cb(cached->token);
        return;
    }
    if (m_refreshToken.isEmpty()) {
        emit failed(tr("No session: sign in again."), true);
        return;
    }
    // Several callers may ask for the same resource at once: one request serves them all.
    auto &waiting = m_pending[resource];
    waiting.append(std::move(cb));
    if (waiting.size() > 1) return;

    // The token this request is sent with: a request refused after the token was replaced is asked again.
    const QString usedToken = m_refreshToken;
    // purple-teams: teams_oauth_refresh_token_for_resource()
    QNetworkReply *reply = postForm(QStringLiteral("/oauth2/v2.0/token"),
                                    {{QStringLiteral("scope"), resource + QStringLiteral("/.default openid profile offline_access")},
                                     {QStringLiteral("client_id"), clientId()},
                                     {QStringLiteral("grant_type"), QStringLiteral("refresh_token")},
                                     {QStringLiteral("refresh_token"), m_refreshToken}},
                                    m_web);
    connect(reply, &QNetworkReply::finished, this, [this, reply, resource, usedToken] {
        reply->deleteLater();
        const QList<TokenCallback> callbacks = m_pending.take(resource);
        const QJsonObject o = readJson(reply);
        const QString access = o.value(QLatin1String("access_token")).toString();
        if (access.isEmpty()) {
            const QString error = o.value(QLatin1String("error")).toString();
            const bool lost = error == QLatin1String("invalid_grant") || error == QLatin1String("interaction_required");
            const QString message = tr("Token for %1 not obtained: %2")
                                        .arg(resource, o.value(QLatin1String("error_description")).toString(reply->errorString()).section(QLatin1Char('\n'), 0, 0));
            // The 24-hour token of a browser sign-in died (say, the laptop slept over a weekend). Teams on the web
            // signs in again silently from the Microsoft session then: do the same before giving up, and only ask
            // for a sign-in when Microsoft's own session is gone too.
            // Refused with a token that has been replaced since (a silent sign-in finished while this request was on
            // its way): nothing is wrong, ask again with the new one.
            if (lost && m_web && !m_refreshToken.isEmpty() && usedToken != m_refreshToken) {
                for (const auto &cb : callbacks) accessToken(resource, cb);
                return;
            }
            const bool justRenewed = m_lastSilentRenewal.isValid() && m_lastSilentRenewal.secsTo(QDateTime::currentDateTimeUtc()) < kRenewGuardSecs;
            if (lost && m_web && !justRenewed) {
                qCInfo(lcOAuth) << "the browser sign-in has expired: trying a silent sign-in before giving up";
                m_waitingForRenewal.append({resource, callbacks, message});
                if (!m_webBusy) runHelper(true); // a silent run already under way answers these requests too
                return;
            }
            if (lost) signOut();
            emit failed(message, lost);
            return;
        }
        storeRefreshToken(o.value(QLatin1String("refresh_token")).toString());
        m_cache.insert(resource, {access, QDateTime::currentDateTimeUtc().addSecs(intField(o, "expires_in") - kExpirySlackSecs)});
        for (const auto &cb : callbacks) cb(access);
    });
}

void OAuth::setTokenStore(std::unique_ptr<TokenStore> store) { m_store = std::move(store); }

void OAuth::setAuthority(const QString &authority) { m_authority = authority; }

void OAuth::loadStoredSession()
{
    m_store->read([this](const QString &token) {
        useStoredToken(token);
        emit ready(!m_refreshToken.isEmpty());
        if (m_web) m_renewTimer.start(); // the caller may ask for a renewal at once: renewWebSessionIfDue()
    });
}

void OAuth::storeRefreshToken(const QString &token, bool force)
{
    if (token.isEmpty() || (!force && token == m_refreshToken)) return;
    m_refreshToken = token;
    m_store->write(encodeToken(token), [this](const QString &error) {
        if (!error.isEmpty()) emit failed(tr("Cannot save the session in the keychain: %1").arg(error), false);
    });
}

void OAuth::signOut()
{
    cancelDeviceLogin();
    cancelWebLogin();
    m_waitingForRenewal.clear();
    m_renewTimer.stop();
    m_web = false;
    m_webSignedInAt = QDateTime();
    m_refreshToken.clear();
    m_cache.clear();
    m_pending.clear();
    m_store->remove();
}
