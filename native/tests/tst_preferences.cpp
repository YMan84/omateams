// The operator's preferences (src/preferences.cpp): the scroll speed starts at four times what the
// system sends, is kept within its bounds, and is remembered.
#include "preferences.h"

#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class PreferencesTest : public QObject
{
    Q_OBJECT
private slots:
    void scrollingStartsAtFourTimesTheSystem()
    {
        QTemporaryDir dir;
        Preferences preferences(dir.filePath("settings.ini"));
        QCOMPARE(preferences.scrollSpeed(), 1.0); // as the browsers scroll
    }
    void theOldRawScrollSpeedIsNotReadAsTheFineTune()
    {
        // `scrollSpeed` multiplied what Qt passed on (4 or 5); the fine-tune sits on top of the browsers'
        // ×12, so an old value read as one would scroll five times too fast.
        QTemporaryDir dir;
        QSettings(dir.filePath("settings.ini"), QSettings::IniFormat).setValue("scrollSpeed", 5);
        QCOMPARE(Preferences(dir.filePath("settings.ini")).scrollSpeed(), 1.0);
    }
    void theScrollSpeedIsRemembered()
    {
        QTemporaryDir dir;
        {
            Preferences preferences(dir.filePath("settings.ini"));
            QSignalSpy changed(&preferences, &Preferences::changed);
            preferences.setScrollSpeed(1.5);
            QCOMPARE(changed.count(), 1);
            preferences.setScrollSpeed(1.5);
            QCOMPARE(changed.count(), 1); // the same speed again is no change
        }
        QCOMPARE(Preferences(dir.filePath("settings.ini")).scrollSpeed(), 1.5);
    }
    void theThreadColumnsWidthIsRemembered()
    {
        QTemporaryDir dir;
        {
            Preferences preferences(dir.filePath("settings.ini"));
            QCOMPARE(preferences.threadWidth(), 0); // not set: the window's default
            QSignalSpy changed(&preferences, &Preferences::changed);
            preferences.setThreadWidth(512.6);
            QCOMPARE(preferences.threadWidth(), 513);
            QCOMPARE(changed.count(), 1);
            preferences.setThreadWidth(-20);
            QCOMPARE(preferences.threadWidth(), 0);
            preferences.setThreadWidth(480);
        }
        QCOMPARE(Preferences(dir.filePath("settings.ini")).threadWidth(), 480);
    }

    void theLastOpenConversationAndThreadAreRemembered()
    {
        QTemporaryDir dir;
        {
            Preferences preferences(dir.filePath("settings.ini"));
            QVERIFY(preferences.lastConversation().isEmpty());
            QVERIFY(preferences.lastThread().isEmpty());
            preferences.setLastConversation("19:devops@thread.tacv2");
            preferences.setLastThread("1764531780000");
        }
        Preferences again(dir.filePath("settings.ini"));
        QCOMPARE(again.lastConversation(), QStringLiteral("19:devops@thread.tacv2"));
        QCOMPARE(again.lastThread(), QStringLiteral("1764531780000"));
    }

    void availabilityIsTeamsDotAndMyPictureIsHiddenToStart()
    {
        // Teams' looks to start.
        QTemporaryDir dir;
        Preferences preferences(dir.filePath("settings.ini"));
        QCOMPARE(preferences.presenceStyle(), QStringLiteral("dot"));
        QVERIFY(!preferences.showOwnAvatar());
    }
    void theAvailabilityStyleAndMyPictureAreRemembered()
    {
        QTemporaryDir dir;
        {
            Preferences preferences(dir.filePath("settings.ini"));
            QSignalSpy changed(&preferences, &Preferences::changed);
            preferences.setPresenceStyle("ring");
            preferences.setShowOwnAvatar(true);
            QCOMPARE(changed.count(), 2);
            preferences.setPresenceStyle("ring");
            preferences.setShowOwnAvatar(true);
            QCOMPARE(changed.count(), 2); // the same again is no change
        }
        Preferences again(dir.filePath("settings.ini"));
        QCOMPARE(again.presenceStyle(), QStringLiteral("ring"));
        QVERIFY(again.showOwnAvatar());
        // Anything else is the dot.
        again.setPresenceStyle("sparkles");
        QCOMPARE(again.presenceStyle(), QStringLiteral("dot"));
    }

    void theAgentCommandIsReadFromTheSettingsFile()
    {
        // None to start (the button is hidden); the operator writes agent/command into the file.
        QTemporaryDir dir;
        QCOMPARE(Preferences(dir.filePath("settings.ini")).agentCommand(), QString());
        {
            QSettings file(dir.filePath("settings.ini"), QSettings::IniFormat);
            file.setValue("agent/command", "  ~/Scripts/bash/omateams-agent.sh --space Athenium  ");
        }
        QCOMPARE(Preferences(dir.filePath("settings.ini")).agentCommand(), QStringLiteral("~/Scripts/bash/omateams-agent.sh --space Athenium"));
    }

    void theScrollSpeedStaysWithinItsBounds()
    {
        QTemporaryDir dir;
        Preferences preferences(dir.filePath("settings.ini"));
        preferences.setScrollSpeed(0);
        QCOMPARE(preferences.scrollSpeed(), 0.25);
        preferences.setScrollSpeed(500);
        QCOMPARE(preferences.scrollSpeed(), 4.0);
    }
};

QTEST_GUILESS_MAIN(PreferencesTest)
#include "tst_preferences.moc"
