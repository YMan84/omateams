#include "signinhelper.h"

#include "websignin.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>

// Exit codes of omateams-signin: 0 the return address was printed, 2 the window was closed,
// 3 a silent run found no answer in time.
namespace {
constexpr int kExitCancelled = 2;
constexpr int kExitTimeout = 3;
}

SignInHelper::SignInHelper(QObject *parent) : QObject(parent) {}

SignInHelper::~SignInHelper()
{
    if (m_process) {
        m_done = nullptr;
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(1000);
    }
}

QString SignInHelper::helperPath()
{
    const QString next = QCoreApplication::applicationDirPath() + QStringLiteral("/omateams-signin");
    if (QFileInfo(next).isExecutable()) return next;
    return QStandardPaths::findExecutable(QStringLiteral("omateams-signin"));
}

void SignInHelper::forgetSession()
{
    // The helper's application name is omateams-signin: its cookies and cache live under that name.
    QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/omateams-signin")).removeRecursively();
    QDir(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/omateams-signin")).removeRecursively();
}

bool SignInHelper::takeOverLegacySession(const QString &dataDir)
{
    const QDir dir(dataDir);
    if (dir.exists(QStringLiteral("omateams-signin")) || !dir.exists(QStringLiteral("kollega-signin"))) return false;
    return QDir().rename(dir.filePath(QStringLiteral("kollega-signin")), dir.filePath(QStringLiteral("omateams-signin")));
}

void SignInHelper::run(const QUrl &url, bool silent, Done done)
{
    if (m_process) {
        done(QString(), tr("A sign-in is already open."), false);
        return;
    }
    const QString program = helperPath();
    if (program.isEmpty()) {
        done(QString(), tr("The sign-in helper (omateams-signin) was not found."), false);
        return;
    }
    m_done = std::move(done);
    m_cancelling = false;
    m_process = new QProcess(this);
    // A silent run needs no window: Qt's offscreen platform keeps it invisible.
    if (silent) {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        m_process->setProcessEnvironment(env);
    }
    m_process->setProcessChannelMode(QProcess::SeparateChannels);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) finish(QString(), tr("The sign-in helper could not be started."), false);
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        // The return address is the last line the helper printed.
        QString returnUrl;
        for (const QByteArray &line : m_process->readAllStandardOutput().split('\n')) {
            const QString text = QString::fromUtf8(line).trimmed();
            if (WebSignIn::isRedirect(text)) returnUrl = text;
        }
        if (m_cancelling || (status == QProcess::NormalExit && code == kExitCancelled))
            finish(QString(), tr("The sign-in was cancelled."), true);
        else if (status == QProcess::NormalExit && code == kExitTimeout)
            finish(QString(), tr("No answer from the sign-in page."), false);
        else if (status == QProcess::NormalExit && code == 0 && !returnUrl.isEmpty())
            finish(returnUrl, QString(), false);
        else
            finish(QString(), tr("The sign-in window ended without an answer (exit %1).").arg(code), false);
    });
    QStringList args{QStringLiteral("--url"), url.toString(QUrl::FullyEncoded), QStringLiteral("--redirect"), QString::fromLatin1(websignin::kRedirectUri)};
    if (silent) args << QStringLiteral("--silent");
    m_process->start(program, args);
}

void SignInHelper::cancel()
{
    if (!m_process) return;
    m_cancelling = true;
    m_process->terminate();
}

void SignInHelper::finish(const QString &returnUrl, const QString &error, bool cancelled)
{
    if (!m_process) return;
    QProcess *process = m_process;
    m_process = nullptr;
    process->disconnect(this);
    process->deleteLater();
    Done done = std::move(m_done);
    m_done = nullptr;
    if (done) done(returnUrl, error, cancelled);
}
