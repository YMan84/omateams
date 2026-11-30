// omateams-signin: Microsoft's sign-in page in a small window, only to catch the answer.
//
// Teams on the web's sign-in returns to https://teams.cloud.microsoft/v2/authv2, an address no
// other program can listen on. This helper opens the sign-in page in QtWebEngine, stops the browser
// when it is about to go to that address (before the page loads), prints the address (it carries
// the code) on one line of stdout and exits. OmaTeams itself has no browser engine: it starts this
// helper to sign in, and silently (--silent: no window, prompt=none) every few hours to renew the
// 24-hour sign-in from the Microsoft session kept in this helper's own web profile.
//
//   omateams-signin --url <sign-in page> --redirect <return address> [--silent]
//
// Exit status: 0 the return address was printed, 2 the window was closed, 3 a silent run got no
// answer in time, 64 bad arguments, 1 anything else.

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>
#include <cstdio>

class Bridge : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString url MEMBER m_url CONSTANT)
    Q_PROPERTY(QString redirect MEMBER m_redirect CONSTANT)
    Q_PROPERTY(bool silent MEMBER m_silent CONSTANT)
public:
    QString m_url;
    QString m_redirect;
    bool m_silent = false;

    // The browser reached the return address: the line this helper exists to print.
    Q_INVOKABLE void finished(const QString &returnUrl)
    {
        if (m_done) return;
        m_done = true;
        std::fprintf(stdout, "%s\n", returnUrl.toUtf8().constData());
        std::fflush(stdout);
        QCoreApplication::exit(0);
    }
    Q_INVOKABLE void cancelled()
    {
        if (m_done) return;
        m_done = true;
        QCoreApplication::exit(2);
    }
    Q_INVOKABLE void timedOut()
    {
        if (m_done) return;
        m_done = true;
        QCoreApplication::exit(3);
    }

private:
    bool m_done = false;
};

int main(int argc, char *argv[])
{
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    // The web profile (cookies: the Microsoft session) is kept under this name, apart from OmaTeams's.
    QCoreApplication::setApplicationName(QStringLiteral("omateams-signin"));

    Bridge bridge;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == QLatin1String("--url") && i + 1 < args.size()) bridge.m_url = args[++i];
        else if (args[i] == QLatin1String("--redirect") && i + 1 < args.size()) bridge.m_redirect = args[++i];
        else if (args[i] == QLatin1String("--silent")) bridge.m_silent = true;
    }
    if (bridge.m_url.isEmpty() || bridge.m_redirect.isEmpty()) {
        std::fprintf(stderr, "usage: omateams-signin --url <sign-in page> --redirect <return address> [--silent]\n");
        return 64;
    }

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("bridge"), &bridge);
    engine.load(QUrl(QStringLiteral("qrc:/signin/SignIn.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    return app.exec();
}

#include "main.moc"
