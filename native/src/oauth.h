#pragma once

#include "signinhelper.h"
#include "websignin.h"

#include <QDateTime>
#include <QHash>
#include <QNetworkAccessManager>
#include "showcase.h"
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <functional>
#include <memory>
#include <vector>

// Where the refresh token is kept between runs. The default is the system keychain; the
// tests use one in memory.
class TokenStore
{
public:
    virtual ~TokenStore() = default;
    // The stored token, or an empty string.
    virtual void read(std::function<void(const QString &token)> done) = 0;
    // `done` gets an empty string on success, else the error.
    virtual void write(const QString &token, std::function<void(const QString &error)> done) = 0;
    virtual void remove() = 0;
};

// A store that takes over a session kept under one of the app's earlier names: when
// `current` has no token, the first `legacy` store that has one gives it; the token is
// copied into `current` and removed from where it was. Writes and removals go to `current`.
class MigratingTokenStore : public TokenStore
{
public:
    MigratingTokenStore(std::unique_ptr<TokenStore> current, std::vector<std::unique_ptr<TokenStore>> legacy);
    void read(std::function<void(const QString &token)> done) override;
    void write(const QString &token, std::function<void(const QString &error)> done) override;
    void remove() override;

private:
    void readLegacy(size_t index, std::function<void(const QString &token)> done);

    std::unique_ptr<TokenStore> m_current;
    std::vector<std::unique_ptr<TokenStore>> m_legacy;
};

// Native Microsoft sign-in for a work/school account. Two ways in, then access tokens per
// resource from the stored refresh token:
//  - the OAuth device code flow (no browser at all; the Teams desktop app's client id), the
//    default of the upstream project, which tenants can block by policy;
//  - the browser sign-in of Teams on the web (websignin.h), through the omateams-signin helper
//    window, which a tenant cannot block without blocking Teams on the web. Its refresh token
//    lasts 24 hours, so it is renewed silently every few hours (renewWebSessionIfDue).
// Client id, endpoints and parameters follow purple-teams (teams_login.c, work build) and Teams on
// the web. The refresh token is kept in the system keychain (KWallet / Secret Service); a browser
// session is stored as "web1|<sign-in time, epoch seconds>|<token>".
class OAuth : public QObject
{
    Q_OBJECT
public:
    using TokenCallback = std::function<void(const QString &accessToken)>;
    // Opens the sign-in page (a window, or silent) and reports the return address.
    using HelperRunner = std::function<void(const QUrl &url, bool silent, SignInHelper::Done done)>;
    // A browser sign-in is renewed when it is this old (its token dies at 24 hours).
    static constexpr int kWebRenewAfterSecs = 12 * 3600;
    // The keychain service the refresh token is kept under, and the earlier ones a session is
    // taken over from (newest first).
    static QString keychainService();
    static QStringList legacyKeychainServices();

    explicit OAuth(QObject *parent = nullptr);
    // For the tests: another token store, and another login server than Microsoft's.
    void setTokenStore(std::unique_ptr<TokenStore> store);
    void setAuthority(const QString &authority);
    // For the tests: another way to open the sign-in page than the omateams-signin helper.
    void setHelperRunner(HelperRunner run, std::function<void()> cancel = {});

    // Reads the refresh token from the keychain; emits ready(hasSession).
    void loadStoredSession();
    void startDeviceLogin();
    void cancelDeviceLogin();
    // The browser sign-in: opens the sign-in window; emits webLoginStarted(), then signedIn() or failed().
    void startWebLogin();
    void cancelWebLogin();
    bool isWebSession() const { return m_web; }
    QDateTime webSignedInAt() const { return m_webSignedInAt; }
    // Signs in again silently when the browser sign-in is older than kWebRenewAfterSecs (does nothing
    // for a device code session). A failure is logged; the session lasts until its token dies.
    void renewWebSessionIfDue();
    // Forgets the refresh token (also in the keychain) and every cached access token.
    void signOut();

    // Calls `cb` with an access token for `resource` (e.g. "https://api.spaces.skype.com"),
    // from the cache or refreshed. On failure emits failed() and does not call `cb`.
    void accessToken(const QString &resource, TokenCallback cb);

signals:
    void ready(bool hasSession);
    void deviceCodeReceived(const QString &userCode, const QString &verificationUrl, const QString &message);
    // The browser sign-in window is open / was closed without signing in.
    void webLoginStarted();
    void webLoginCancelled();
    void signedIn();
    // `sessionLost` = the refresh token is no longer valid and a new sign-in is needed.
    void failed(const QString &message, bool sessionLost);

private:
    struct CachedToken { QString token; QDateTime expiresAt; };
    // A request whose refresh failed because the 24-hour browser token died: it waits for a silent sign-in.
    struct WaitingRequest { QString resource; QList<TokenCallback> callbacks; QString message; };
    void pollDeviceCode();
    // `force`: write even when the refresh token is the one already held (a renewed browser sign-in
    // carries a new sign-in time).
    void storeRefreshToken(const QString &token, bool force = false);
    // `spa`: sent as Teams on the web does (its Origin; the browser sign-in's client id is added by the caller).
    QNetworkReply *postForm(const QString &path, const QList<QPair<QString, QString>> &fields, bool spa = false);
    QString clientId() const;
    QString encodeToken(const QString &refreshToken) const;
    void useStoredToken(const QString &stored);
    void runHelper(bool silent);
    void redeemWebCode(const QString &code, bool silent);
    // A silent sign-in ended: carry on with the waiting requests, or, when it failed, give the session up.
    void finishRenewal(bool ok);

    NetworkAccess m_nam; // the network, or the showcase's answers (showcase.h)
    std::unique_ptr<TokenStore> m_store;
    QString m_authority;
    QString m_refreshToken;
    QHash<QString, CachedToken> m_cache;
    QHash<QString, QList<TokenCallback>> m_pending;
    QString m_deviceCode;
    QTimer m_pollTimer;
    QDateTime m_deviceCodeExpiresAt;

    // Browser sign-in
    bool m_web = false;
    QDateTime m_webSignedInAt;
    WebSignIn m_webSignIn;
    bool m_webBusy = false; // a window or a silent run is open
    QTimer m_renewTimer;
    SignInHelper m_helper;
    QList<WaitingRequest> m_waitingForRenewal;
    QDateTime m_lastSilentRenewal; // when a silent sign-in last gave a new session
    HelperRunner m_runHelper;
    std::function<void()> m_cancelHelper;
};
