#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <functional>

class QProcess;

// Runs omateams-signin: a small QtWebEngine program that opens Microsoft's sign-in page, stops at the
// return address (before the page behind it loads), prints that address and exits. The app itself
// has no browser engine; the helper runs only while signing in, and silently (no window) every few
// hours to renew the 24-hour browser sign-in from its saved Microsoft session.
class SignInHelper : public QObject
{
    Q_OBJECT
public:
    // `returnUrl` is set on success; otherwise it is empty and `error` says why (`cancelled` is true
    // when the user closed the window or the run was cancelled).
    using Done = std::function<void(const QString &returnUrl, const QString &error, bool cancelled)>;

    explicit SignInHelper(QObject *parent = nullptr);
    ~SignInHelper() override;

    // Opens `url` and calls `done` once. Only one run at a time; a second call fails at once.
    void run(const QUrl &url, bool silent, Done done);
    void cancel();
    bool running() const { return m_process != nullptr; }

    // The helper's program: next to this application, else in PATH.
    static QString helperPath();
    // Forgets the helper's Microsoft session (cookies), on sign-out.
    static void forgetSession();
    // The helper's Microsoft session from before the rename (`<dataDir>/kollega-signin`) is moved
    // to `<dataDir>/omateams-signin`, so the renamed app needs no new sign-in. Nothing is done when
    // the new folder exists already. Returns whether it was moved.
    static bool takeOverLegacySession(const QString &dataDir);

private:
    void finish(const QString &returnUrl, const QString &error, bool cancelled);

    QProcess *m_process = nullptr;
    Done m_done;
    bool m_cancelling = false;
};
