// The operator's preferences (src/preferences.cpp): the thread column's width, the chat open last,
// how availability shows and my picture are remembered, and the agent command is read from the file.
// The scroll speed is omawarp's Scrolling, which keeps itself.
#include "preferences.h"

#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class PreferencesTest : public QObject
{
    Q_OBJECT
private slots:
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

};

QTEST_GUILESS_MAIN(PreferencesTest)
#include "tst_preferences.moc"
