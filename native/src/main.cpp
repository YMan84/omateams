#include <QApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QMutex>
#include <QLocale>
#include <QStandardPaths>
#include <QTimer>
#include <QTranslator>
#include <QQuickWindow>

#include "markdownhighlighter.h"
#include "emojicatalog.h"
#include "backend.h"
#include "showcase.h"
#include "desktopintegration.h"
#include "hyprland.h"
#include "instance.h"
#include "startrequest.h"
#include "signinhelper.h"
#include "preferences.h"
#include "theme.h"

// Everything logged also goes to ~/.cache/omateams/omateams/omateams.log (kept
// small: rotated at 5 MB, one older copy), so a run from the menu can be looked at too.
static void installFileLog()
{
    static QFile *file = nullptr;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    const QString path = dir + QStringLiteral("/omateams.log");
    if (QFileInfo(path).size() > 5 * 1024 * 1024) { QFile::remove(path + QStringLiteral(".1")); QFile::rename(path, path + QStringLiteral(".1")); }
    file = new QFile(path);
    if (!file->open(QIODevice::Append | QIODevice::Text)) return;
    static QtMessageHandler previous = nullptr;
    static QMutex mutex;
    previous = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &context, const QString &message) {
        {
            QMutexLocker lock(&mutex);
            const QString line = QStringLiteral("%1 %2: %3\n").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")),
                                                                  QString::fromLatin1(context.category ? context.category : "default"), message);
            file->write(line.toUtf8());
            file->flush();
        }
        if (previous) previous(type, context, message);
    });
}

int main(int argc, char *argv[])
{
    // Showcase mode works in fresh temporary folders, set before anything reads them.
    Showcase::isolate();
    // QApplication (not QGuiApplication): omawarp's Tray is Qt Widgets' tray icon.
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("omateams"));
    QCoreApplication::setApplicationName(QStringLiteral("omateams"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("OmaTeams")); // the autostart entry's name
    // A showcase window has its own app id: shortcuts that find OmaTeams by its class (Super+T)
    // never land on it, and it never stands in for the operator's own window.
    QGuiApplication::setDesktopFileName(Showcase::active() ? QStringLiteral("omateams-showcase") : QStringLiteral("omateams"));

    // `omateams --open-chat <id>` (the atom launcher's `ot`, a message's card) opens that chat, and the
    // cards' other buttons make the other requests (StartRequest); a plain start (Super+T, the menu)
    // shows the window. One window per user (omawarp's Instance, under omateams-<USER>): when one
    // runs, it is handed the request and this start ends. Screenshots and demo mode stay a separate
    // window on purpose.
    const QStringList request = StartRequest::fromArguments(QCoreApplication::arguments());
    const bool alone = qEnvironmentVariableIsSet("OMATEAMS_SCREENSHOT") || qEnvironmentVariable("OMATEAMS_DEMO") == QLatin1String("1")
        || Showcase::active();
    if (!alone && Instance::handOver(request)) return 0;
    // A screenshot, the demo or a showcase keeps nothing of the operator's (omawarp's WindowState): the
    // default notification sound, and its cards only recorded (Backend).
    WindowState::setKeeping(!alone);

    installFileLog();
    // Before anything can start the sign-in helper: its session from the app's earlier name.
    if (SignInHelper::takeOverLegacySession(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)))
        qInfo() << "Moved the sign-in session from kollega-signin to omateams-signin";
    // Interface language: the system's, when a translation exists (English otherwise).
    QTranslator translator;
    if (translator.load(QLocale(), QStringLiteral("omateams"), QStringLiteral("_"), QStringLiteral(":/i18n")))
        QCoreApplication::installTranslator(&translator);
    // The task bar finds the icon through the desktop entry (installed); the embedded one
    // covers a build run from the checkout.
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("omateams"), QIcon(QStringLiteral(":/OmaTeams/icon.svg"))));

    // Qt Quick Controls' plain Basic style, drawn in the Omarchy theme's colors (Main.qml hands
    // the theme to the window's palette); QT_QUICK_CONTROLS_STYLE still overrides it.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"))
        QQuickStyle::setStyle(QStringLiteral("Basic"));
    // The Omarchy theme, followed live, and the operator's preferences.
    Theme theme(Showcase::themeDirectory()); // the live Omarchy theme, or the showcase's fixed one
    Preferences preferences;

    qmlRegisterUncreatableType<Backend>("OmaTeams", 1, 0, "Backend", QStringLiteral("Provided by the application"));
    qmlRegisterType<MarkdownHighlighter>("OmaTeams", 1, 0, "MarkdownHighlighter");

    Backend backend;
    // The tray icon keeps the app running while the window is closed (notifications and push keep
    // working): omawarp's Tray hides the window on close while it is in a tray.
    DesktopIntegration desktop;
    EmojiCatalog emojis;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.rootContext()->setContextProperty(QStringLiteral("desktop"), &desktop);
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("preferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("emojis"), &emojis);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(-1); }, Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/OmaTeams/qml/Main.qml")));
    Showcase::startTimeline(); // showcase mode: the scene's steps, from now
    if (!engine.rootObjects().isEmpty())
        desktop.setWindow(qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()));
    QObject::connect(&backend, &Backend::unreadCountChanged, &desktop, [&] { desktop.setUnreadCount(backend.unreadCount()); });
    // The organization's own emoji join the reaction picker.
    QObject::connect(&backend, &Backend::customEmojiFetched, &emojis, &EmojiCatalog::setCustomEmojiReply);
    // Later starts hand their request to this window (omawarp's Instance): shown and raised, a chat
    // opened, a card's button acted on. The request is checked here and in Backend::actOn, where it
    // is acted on (StartRequest).
    auto *mainWindow = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    Instance instance;
    if (!alone) {
        instance.listen();
        QObject::connect(&instance, &Instance::requested, &app, [&backend, mainWindow](const QStringList &request) {
            if (!StartRequest::isUnderstood(request)) {
                qInfo() << "another start: a request not understood, ignored";
                return;
            }
            qInfo().noquote() << "another start:" << (request.isEmpty() ? QStringLiteral("show the window") : request.first());
            if (backend.actOn(request)) Hyprland::raise(mainWindow);
        });
    }
    // Started with a request and no window running (a card clicked after quitting): acted on once
    // the window is up; a call's buttons then find no call ringing.
    if (!request.isEmpty() && StartRequest::isUnderstood(request))
        QTimer::singleShot(0, &backend, [&backend, request] { backend.actOn(request); });
    // Screenshot helper (demo mode): OMATEAMS_SCREENSHOT=<file.png> saves the window after
    // OMATEAMS_SCREENSHOT_DELAY seconds (default 20) and quits.
    if (qEnvironmentVariableIsSet("OMATEAMS_SCREENSHOT") && !engine.rootObjects().isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        const int delay = qEnvironmentVariableIsSet("OMATEAMS_SCREENSHOT_DELAY") ? qEnvironmentVariableIntValue("OMATEAMS_SCREENSHOT_DELAY") : 20;
        const QString file = qEnvironmentVariable("OMATEAMS_SCREENSHOT");
        if (window) { window->setWidth(1280); window->setHeight(800); }
        QTimer::singleShot(std::chrono::seconds(delay), &app, [window, file] {
            if (window) window->grabWindow().save(file);
            QCoreApplication::quit();
        });
    }
    // Own presence on the tray icon; the tray's status menu sets it.
    QObject::connect(&backend, &Backend::presenceChanged, &desktop, [&] { desktop.setPresence(backend.presenceOf(backend.property("selfMriValue").toString())); });
    QObject::connect(&backend, &Backend::selfChanged, &desktop, [&] { desktop.setPresence(backend.presenceOf(backend.property("selfMriValue").toString())); });
    QObject::connect(&desktop, &DesktopIntegration::availabilityRequested, &backend, &Backend::setMyAvailability);

    return app.exec();
}
