// The operator's preferences (src/preferences.cpp): the scroll speed starts at four times what the
// system sends, is kept within its bounds, and is remembered.
#include "preferences.h"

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
        QCOMPARE(preferences.scrollSpeed(), 4.0);
    }
    void theScrollSpeedIsRemembered()
    {
        QTemporaryDir dir;
        {
            Preferences preferences(dir.filePath("settings.ini"));
            QSignalSpy changed(&preferences, &Preferences::changed);
            preferences.setScrollSpeed(6);
            QCOMPARE(changed.count(), 1);
            preferences.setScrollSpeed(6);
            QCOMPARE(changed.count(), 1); // the same speed again is no change
        }
        QCOMPARE(Preferences(dir.filePath("settings.ini")).scrollSpeed(), 6.0);
    }
    void theScrollSpeedStaysWithinItsBounds()
    {
        QTemporaryDir dir;
        Preferences preferences(dir.filePath("settings.ini"));
        preferences.setScrollSpeed(0);
        QCOMPARE(preferences.scrollSpeed(), 0.5);
        preferences.setScrollSpeed(500);
        QCOMPARE(preferences.scrollSpeed(), 20.0);
    }
};

QTEST_GUILESS_MAIN(PreferencesTest)
#include "tst_preferences.moc"
