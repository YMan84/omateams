// The picture viewer (qml/ImageViewer.qml) in a QML engine with a stand-in backend: it opens over
// the window with the picture fitted, zooms inside its limits, goes back to "fit", and closes.
#include <QGuiApplication>
#include <QStyleHints>
#include <QWheelEvent>
#include <cmath>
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
    // The keys glide to their zoom: wait for the glide to end.
    bool settled() const { return !viewer->property("gliding").toBool(); }

    std::function<void()> stepCheck;
public slots:
    void onZoomStep() { if (stepCheck) stepCheck(); }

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
    void aTouchpadZoomsByHowFarTheFingersMove()
    {
        // A touchpad sends many small steps: each zooms by its distance, not by a mouse notch's 15%.
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, imageUrl), Q_ARG(QVariant, QStringLiteral("https://x/img")));
        QTRY_COMPARE(picture()->property("status").toInt(), 1);
        const QPointF at(200, 150);
        const auto wheel = [&](QPoint pixels, QPoint angle) {
            QWheelEvent event(at, window.mapToGlobal(at), pixels, angle, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QGuiApplication::sendEvent(&window, &event);
        };
        for (int i = 0; i < 10; ++i) wheel(QPoint(0, 2), QPoint(0, 2)); // 20 px of finger travel
        const double notch = QGuiApplication::styleHints()->wheelScrollLines() * theme.textSize() * 1.6 / 2; // half a list notch
        QVERIFY2(qAbs(zoom() - std::pow(1.15, 20 / notch)) < 0.01, qPrintable(QString::number(zoom())));
        QVERIFY(zoom() < 1.15); // less than one mouse notch; each step used to be 15%
        // A mouse wheel's notch is still 15%.
        viewer->setProperty("zoom", 1.0);
        wheel(QPoint(), QPoint(0, 120));
        QVERIFY(qAbs(zoom() - 1.15) < 0.001);
    }

    void zoomingKeepsThePictureInPlaceWithNoBounce()
    {
        // The view goes straight to its new place, inside its bounds: placed outside them, the
        // Flickable returned with an animation, and the picture bounced to a corner and back.
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, imageUrl), Q_ARG(QVariant, QStringLiteral("https://x/img")));
        QTRY_COMPARE(picture()->property("status").toInt(), 1);
        QTRY_COMPARE(picture()->width(), 400.0);
        QQuickItem *flick = viewer->findChild<QQuickItem *>(QStringLiteral("viewerFlick"));
        QVERIFY(flick);
        const auto inBounds = [&] {
            const double x = flick->property("contentX").toDouble(), y = flick->property("contentY").toDouble();
            const double maxX = qMax(0.0, flick->property("contentWidth").toDouble() - flick->width());
            const double maxY = qMax(0.0, flick->property("contentHeight").toDouble() - flick->height());
            return x >= -0.01 && y >= -0.01 && x <= maxX + 0.01 && y <= maxY + 0.01;
        };
        const auto centerOfView = [&] { // the picture's point under the middle of the view, as a fraction of it
            const QPointF p = picture()->mapFromItem(flick, QPointF(flick->width() / 2, flick->height() / 2));
            return QPointF(p.x() / picture()->width(), p.y() / picture()->height());
        };
        // 400x200 in 400x300, then 1.4 times: wider than the view, still shorter than it.
        QTest::keyClick(&window, Qt::Key_Plus);
        QTRY_VERIFY(settled());
        QVERIFY(inBounds()); // with no animation to come back from
        QCOMPARE(flick->property("moving").toBool(), false);
        QVERIFY(qAbs(centerOfView().x() - 0.5) < 0.01 && qAbs(centerOfView().y() - 0.5) < 0.01);
        QTest::keyClick(&window, Qt::Key_Plus); // taller than the view too
        QTRY_VERIFY(settled());
        QVERIFY(inBounds());
        QVERIFY(qAbs(centerOfView().x() - 0.5) < 0.01 && qAbs(centerOfView().y() - 0.5) < 0.01);
        // Zooming at a point keeps that point of the picture under it.
        const QPointF at(100, 100);
        const QPointF before = picture()->mapFromItem(flick, at);
        const double fx = before.x() / picture()->width(), fy = before.y() / picture()->height();
        QVERIFY(QMetaObject::invokeMethod(viewer, "setZoom", Q_ARG(QVariant, zoom() * 1.3), Q_ARG(QVariant, at.x()), Q_ARG(QVariant, at.y())));
        const QPointF after = picture()->mapFromItem(flick, at);
        QVERIFY(qAbs(after.x() / picture()->width() - fx) < 0.01 && qAbs(after.y() / picture()->height() - fy) < 0.01);
        QVERIFY(inBounds());
        // Back out to fit: centered again, at once.
        QTest::keyClick(&window, Qt::Key_Minus);
        QTest::keyClick(&window, Qt::Key_Minus);
        QTest::keyClick(&window, Qt::Key_Minus);
        QTRY_VERIFY(settled());
        QVERIFY(inBounds());
        QCOMPARE(flick->property("contentX").toDouble(), 0.0);
        QCOMPARE(flick->property("contentY").toDouble(), 0.0);
    }

    void aClickOutsideThePictureClosesItZoomedInToo()
    {
        // Zoomed in, the view can be dragged and took every press: a click beside the picture did not close it.
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, imageUrl), Q_ARG(QVariant, QStringLiteral("https://x/img")));
        QTRY_VERIFY(viewer->property("opened").toBool());
        QTRY_COMPARE(picture()->width(), 400.0);
        QTest::keyClick(&window, Qt::Key_Plus); // 560x280 in 400x300: a band above and below
        QTRY_VERIFY(settled());
        QVERIFY(zoom() > 1.0);
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, QPoint(200, 150)); // on the picture: stays
        QTest::qWait(400); // past the double-click interval
        QVERIFY(viewer->property("opened").toBool());
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, QPoint(200, 4)); // the band above it
        QTRY_VERIFY(!viewer->property("opened").toBool());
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
        QTRY_VERIFY(settled());
        QVERIFY(qAbs(zoom() - 1.4) < 0.001);
        QTest::keyClick(&window, Qt::Key_Minus);
        QTRY_VERIFY(settled());
        QCOMPARE(zoom(), 1.0);
        // Two quick presses: the second goes on from where the first was heading.
        QTest::keyClick(&window, Qt::Key_Plus);
        QTest::keyClick(&window, Qt::Key_Plus);
        QTRY_VERIFY(settled());
        QVERIFY(qAbs(zoom() - 1.96) < 0.001);
        QTest::keyClick(&window, Qt::Key_0);
        QTRY_VERIFY(settled());
        QCOMPARE(zoom(), 1.0);
    }

    void theKeysGlideToTheirZoomKeepingTheMiddleInPlace()
    {
        // Not a jump: the zoom passes through the values between, and every step keeps the
        // picture's middle under the view's middle, inside the bounds.
        QMetaObject::invokeMethod(viewer, "show", Q_ARG(QVariant, imageUrl), Q_ARG(QVariant, QString()));
        QTRY_COMPARE(picture()->width(), 400.0);
        QQuickItem *flick = viewer->findChild<QQuickItem *>(QStringLiteral("viewerFlick"));
        QList<double> steps;
        bool kept = true;
        // After each glide step (the viewer's own handler, connected first, has placed the view).
        auto watch = connect(viewer, SIGNAL(glideZoomChanged()), this, SLOT(onZoomStep()));
        Q_UNUSED(watch);
        stepCheck = [&] {
            steps << zoom();
            const QPointF p = picture()->mapFromItem(flick, QPointF(flick->width() / 2, flick->height() / 2));
            if (qAbs(p.x() / picture()->width() - 0.5) > 0.01 || qAbs(p.y() / picture()->height() - 0.5) > 0.01) kept = false;
        };
        QTest::keyClick(&window, Qt::Key_Plus);
        QTest::keyClick(&window, Qt::Key_Plus);
        QTRY_VERIFY(settled());
        disconnect(viewer, SIGNAL(glideZoomChanged()), this, SLOT(onZoomStep()));
        stepCheck = nullptr;
        QVERIFY2(steps.size() >= 3, qPrintable(QString::number(steps.size())));
        QVERIFY(std::any_of(steps.cbegin(), steps.cend(), [](double z) { return z > 1.05 && z < 1.9; }));
        QVERIFY(kept);
        // The wheel stops a glide and zooms at once.
        QTest::keyClick(&window, Qt::Key_Minus);
        const QPointF at(200, 150);
        QWheelEvent event(at, window.mapToGlobal(at), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        const double before = zoom();
        QGuiApplication::sendEvent(&window, &event);
        QVERIFY(settled());
        QVERIFY(qAbs(zoom() - qMin(8.0, before * 1.15)) < 0.001);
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
