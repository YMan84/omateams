// DesktopIntegration: the tray icon (omawarp's Tray) with its Status submenu and the presence and
// unread chats drawn into the icon, and start at login (omawarp's Autostart), with autostart files
// written under the app's earlier ids moved to the current one. QStandardPaths runs in test mode
// (~/.qttest), so the user's real autostart folder is never touched, and the session bus is a dead
// address, so no icon reaches the bar.
#include "desktopintegration.h"
#include "tray.h"

#include <QAction>
#include <QMenu>
#include <QSignalSpy>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QtTest>

namespace {
QString autostartDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/");
}
QString entryPath(const QString &id) { return autostartDir() + id + QStringLiteral(".desktop"); }
QString currentEntry() { return entryPath(QString::fromLatin1(DesktopIntegration::kDesktopId)); }
}

class DesktopIntegrationTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }
    void init()
    {
        QDir(autostartDir()).removeRecursively();
        QVERIFY(QDir().mkpath(autostartDir()));
    }
    void cleanupTestCase() { QDir(autostartDir()).removeRecursively(); }

    void legacyAutostartEntryIsMovedToTheCurrentId_data()
    {
        QTest::addColumn<QString>("legacyId");
        // Written by hand, not taken from kLegacyDesktopIds: dropping an id there must fail here.
        QTest::newRow("ac-teams-native") << QStringLiteral("org.ac.teams.native");
        QTest::newRow("kollega") << QStringLiteral("io.github.andreacimino.kollega");
    }
    void legacyAutostartEntryIsMovedToTheCurrentId()
    {
        QFETCH(QString, legacyId);
        QFile legacy(entryPath(legacyId));
        QVERIFY(legacy.open(QIODevice::WriteOnly));
        legacy.write("[Desktop Entry]\nName=OmaTeams\nType=Application\n");
        legacy.close();

        DesktopIntegration integration;

        QVERIFY(!QFile::exists(entryPath(legacyId)));
        QVERIFY(integration.startAtLogin());
        QFile current(currentEntry());
        QVERIFY(current.open(QIODevice::ReadOnly));
        QVERIFY(current.readAll().contains("Icon=omateams\n"));
    }

    void noEntryIsCreatedWithoutALegacyOne()
    {
        DesktopIntegration integration;

        QVERIFY(!integration.startAtLogin());
        QVERIFY(!QFile::exists(currentEntry()));
    }

    void theTrayHasAStatusSubmenuAboveQuit()
    {
        DesktopIntegration integration;
        const QList<QAction *> entries = integration.tray()->menu()->actions();
        QVERIFY(entries.size() >= 3);
        QMenu *status = entries.first()->menu();
        QVERIFY(status);
        QCOMPARE(status->title(), QStringLiteral("Status"));
        QCOMPARE(status->actions().size(), 6);
        QCOMPARE(entries.last()->text(), QStringLiteral("Quit")); // omawarp's, last
        // Picking one asks for that availability.
        QSignalSpy asked(&integration, &DesktopIntegration::availabilityRequested);
        status->actions().at(1)->trigger();
        QCOMPARE(asked.count(), 1);
        QCOMPARE(asked.first().first().toString(), QStringLiteral("Busy"));
        // My presence ticks its entry.
        integration.setPresence("Away");
        for (QAction *a : status->actions()) QCOMPARE(a->isChecked(), a->data().toString() == QLatin1String("Away"));
    }

    void thePresenceAndUnreadChatsAreDrawnIntoTheIconAndSaidInItsTooltip()
    {
        // The tray has no "needs attention" state: unread chats are a red dot at the icon's top right,
        // the presence a dot at its bottom right.
        DesktopIntegration integration;
        QCOMPARE(integration.toolTip(), QStringLiteral("OmaTeams"));
        const auto corner = [](const QIcon &icon, bool top) {
            const QImage image = icon.pixmap(64, 64).toImage();
            return image.pixelColor(64 - 10, top ? 9 : 64 - 10);
        };
        const QColor plainTop = corner(integration.icon(), true);
        integration.setPresence("Available");
        QVERIFY(integration.toolTip().startsWith(QStringLiteral("OmaTeams · ")));
        QVERIFY(corner(integration.icon(), false) != corner(DesktopIntegration::trayIcon(QString(), 0), false)); // the presence dot
        QCOMPARE(corner(integration.icon(), true), plainTop); // no unread mark yet
        integration.setUnreadCount(3);
        QVERIFY(integration.toolTip().endsWith(QStringLiteral("3 unread chats")));
        const QColor red = corner(integration.icon(), true);
        QVERIFY2(red.red() > 150 && red.green() < 100 && red.blue() < 120, qPrintable(red.name()));
        integration.setUnreadCount(1);
        QVERIFY(integration.toolTip().endsWith(QStringLiteral("1 unread chat")));
        integration.setUnreadCount(0);
        QCOMPARE(corner(integration.icon(), true), plainTop);
    }

    void switchingOffRemovesTheEntry()
    {
        DesktopIntegration integration;
        integration.setStartAtLogin(true);
        QVERIFY(QFile::exists(currentEntry()));

        integration.setStartAtLogin(false);

        QVERIFY(!QFile::exists(currentEntry()));
    }
};

int main(int argc, char *argv[])
{
    // Qt finds the bar's tray through the session bus, even offscreen: a dead address keeps the
    // test's icon out of the operator's bar (as omawarp's tray tests do).
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent/omateams-test");
    // omawarp's Tray is Qt Widgets' tray icon: a widgets application is needed.
    QApplication app(argc, argv);
    QGuiApplication::setDesktopFileName(QStringLiteral("omateams")); // the autostart entry's name and icon
    DesktopIntegrationTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_desktopintegration.moc"
