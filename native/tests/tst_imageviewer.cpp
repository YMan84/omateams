// The picture viewer (qml/ImageViewer.qml) in a QML engine with a stand-in backend: it opens over
// the window with the picture fitted, zooms inside its limits, goes back to "fit", and closes.
#include <QGuiApplication>
#include <QImage>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QQuickStyle>
#include <QTemporaryDir>
#include <QtTest>

#include "preferences.h"
#include "theme.h"

class BackendStub : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int mediaRevision MEMBER mediaRevision NOTIFY mediaChanged)
public:
    Q_INVOKABLE void saveImage(const QString &url) { saved << url; }
    // The media cache: a full-resolution view is "downloaded" (fullFile) at the next revision.
    Q_INVOKABLE bool mediaAnimated(const QString &remote) const { return remote.endsWith(".gif"); }
    Q_INVOKABLE QString mediaUrl(const QString &remote)
    {
        asked << remote;
        return remote.contains("/views/imgpsh_fullsize") && mediaRevision > 0 ? fullFile : QString();
    }
    QStringList saved, asked;
    QString fullFile;
    int mediaRevision = 0;
signals:
    void mediaChanged();
};

class ImageViewerTest : public QObject
{
    Q_OBJECT
    QTemporaryDir themeDir;
    Theme theme{themeDir.path()};
    Preferences preferences{themeDir.filePath("settings.ini")};
    QQmlEngine engine;
    BackendStub backend;
    QQuickWindow window;
    QTemporaryDir dir;
    QString imageUrl;
    QString gifUrl = QUrl::fromLocalFile(QStringLiteral(OMATEAMS_TEST_DATA_DIR "/emoji.gif")).toString();
    QObject *viewer = nullptr;
    QQmlComponent *component = nullptr;

    QQuickItem *picture() { QQuickItem *p = viewer->findChild<QQuickItem *>(QStringLiteral("viewerPicture")); Q_ASSERT(p); return p; }
    double zoom() const { return viewer->property("zoom").toDouble(); }

private slots:
    void initTestCase()
    {
        QVERIFY(dir.isValid());
        QImage image(800, 400, QImage::Format_RGB32);
        image.fill(Qt::darkGreen);
        const QString path = dir.filePath(QStringLiteral("picture.png"));
        QVERIFY(image.save(path));
        imageUrl = QUrl::fromLocalFile(path).toString();
        QImage big(2400, 1200, QImage::Format_RGB32);
        big.fill(Qt::darkBlue);
        QVERIFY(big.save(dir.filePath(QStringLiteral("full.png"))));
        backend.fullFile = QUrl::fromLocalFile(dir.filePath(QStringLiteral("full.png"))).toString();
        QQuickStyle::setStyle(QStringLiteral("Basic")); // as the app
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("preferences", &preferences);
        component = new QQmlComponent(&engine, QUrl::fromLocalFile(QStringLiteral(OMATEAMS_QML_DIR "/ImageViewer.qml")));
        QVERIFY2(component->isReady(), qPrintable(component->errorString()));
        window.resize(400, 300);
        window.show();
    }
    void cleanupTestCase() { delete component; }

    void init()
    {
        viewer = component->create();
        QVERIFY(viewer);
        viewer->setParent(&engine);
        viewer->setProperty("parent", QVariant::fromValue(window.contentItem()));
        backend.saved.clear();
        backend.asked.clear();
        backend.mediaRevision = 0;
    }
    void cleanup() { delete viewer; viewer = nullptr; }

    void openFitsThePictureInTheWindowAtFirst()
    {
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, imageUrl), Q_ARG(QVariant, QStringLiteral("https://x/img")));
        QTRY_VERIFY(viewer->property("opened").toBool());
        QCOMPARE(zoom(), 1.0);
        QTRY_COMPARE(picture()->property("status").toInt(), 1); // Image.Ready
        // 800x400 into 400x300: scaled to 400x200, never beyond its own size.
        QTRY_COMPARE(picture()->width(), 400.0);
        QCOMPARE(picture()->height(), 200.0);
        // Its own size counts screen pixels: on a 2x screen (QT_SCALE_FACTOR=2) 800 pixels are 400
        // units, not 800 units stretched to 1600 pixels.
        QCOMPARE(picture()->property("naturalWidth").toDouble() * window.devicePixelRatio(), 800.0);
    }
    void aGifPlaysWithNoFullResolutionLaidOverIt()
    {
        // The media cache found a GIF: it plays in the viewer, at its own size, and no other view is asked for.
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, gifUrl), Q_ARG(QVariant, QStringLiteral("https://media1.giphy.com/media/x/giphy.gif")));
        QTRY_VERIFY(viewer->property("opened").toBool());
        QVERIFY(viewer->property("animated").toBool());
        QQuickItem *movie = viewer->findChild<QQuickItem *>(QStringLiteral("viewerGif"));
        QVERIFY(movie);
        QTRY_COMPARE(picture()->property("status").toInt(), 1); // Image.Ready
        QVERIFY(movie->property("frameCount").toInt() > 1);
        QCOMPARE(movie->property("playing").toBool(), QGuiApplication::applicationState() == Qt::ApplicationActive);
        QVERIFY(backend.asked.isEmpty()); // no imgpsh_fullsize
        // A picture that is not a GIF afterwards: still, as before.
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, imageUrl), Q_ARG(QVariant, QStringLiteral("https://x/img")));
        QVERIFY(!viewer->property("animated").toBool());
    }

    void aTeamsPictureIsReplacedByItsFullResolution()
    {
        // The message's copy ("imgo", at most 800 px) shows first; Teams' full-resolution view is
        // asked for, and laid over it once in; saving takes the full resolution too.
        const QString remote = QStringLiteral("https://us-api.asm.skype.com/v1/objects/0-wus-d1-abc/views/imgo");
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, imageUrl), Q_ARG(QVariant, remote));
        QTRY_COMPARE(picture()->property("status").toInt(), 1);
        QVERIFY(backend.asked.contains(QStringLiteral("https://us-api.asm.skype.com/v1/objects/0-wus-d1-abc/views/imgpsh_fullsize")));
        QQuickItem *full = viewer->findChild<QQuickItem *>(QStringLiteral("viewerFullPicture"));
        QVERIFY(full && !full->isVisible());
        backend.mediaRevision = 1; // downloaded
        emit backend.mediaChanged();
        QTRY_VERIFY(full->isVisible());
        QCOMPARE(full->property("implicitWidth").toInt(), 2400);
        // Still fitted to the window, same shape.
        QTRY_COMPARE(picture()->width(), 400.0);
        QCOMPARE(picture()->height(), 200.0);
        QMetaObject::invokeMethod(viewer, "setZoom", Q_ARG(QVariant, 2.0), Q_ARG(QVariant, 0), Q_ARG(QVariant, 0));
        QTRY_COMPARE(picture()->width(), 800.0); // zoomed: sharp, there are 2400 pixels behind it
        QObject *save = nullptr;
        for (QObject *o : viewer->findChildren<QObject *>())
            if (o->property("glyph").toString() == QLatin1String("save")) save = o;
        QVERIFY(save);
        QMetaObject::invokeMethod(save, "clicked");
        QCOMPARE(backend.saved, QStringList{QStringLiteral("https://us-api.asm.skype.com/v1/objects/0-wus-d1-abc/views/imgpsh_fullsize")});
    }

    void zoomingStaysBetweenFitAndEightTimes()
    {
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, imageUrl), Q_ARG(QVariant, QString()));
        QTRY_VERIFY(viewer->property("opened").toBool());
        QMetaObject::invokeMethod(viewer, "setZoom", Q_ARG(QVariant, 0.2), Q_ARG(QVariant, 0), Q_ARG(QVariant, 0));
        QCOMPARE(zoom(), 1.0);
        QMetaObject::invokeMethod(viewer, "setZoom", Q_ARG(QVariant, 100.0), Q_ARG(QVariant, 0), Q_ARG(QVariant, 0));
        QCOMPARE(zoom(), 8.0);
        QMetaObject::invokeMethod(viewer, "setZoom", Q_ARG(QVariant, 2.0), Q_ARG(QVariant, 200), Q_ARG(QVariant, 150));
        QCOMPARE(zoom(), 2.0);
        QTRY_COMPARE(picture()->width(), 800.0);
    }
    void showingAnotherPictureStartsFitted()
    {
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, imageUrl), Q_ARG(QVariant, QString()));
        QMetaObject::invokeMethod(viewer, "setZoom", Q_ARG(QVariant, 3.0), Q_ARG(QVariant, 0), Q_ARG(QVariant, 0));
        QCOMPARE(zoom(), 3.0);
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, imageUrl), Q_ARG(QVariant, QString()));
        QCOMPARE(zoom(), 1.0);
    }
    void thePlusMinusAndZeroKeysZoom()
    {
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, imageUrl), Q_ARG(QVariant, QString()));
        QTRY_VERIFY(viewer->property("opened").toBool());
        QTest::keyClick(&window, Qt::Key_Plus);
        QVERIFY(zoom() > 1.3);
        QTest::keyClick(&window, Qt::Key_Minus);
        QCOMPARE(zoom(), 1.0);
        QTest::keyClick(&window, Qt::Key_Plus);
        QTest::keyClick(&window, Qt::Key_Plus);
        QTest::keyClick(&window, Qt::Key_0);
        QCOMPARE(zoom(), 1.0);
    }
    void escapeClosesIt()
    {
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, imageUrl), Q_ARG(QVariant, QString()));
        QTRY_VERIFY(viewer->property("opened").toBool());
        QTest::keyClick(&window, Qt::Key_Escape);
        QTRY_VERIFY(!viewer->property("visible").toBool());
    }
};

QTEST_MAIN(ImageViewerTest)
#include "tst_imageviewer.moc"
