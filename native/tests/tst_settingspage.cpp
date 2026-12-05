// The settings page (qml/SettingsPage.qml) in a QML engine with a stand-in backend: each list
// starts with the system default, shows the stored choice, and choosing writes it; the scroll speed
// is omawarp's Scrolling, a speed the palette set between the presets showing as itself; the
// notification sound is omawarp's SoundSetting. omawarp keeps both in a settings file under the
// test's own config folder.
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QQuickStyle>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include "preferences.h"
#include "scrolling.h"
#include "theme.h"

class BackendStub : public QObject
{
    Q_OBJECT
public:
    Q_INVOKABLE QVariantList mediaDevices(const QString &kind) const
    {
        asked << kind;
        QVariantList list{QVariantMap{{"id", ""}, {"name", "System default"}}};
        if (kind == "audioInput") list << QVariantMap{{"id", "mic.usb"}, {"name", "USB Microphone"}} << QVariantMap{{"id", "mic.builtin"}, {"name", "Built-in Microphone"}};
        else if (kind == "audioOutput") list << QVariantMap{{"id", "spk.headset"}, {"name", "Headset"}};
        else if (kind == "camera") list << QVariantMap{{"id", "/dev/video0"}, {"name", "Integrated Camera"}} << QVariantMap{{"id", "/dev/video2"}, {"name", "USB Camera"}};
        return list;
    }
    Q_INVOKABLE QString selectedDevice(const QString &kind) const { return chosen.value(kind); }
    Q_INVOKABLE void selectDevice(const QString &kind, const QString &id) { chosen.insert(kind, id); changes << kind + "=" + id; }

    QMap<QString, QString> chosen;
    QStringList changes;
    mutable QStringList asked;
};

class SettingsPageTest : public QObject
{
    Q_OBJECT
    QTemporaryDir themeDir;
    Theme theme{themeDir.path()};
    Preferences preferences{themeDir.filePath("settings.ini")};
    QQmlEngine engine;
    BackendStub backend;
    QQuickWindow window;
    QQmlComponent *component = nullptr;
    QQuickItem *page = nullptr;

    QObject *combo(const QString &name) { QObject *c = page->findChild<QObject *>(name); Q_ASSERT(c); return c; }

private slots:
    void initTestCase()
    {
        QQuickStyle::setStyle(QStringLiteral("Basic")); // as the app
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(themeDir.filePath("config")));
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("preferences", &preferences);
        component = new QQmlComponent(&engine, QUrl::fromLocalFile(QStringLiteral(OMATEAMS_QML_DIR "/SettingsPage.qml")));
        if (component->isError()) qWarning() << component->errors();
        QVERIFY2(component->isReady(), qPrintable(component->errorString()));
    }
    void cleanupTestCase() { delete component; }

    void init()
    {
        backend.chosen.clear();
        backend.changes.clear();
        backend.asked.clear();
    }
    void cleanup() { delete page; page = nullptr; }

    void open()
    {
        page = qobject_cast<QQuickItem *>(component->create());
        QVERIFY(page);
        page->setParentItem(window.contentItem());
        page->setSize(QSizeF(600, 400));
        window.resize(640, 440);
        window.show();
    }

    void everyListStartsWithTheSystemDefaultAndShowsItWhenNothingIsChosen()
    {
        open();
        QStringList asked = backend.asked;
        asked.sort(); // QML completes sibling items in reverse order
        QCOMPARE(asked, (QStringList{"audioInput", "audioOutput", "camera"}));
        for (const char *name : {"audioInputCombo", "audioOutputCombo", "cameraCombo"}) {
            QObject *c = combo(name);
            QCOMPARE(c->property("currentIndex").toInt(), 0);
            QCOMPARE(c->property("count").toInt() >= 2, true);
            QCOMPARE(c->property("currentText").toString(), QStringLiteral("System default"));
        }
        QCOMPARE(combo("audioInputCombo")->property("count").toInt(), 3);
        QCOMPARE(combo("cameraCombo")->property("count").toInt(), 3);
    }

    void aStoredChoiceIsSelectedWhenThePageOpens()
    {
        backend.chosen["audioInput"] = "mic.builtin";
        backend.chosen["camera"] = "/dev/video2";
        open();
        QCOMPARE(combo("audioInputCombo")->property("currentText").toString(), QStringLiteral("Built-in Microphone"));
        QCOMPARE(combo("cameraCombo")->property("currentText").toString(), QStringLiteral("USB Camera"));
        QCOMPARE(combo("audioOutputCombo")->property("currentText").toString(), QStringLiteral("System default"));
        QVERIFY(backend.changes.isEmpty()); // opening the page changes nothing
    }

    void aStoredChoiceThatIsUnpluggedShowsTheDefaultWithoutForgettingIt()
    {
        backend.chosen["audioInput"] = "mic.unplugged";
        open();
        QCOMPARE(combo("audioInputCombo")->property("currentText").toString(), QStringLiteral("System default"));
        QCOMPARE(backend.chosen.value("audioInput"), QStringLiteral("mic.unplugged"));
        QVERIFY(backend.changes.isEmpty());
    }

    void theAvailabilityStyleAndMyPictureAreChosenHere()
    {
        preferences.setPresenceStyle("dot");
        preferences.setShowOwnAvatar(false);
        open();
        QObject *style = combo("presenceStyleCombo");
        QObject *mine = combo("ownAvatarCombo");
        QCOMPARE(style->property("currentIndex").toInt(), 0); // Dot in the corner, Teams' and the default, first
        QCOMPARE(mine->property("currentIndex").toInt(), 1);  // Hidden
        QVERIFY(QMetaObject::invokeMethod(style, "activated", Q_ARG(int, 1)));
        QVERIFY(QMetaObject::invokeMethod(mine, "activated", Q_ARG(int, 0)));
        QCOMPARE(preferences.presenceStyle(), QStringLiteral("ring"));
        QVERIFY(preferences.showOwnAvatar());
        // Changed elsewhere, the page follows.
        preferences.setPresenceStyle("dot");
        preferences.setShowOwnAvatar(false);
        QCOMPARE(style->property("currentIndex").toInt(), 0);
        QCOMPARE(mine->property("currentIndex").toInt(), 1);
    }

    void theScrollSpeedIsOmawarpsAndShowsASpeedThePaletteSet()
    {
        auto *scrolling = engine.singletonInstance<Scrolling *>("Omawarp", "Scrolling");
        QVERIFY(scrolling);
        QVERIFY(Scrolling::file().startsWith(themeDir.path())); // the test's folder, never the real one
        scrolling->setSpeed(1);
        open();
        QObject *speed = combo("scrollSpeedCombo");
        QCOMPARE(speed->property("count").toInt(), 7);
        QCOMPARE(speed->property("currentIndex").toInt(), 2); // × 1, as the browsers
        QVERIFY(QMetaObject::invokeMethod(speed, "activated", Q_ARG(int, 4)));
        QCOMPARE(scrolling->speed(), 1.5);
        // "Scroll faster" in the palette: a speed between the presets, shown as itself.
        scrolling->step(1);
        QCOMPARE(scrolling->speed(), 1.88);
        QCOMPARE(speed->property("count").toInt(), 8);
        QCOMPARE(speed->property("currentText").toString(), QStringLiteral("× 1.88"));
        scrolling->setSpeed(1);
        QCOMPARE(speed->property("count").toInt(), 7);
    }

    void theNotificationSoundIsChosenHere()
    {
        open();
        QObject *choice = page->findChild<QObject *>("soundChoice");
        QVERIFY(choice);
        QCOMPARE(choice->property("text").toString(), QStringLiteral("Default"));
        QVERIFY(QMetaObject::invokeMethod(page->findChild<QObject *>("soundNone"), "clicked"));
        QTRY_COMPARE(choice->property("text").toString(), QStringLiteral("None"));
        QCOMPARE(QSettings(Scrolling::file(), QSettings::IniFormat).value("notificationSound").toString(), QStringLiteral("none"));
        QVERIFY(QMetaObject::invokeMethod(page->findChild<QObject *>("soundDefault"), "clicked"));
        QTRY_COMPARE(choice->property("text").toString(), QStringLiteral("Default"));
    }

    void choosingADeviceWritesTheChoice()
    {
        open();
        QObject *microphone = combo("audioInputCombo");
        // A click on the second entry sets the index, then emits activated().
        microphone->setProperty("currentIndex", 1);
        QVERIFY(QMetaObject::invokeMethod(microphone, "activated", Q_ARG(int, 1)));
        QVERIFY(backend.changes.contains("audioInput=mic.usb"));
        microphone->setProperty("currentIndex", 0);
        QVERIFY(QMetaObject::invokeMethod(microphone, "activated", Q_ARG(int, 0)));
        QCOMPARE(backend.chosen.value("audioInput"), QString()); // back to the default
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
    QGuiApplication app(argc, argv);
    SettingsPageTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_settingspage.moc"
