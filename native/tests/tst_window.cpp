// The whole window (qml/Main.qml) with a stand-in backend (data/FakeBackend.qml) holding the app's
// real list models, filled with made-up chats: it starts without a single QML warning, shows the
// chat list, a chat, a channel thread and the dialogs, folds to one column on a narrow window, and
// recolors itself when the Omarchy theme changes. With OMATEAMS_TEST_SCREENSHOTS=<folder> it saves
// pictures of the window on a dark and a light theme there, to look at.
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStyleHints>
#include <QWheelEvent>
#include <QSortFilterProxyModel>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QtTest>

#include "omawarptest.h"
#include "markdownhighlighter.h"
#include "emojicatalog.h"
#include "backend.h"
#include "chatparser.h"
#include "models.h"
#include "preferences.h"
#include "notificationsound.h"
#include "scrolling.h"
#include "theme.h"

namespace {
// Tokyo Night and Catppuccin Latte, two of Omarchy's themes: one dark, one light.
const QByteArray kDark = "accent = \"#7aa2f7\"\nbackground = \"#1a1b26\"\nforeground = \"#a9b1d6\"\nselection = \"#292e42\"\n"
                         "red = \"#f7768e\"\ngreen = \"#9ece6a\"\nyellow = \"#e0af68\"\nblue = \"#7aa2f7\"\nmagenta = \"#ad8ee6\"\n";
const QByteArray kLight = "accent = \"#1e66f5\"\nbackground = \"#eff1f5\"\nforeground = \"#4c4f69\"\nselection = \"#ccd0da\"\n"
                          "red = \"#d20f39\"\ngreen = \"#40a02b\"\nyellow = \"#df8e1d\"\nblue = \"#1e66f5\"\nmagenta = \"#8839ef\"\n";

void writeColors(const QString &dir, const QByteArray &colors)
{
    QDir(dir).mkpath("theme");
    QFile file(dir + "/theme/colors.toml");
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(colors);
}

qint64 minutesAgo(int minutes) { return QDateTime::currentMSecsSinceEpoch() - qint64(minutes) * 60000; }

ConversationItem chat(const QString &id, const QString &title, const QString &preview, int minutes, bool unread, const QString &peer = {},
                      bool pinned = false, bool muted = false)
{
    ConversationItem c;
    c.id = id;
    c.title = title;
    c.preview = preview;
    c.lastActivity = minutesAgo(minutes);
    c.unread = unread;
    c.peerMri = peer;
    c.pinned = pinned;
    c.muted = muted;
    return c;
}

MessageItem message(const QString &id, const QString &from, const QString &fromId, const QString &text, int minutes, bool mine = false)
{
    MessageItem m;
    m.id = id;
    m.from = from;
    m.fromId = fromId;
    m.content = text;
    m.richText = text.toHtmlEscaped();
    m.timestamp = minutesAgo(minutes);
    m.mine = mine;
    return m;
}
}

// Runs `fire` when the signal it is connected to comes (FakeBackend's signals are QML ones, named by string).
class Hook : public QObject
{
    Q_OBJECT
public:
    std::function<void()> fire;
public slots:
    void run() { if (fire) fire(); }
};

class WindowTest : public QObject
{
    Q_OBJECT
    QTemporaryDir themeDir;
    QTemporaryDir files;
    Theme *theme = nullptr;
    Preferences *preferences = nullptr;
    QQmlApplicationEngine *engine = nullptr; // the view's
    QObject *backend = nullptr;
    QObject *desktop = nullptr;
    QQuickWindow *window = nullptr; // the view's

    ConversationModel conversations;
    QSortFilterProxyModel filtered;
    ChannelModel channels;
    CalendarModel calendar;
    ActivityModel activity;
    MessageModel messages;
    MessageModel thread;
    MessageModel chatHits;
    EmojiCatalog *emojis = nullptr;
    // The window, loaded the way omawarp's test helpers load an app's, with the engine's warnings
    // collected: every step must end with none. Declared after the models, so it goes before them.
    std::unique_ptr<OmawarpTest::TestWindow> view;

    // A named item of the window; a missing one fails the test and gives a stand-in, never a crash.
    QQuickItem *item(const QString &name) { return view->item(name); }
    bool shown(const QString &name) const { return view->shown(name); }
    void call(const char *function, const QVariant &a = {}, const QVariant &b = {})
    {
        if (b.isValid()) QVERIFY(QMetaObject::invokeMethod(window, function, Q_ARG(QVariant, a), Q_ARG(QVariant, b)));
        else if (a.isValid()) QVERIFY(QMetaObject::invokeMethod(window, function, Q_ARG(QVariant, a)));
        else QVERIFY(QMetaObject::invokeMethod(window, function));
    }
    void selectChat(const QString &id, const QString &title)
    {
        QVERIFY(QMetaObject::invokeMethod(backend, "selectConversation", Q_ARG(QVariant, id), Q_ARG(QVariant, title)));
        // Backend loads a chat's rows afresh when it opens it, which puts the view at the newest; the
        // made-up rows here were set before the list was ever shown, when it could only guess their
        // heights, so they are set again the same way.
        messages.setItems(QVector<MessageItem>(messages.items()));
        call("openChat");
    }
    void screenshot(const QString &name)
    {
        OmawarpTest::saveShot(window, "OMATEAMS_TEST_SCREENSHOTS", name);
    }

    // Every entry read, as a new list (a model reset).
    Q_SLOT void rebuildActivity()
    {
        QVector<ActivityItem> items = activity.items();
        for (auto &it : items) it.read = true;
        activity.setItems(items);
    }

    void fillModels()
    {
        conversations.setItems({
            chat("19:falcon@thread.v2", "Project Falcon", "Grace: The build is green again", 3, true, {}, true),
            chat("19:ada@unq.gbl.spaces", "Ada Lovelace", "The engine might compose elaborate pieces of music", 12, true, "8:orgid:ada"),
            chat("19:grace@unq.gbl.spaces", "Grace Hopper", "You: See you at the review", 55, false, "8:orgid:grace"),
            chat("19:design@thread.v2", "Design review", "Alan: Slides are in the channel", 60 * 5, false, {}, false, true),
            chat("19:alan@unq.gbl.spaces", "Alan Turing", "Thanks!", 60 * 30, false, "8:orgid:alan"),
            chat("19:linus@unq.gbl.spaces", "Linus Torvalds", "Talk is cheap. Show me the code.", 60 * 50, true, "8:orgid:linus"),
            // A channel chosen to show among the chats.
            ChatParser::channelAsChat(ChannelItem{"19:releases@thread.tacv2", "Releases", "t1", "Engineering", "g1", false, true, minutesAgo(1)},
                          "Grace: 2.0 is out"),
        });
        filtered.setSourceModel(&conversations);

        ChannelItem general{"19:general@thread.tacv2", "General", "t1", "Engineering", "g1", true, true, minutesAgo(5)};
        ChannelItem releases{"19:releases@thread.tacv2", "Releases", "t1", "Engineering", "g1", false, false, minutesAgo(90)};
        ChannelItem lunch{"19:lunch@thread.tacv2", "Lunch", "t2", "Office", "g2", false, false, minutesAgo(200)};
        channels.setItems({general, releases, lunch});

        CalendarEvent standup;
        standup.id = "e1";
        standup.subject = "Stand-up";
        standup.start = QDateTime::currentDateTime().addSecs(1800);
        standup.end = standup.start.addSecs(900);
        standup.chatId = "19:meeting@thread.v2";
        standup.showAs = "Busy";
        standup.joinUrl = "https://teams.microsoft.com/l/meetup-join/x";
        standup.online = true;
        calendar.setItems({standup});

        ActivityItem mention;
        mention.id = "a1";
        mention.type = "mention";
        mention.who = "Grace Hopper";
        mention.whoMri = "8:orgid:grace";
        mention.text = "mentioned you";
        mention.preview = "@Sam can you look at the release notes?";
        mention.where = "Engineering › Releases";
        mention.threadId = "19:releases@thread.tacv2";
        mention.timestamp = minutesAgo(20);
        activity.setItems({mention});

        // Newest first.
        // Message ids are their times: the read horizons below are compared with them.
        MessageItem seen = message(QString::number(minutesAgo(2)), "Sam Example", "8:orgid:self", "Sounds good, I'll send the notes after lunch.", 2, true);
        seen.seenCount = 2;
        seen.seenTotal = 3;
        MessageItem link = message("m5", "Grace Hopper", "8:orgid:grace", "The build is green again: https://ci.example.com/runs/42", 3);
        link.richText = "The build is green again: <a href=\"https://ci.example.com/runs/42\">https://ci.example.com/runs/42</a>";
        link.reactions = {QVariantMap{{"key", "like"}, {"emoji", "👍"}, {"count", 2}, {"mine", true}, {"names", "You, Ada"}},
                          QVariantMap{{"key", "heart"}, {"emoji", "❤️"}, {"count", 1}, {"mine", false}, {"names", "Alan"}},
                          QVariantMap{{"key", "turkey"}, {"emoji", "🦃"}, {"count", 3}, {"mine", false}, {"names", "Ada, Alan, Grace"}},
                          QVariantMap{{"key", "cool-dodge;0-eus"}, {"emoji", ":cool-dodge:"}, {"count", 1}, {"mine", false}, {"names", "Alan"}}};
        MessageItem picture = message("m4", "Ada Lovelace", "8:orgid:ada", "Here is the diagram :kazu:", 8);
        picture.richText = "Here is the diagram <!--emoji:kazu;0-eus-d1-ab-->:kazu:<!--/emoji-->";
        picture.images = {"https://example.com/diagram.png"};
        // A reply, quoting an earlier message.
        MessageItem quoted = message("m3r", "Grace Hopper", "8:orgid:grace", "hahahha, you pushed straight to the live instance?", 14);
        quoted.quoteFrom = "Alan Turing";
        quoted.quoteText = "dang, first code push and it worked";
        quoted.quoteTime = minutesAgo(16);
        MessageItem file = message("m3", "Alan Turing", "8:orgid:alan", "", 15);
        file.files = {QVariantMap{{"name", "Release notes 2.0.docx"}, {"type", "docx"}, {"url", "https://example.com/notes"}, {"shareUrl", "x"}}};
        MessageItem mention2 = message("m2", "Grace Hopper", "8:orgid:grace", "@Sam can you look at the release notes?", 20);
        mention2.mentionsMe = true;
        mention2.edited = true;
        mention2.images = {"https://media1.giphy.com/media/x/giphy.gif"}; // a GIF, as Giphy sends them
        MessageItem gone = message("m1", "Ada Lovelace", "8:orgid:ada", "This message was deleted.", 40);
        gone.deleted = true;
        messages.setItems({seen, link, picture, quoted, file, mention2, gone});
        // Two of the three others have read up to now: "Seen by 2 of 3" under my newest message.
        messages.setReadHorizons({QDateTime::currentMSecsSinceEpoch(), QDateTime::currentMSecsSinceEpoch(), minutesAgo(60)});

        MessageItem reply = message("r2", "Grace Hopper", "8:orgid:grace", "Shipped it.", 1);
        MessageItem post = message("r1", "Alan Turing", "8:orgid:alan", "Version 2.0 goes out today.", 30);
        post.replyCount = 1;
        thread.setItems({reply, post});
    }

private slots:
    void initTestCase()
    {
        // omawarp's settings (the scroll speed, the notification sound) in a folder of the test's own.
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(files.filePath("config")));
        qmlRegisterUncreatableType<Backend>("OmaTeams", 1, 0, "Backend", QStringLiteral("Provided by the application"));
        qmlRegisterType<MarkdownHighlighter>("OmaTeams", 1, 0, "MarkdownHighlighter");
        writeColors(themeDir.path(), kDark);
        theme = new Theme(themeDir.path(), this);
        theme->setRadius(8);

        // A picture for the made-up messages.
        QImage image(640, 360, QImage::Format_RGB32);
        image.fill(QColor("#3b4261"));
        QPainter(&image).fillRect(80, 60, 480, 240, QColor("#7aa2f7"));
        const QString picture = files.filePath("diagram.png");
        QVERIFY(image.save(picture));

        fillModels();
        view = std::make_unique<OmawarpTest::TestWindow>(); // sets the Basic style, as the app
        engine = &view->engine();
        QQmlComponent fake(engine, QUrl::fromLocalFile(QStringLiteral(OMATEAMS_TEST_DATA_DIR "/FakeBackend.qml")));
        backend = fake.create();
        QVERIFY2(backend, qPrintable(fake.errorString()));
        backend->setParent(this);
        backend->setProperty("conversations", QVariant::fromValue<QObject *>(&conversations));
        backend->setProperty("filteredConversations", QVariant::fromValue<QObject *>(&filtered));
        backend->setProperty("channels", QVariant::fromValue<QObject *>(&channels));
        backend->setProperty("calendar", QVariant::fromValue<QObject *>(&calendar));
        backend->setProperty("activity", QVariant::fromValue<QObject *>(&activity));
        backend->setProperty("messages", QVariant::fromValue<QObject *>(&messages));
        backend->setProperty("chatHits", QVariant::fromValue<QObject *>(&chatHits));
        backend->setProperty("thread", QVariant::fromValue<QObject *>(&thread));
        backend->setProperty("pictureFile", QUrl::fromLocalFile(picture).toString());
        backend->setProperty("animatedFile", QUrl::fromLocalFile(QStringLiteral(OMATEAMS_TEST_DATA_DIR "/emoji.gif")).toString());

        QQmlComponent desktopComponent(engine);
        desktopComponent.setData("import QtQuick\nQtObject { property bool startAtLogin: false }", QUrl());
        desktop = desktopComponent.create();
        QVERIFY(desktop);
        desktop->setParent(this);

        engine->rootContext()->setContextProperty("backend", backend);
        engine->rootContext()->setContextProperty("desktop", desktop);
        engine->rootContext()->setContextProperty("theme", theme);
        preferences = new Preferences(files.filePath("settings.ini"), this);
        // The tests below look at the rings and my picture beside my messages; Teams' dot and hidden
        // (the defaults) have tests of their own that set them.
        preferences->setPresenceStyle("ring");
        preferences->setShowOwnAvatar(true);
        engine->rootContext()->setContextProperty("preferences", preferences);
        emojis = new EmojiCatalog(files.filePath("settings.ini"), {}, this);
        engine->rootContext()->setContextProperty("emojis", emojis);
        // Main.qml shows itself as it loads, at its starting size; the size here comes after, as the
        // compositor's would.
        QVERIFY(view->load(QUrl::fromLocalFile(QStringLiteral(OMATEAMS_QML_DIR "/Main.qml"))));
        window = view->window();
        window->resize(1300, 820);
        // The interface shows once the scene has the new size (Main.qml's awaitSize).
        QTRY_COMPARE(window->contentItem()->size(), QSizeF(1300, 820));
        QTRY_VERIFY(window->property("sized").toBool());
    }

    void cleanup()
    {
        // Every step must leave the log clean: a warning is a failure.
        QVERIFY2(view->warnings().isEmpty(), qPrintable(view->warnings().text()));
    }

    void everyQmlFileIsInTheAppsResources()
    {
        // These tests load the QML from the source folder; the app loads it from qml.qrc. A file
        // missing there passes every test here and leaves the app unable to open its window.
        QFile qrc(QStringLiteral(OMATEAMS_QML_DIR "/qml.qrc"));
        QVERIFY(qrc.open(QIODevice::ReadOnly));
        const QString listed = QString::fromUtf8(qrc.readAll());
        const QStringList files = QDir(QStringLiteral(OMATEAMS_QML_DIR)).entryList({"*.qml", "*.js", "*.png"}, QDir::Files);
        QVERIFY(!files.isEmpty());
        for (const QString &file : files)
            QVERIFY2(listed.contains(QStringLiteral("<file>%1</file>").arg(file)), qPrintable(file + " is not in qml/qml.qrc"));
    }

    void theChatListShowsTheChatsWithNothingOpen()
    {
        QQuickItem *list = item("chatList");
        QTRY_COMPARE(list->property("count").toInt(), 7);
        QVERIFY(shown("conversations"));
        // The chat column says to pick a chat until one is chosen.
        QVERIFY(shown("chat"));
        QVERIFY(!shown("messageList"));
        screenshot("dark-list");
    }

    void theSidebarsAvatarsShowAvailabilityAsARing()
    {
        // In the left column a person's availability is a ring around the picture in its color
        // (no dot); a chat without one (a group, a channel) keeps the same size, without a ring.
        call("selectTab", QStringLiteral("chats"));
        QQuickItem *list = item("chatList");
        QList<QQuickItem *> avatars;
        const std::function<void(QQuickItem *)> walk = [&](QQuickItem *parent) {
            for (QQuickItem *child : parent->childItems()) {
                if (child->objectName() == QLatin1String("sidebarAvatar") && child->isVisible()) avatars << child;
                walk(child);
            }
        };
        QTRY_VERIFY((avatars.clear(), walk(list), avatars.size() >= 5));
        int rings = 0;
        for (QQuickItem *a : avatars) {
            QQuickItem *ring = nullptr, *dot = nullptr, *initials = nullptr;
            for (QQuickItem *c : a->childItems()) {
                if (c->objectName() == QLatin1String("presenceRing")) ring = c;
                if (c->objectName() == QLatin1String("presenceDot")) dot = c;
                if (c->objectName() == QLatin1String("initials")) initials = c;
            }
            QVERIFY(ring && dot && initials);
            QVERIFY(!dot->isVisible());
            QVERIFY(initials->width() < a->width() - 4); // inset inside the ring's room, ring or not
            if (ring->isVisible()) {
                ++rings;
                QCOMPARE(ring->width(), a->width());
            }
        }
        QVERIFY(rings >= 3); // Ada, Grace, Alan, Linus have an availability; the groups none
        screenshot("sidebar-presence-rings");
    }

    void aMessagesAvatarShowsAvailabilityAsARing()
    {
        // In a chat too: Grace (busy) has a ring around her picture, no dot.
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QQuickItem *list = item("messageList");
        QQuickItem *ring = nullptr, *dot = nullptr;
        const std::function<void(QQuickItem *)> walk = [&](QQuickItem *parent) {
            for (QQuickItem *child : parent->childItems()) {
                if (child->objectName() == QLatin1String("messageAvatar") && child->isVisible() && child->property("name").toString() == "Grace Hopper")
                    for (QQuickItem *c : child->childItems()) {
                        if (c->objectName() == QLatin1String("presenceRing")) ring = c;
                        if (c->objectName() == QLatin1String("presenceDot")) dot = c;
                    }
                walk(child);
            }
        };
        QTRY_VERIFY((walk(list), ring != nullptr));
        QVERIFY(ring->isVisible());
        QVERIFY(dot && !dot->isVisible());
        // My messages have my picture too, at their right, as far in from the edge as others' at the left.
        QQuickItem *mine = nullptr;
        QVERIFY(QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, mine), Q_ARG(int, 0)));
        QVERIFY(mine && mine->property("mine").toBool());
        QQuickItem *myAvatar = nullptr;
        for (QQuickItem *c : mine->childItems())
            if (c->objectName() == QLatin1String("messageAvatar")) myAvatar = c;
        QVERIFY(myAvatar && myAvatar->isVisible());
        QCOMPARE(myAvatar->property("name").toString(), QStringLiteral("Sam Example"));
        QQuickItem *bubble = nullptr;
        for (QQuickItem *c : mine->childItems())
            if (c->objectName() == QLatin1String("bubble")) bubble = c;
        QVERIFY(bubble);
        QVERIFY(myAvatar->x() >= bubble->x() + bubble->width());
        QCOMPARE(mine->width() - (myAvatar->x() + myAvatar->width()), ring->parentItem()->x()); // the same gutter both sides
        screenshot("chat-presence-rings");
    }

    void availabilityCanBeTeamsDotInsteadOfARing()
    {
        // Settings: "Dot in the corner". Every avatar follows at once: the sidebar's and the messages'.
        call("selectTab", QStringLiteral("chats"));
        preferences->setPresenceStyle("dot");
        selectChat("19:falcon@thread.v2", "Project Falcon");
        const auto avatarsIn = [](QQuickItem *root, const QString &name) {
            QList<QQuickItem *> found;
            std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
                if (i->objectName() == name && i->isVisible()) found << i;
                for (QQuickItem *c : i->childItems()) walk(c);
            };
            walk(root);
            return found;
        };
        int dots = 0, checks = 0;
        for (const char *name : {"sidebarAvatar", "messageAvatar"}) {
            const QList<QQuickItem *> avatars = avatarsIn(window->contentItem(), name);
            QVERIFY(!avatars.isEmpty());
            for (QQuickItem *a : avatars) {
                QCOMPARE(a->property("presenceStyle").toString(), QStringLiteral("dot"));
                for (QQuickItem *c : a->childItems()) {
                    if (c->objectName() == QLatin1String("presenceRing")) QVERIFY(!c->isVisible());
                    if (c->objectName() == QLatin1String("presenceDot") && c->isVisible()) {
                        ++dots;
                        // Teams' size: the color about 31% of the avatar inside a thin edge, in the corner.
                        QQuickItem *fill = c->findChild<QQuickItem *>("presenceDotColor");
                        QVERIFY(fill);
                        const double color = fill->width();
                        // Its symbol, as Teams: a check for the available, none for the busy.
                        QQuickItem *symbol = fill->findChild<QQuickItem *>("presenceSymbol");
                        QVERIFY(symbol);
                        const QString presence = a->property("presence").toString();
                        QCOMPARE(symbol->isVisible(), !Theme::presenceSymbol(presence).isEmpty());
                        if (presence == QLatin1String("Available")) ++checks;
                        QVERIFY2(qAbs(color / a->width() - 0.31) < 0.04, qPrintable(QString::number(color / a->width())));
                        QCOMPARE(c->x() + c->width(), a->width());
                        QCOMPARE(c->y() + c->height(), a->height());
                    }
                    if (c->objectName() == QLatin1String("initials")) QCOMPARE(c->width(), a->width()); // no ring's room
                }
            }
        }
        QVERIFY(dots >= 3);
        QVERIFY(checks >= 1);
        screenshot("dark-presence-dots");
        preferences->setPresenceStyle("ring");
    }

    void theDotsSymbolSitsInItsMiddle()
    {
        // The symbol sits in the middle of the dot, as in Teams: drawn from the font, the check came
        // out to one side. Measured on a big avatar, where a pixel of rounding does not count.
        preferences->setPresenceStyle("dot");
        for (const char *mri : {"8:orgid:ada", "8:orgid:linus"}) { // the check and the bar (a clock's hands start at its middle)
            QQmlComponent component(engine);
            component.setData(QByteArray("import QtQuick\nimport Omawarp\nimport \"file://" OMATEAMS_QML_DIR "\"\n"
                                         "Rectangle { width: 240; height: 240; z: 100; color: \"black\"\n"
                                         "  PresenceAvatar { x: 20; y: 20; width: 200; height: 200; name: \"Test\"; mri: \"") + mri + "\" } }",
                              QUrl());
            auto *box = qobject_cast<QQuickItem *>(component.create(engine->rootContext()));
            QVERIFY2(box, qPrintable(component.errorString()));
            box->setParentItem(window->contentItem());
            QQuickItem *fill = nullptr, *symbol = nullptr;
            std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
                if (i->objectName() == QLatin1String("presenceDotColor")) fill = i;
                if (i->objectName() == QLatin1String("presenceSymbol")) symbol = i;
                for (QQuickItem *c : i->childItems()) walk(c);
            };
            walk(box);
            QVERIFY(fill && symbol && symbol->isVisible());
            QTest::qWait(100);
            const QImage shot = window->grabWindow();
            const qreal dpr = qreal(shot.width()) / window->width();
            const QRectF r = fill->mapRectToScene(QRectF(0, 0, fill->width(), fill->height()));
            const QPointF c = r.center() * dpr;
            const double radius = r.width() / 2 * dpr;
            const QColor background = fill->property("color").value<QColor>();
            double minX = 1e9, maxX = -1e9, minY = 1e9, maxY = -1e9;
            for (int y = int(c.y() - radius); y <= int(c.y() + radius); ++y)
                for (int x = int(c.x() - radius); x <= int(c.x() + radius); ++x) {
                    if (QLineF(c, QPointF(x + 0.5, y + 0.5)).length() > radius * 0.85) continue; // inside the disc
                    const QColor p = shot.pixelColor(x, y);
                    if (qAbs(p.red() - background.red()) + qAbs(p.green() - background.green()) + qAbs(p.blue() - background.blue()) < 150) continue;
                    minX = qMin(minX, double(x)); maxX = qMax(maxX, double(x));
                    minY = qMin(minY, double(y)); maxY = qMax(maxY, double(y));
                }
            QVERIFY(maxX > minX);
            const QPointF ink((minX + maxX + 1) / 2, (minY + maxY + 1) / 2);
            const QPointF off = (ink - c) / dpr;
            // Within 3% of the dot (2 px of its 73): Teams' symbol sits in the middle.
            QVERIFY2(qAbs(off.x()) <= r.width() * 0.03 && qAbs(off.y()) <= r.width() * 0.03,
                     qPrintable(QStringLiteral("%1: the symbol is %2,%3 px from the middle of a %4 px dot")
                                    .arg(symbol->property("name").toString()).arg(off.x()).arg(off.y()).arg(r.width())));
            delete box;
        }
        preferences->setPresenceStyle("ring");
    }

    void myPictureCanBeHiddenAndMyBubblesTakeItsPlace()
    {
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QQuickItem *list = item("messageList");
        QQuickItem *mine = nullptr;
        QTRY_VERIFY(QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, mine), Q_ARG(int, 0)) && mine);
        QVERIFY(mine->property("mine").toBool());
        QQuickItem *avatar = nullptr, *bubble = nullptr;
        for (QQuickItem *c : mine->childItems()) {
            if (c->objectName() == QLatin1String("messageAvatar")) avatar = c;
            if (c->objectName() == QLatin1String("bubble")) bubble = c;
        }
        QVERIFY(avatar && bubble);
        const double gutter = mine->width() - (avatar->x() + avatar->width());
        preferences->setShowOwnAvatar(false);
        QTRY_VERIFY(!avatar->isVisible());
        QCOMPARE(mine->width() - (bubble->x() + bubble->width()), gutter); // where the picture's edge was
        // Others keep theirs.
        QQuickItem *other = nullptr;
        QVERIFY(QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, other), Q_ARG(int, 1)) && other);
        QVERIFY(!other->property("mine").toBool());
        for (QQuickItem *c : other->childItems())
            if (c->objectName() == QLatin1String("messageAvatar")) QVERIFY(c->isVisible());
        screenshot("dark-chat-without-my-picture");
        preferences->setShowOwnAvatar(true);
        QTRY_VERIFY(avatar->isVisible());
    }

    void openingAChatShowsItsMessages()
    {
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QTRY_VERIFY(shown("messageList"));
        QTRY_COMPARE(item("messageList")->property("count").toInt(), 7);
        screenshot("dark-chat");
    }

    void aWheelNotchScrollsLinesTimesTheSpeedAndStopsAtTheEnd()
    {
        // A long list with the window's WheelScroll, over the window.
        QQmlComponent component(engine);
        component.setData("import QtQuick\nimport Omawarp\n"
                          "ListView { id: v; width: 300; height: 200; z: 100; model: 200; delegate: Item { width: 300; height: 20 }\n"
                          "  WheelScroll { view: v; lineHeight: 10 } }", QUrl());
        auto *list = qobject_cast<QQuickItem *>(component.create(engine->rootContext()));
        QVERIFY2(list, qPrintable(component.errorString()));
        list->setParentItem(window->contentItem());
        engine->singletonInstance<Scrolling *>("Omawarp", "Scrolling")->setSpeed(1);
        const auto wheel = [&](int notches) {
            const QPointF at(150, 100);
            QWheelEvent event(at, window->mapToGlobal(at), QPoint(), QPoint(0, 120 * notches), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(window, &event);
        };
        const double lines = QGuiApplication::styleHints()->wheelScrollLines();
        wheel(-1); // down one notch
        QCOMPARE(list->property("contentY").toDouble(), lines * 10); // a notch is its lines
        wheel(-1000); // far past the end: it stops there
        QCOMPARE(list->property("contentY").toDouble(), 200 * 20 - 200.0);
        wheel(1000);
        QCOMPARE(list->property("contentY").toDouble(), 0.0);
        delete list;
    }

    void anOrganizationsEmojiStandsStillInTheTextAndPlaysInItsReaction()
    {
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QTRY_VERIFY(shown("messageList"));
        const auto rowAt = [&](int index) {
            QQuickItem *row = nullptr;
            QMetaObject::invokeMethod(item("messageList"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, index));
            return row;
        };
        const auto animatedIn = [](QQuickItem *root) {
            QList<QQuickItem *> found;
            std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
                if (QString::fromLatin1(i->metaObject()->className()).startsWith(QLatin1String("QQuickAnimatedImage"))) found << i;
                for (QQuickItem *c : i->childItems()) walk(c);
            };
            walk(root);
            return found;
        };
        // Ada's message ends with :kazu: (row 2: newest first): its GIF is a picture in the text
        // itself, standing still on its first frame, and nothing animates in that message.
        QQuickItem *row = rowAt(2);
        QVERIFY(row);
        QQuickItem *body = nullptr;
        for (QQuickItem *b : row->findChildren<QQuickItem *>("messageBody")) if (b->isVisible()) body = b;
        QVERIFY(body);
        QTRY_VERIFY(body->property("text").toString().contains(QStringLiteral("emoji.gif\" width=")));
        QVERIFY(animatedIn(row).isEmpty());
        // Grace's message has the organization's :cool-dodge: among its reactions (row 1): it plays
        // while the window is in front, and stops in the background.
        row = rowAt(1);
        QVERIFY(row);
        QList<QQuickItem *> playing;
        QTRY_VERIFY(!(playing = animatedIn(row)).isEmpty());
        QQuickItem *chipEmoji = playing.first();
        window->setProperty("animate", true);
        QTRY_VERIFY(chipEmoji->property("playing").toBool());
        window->setProperty("animate", false);
        QVERIFY(!chipEmoji->property("playing").toBool());
        window->setProperty("animate", true);
        screenshot("dark-inline-emoji");
    }

    void aDoubleClickOnAMessageLikesIt()
    {
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QTRY_VERIFY(shown("messageList"));
        backend->setProperty("calls", QVariantList());
        // On the text of Ada's picture message (row 2: newest first), where a double click also selects a word.
        QQuickItem *row = nullptr;
        QVERIFY(QMetaObject::invokeMethod(item("messageList"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 2)));
        QVERIFY(row);
        QQuickItem *body = nullptr;
        for (QQuickItem *i : row->findChildren<QQuickItem *>("messageBody")) if (i->isVisible()) body = i;
        QVERIFY(body);
        const QPoint at = body->mapToScene(QPointF(10, body->height() / 2)).toPoint();
        QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, at);
        QTRY_COMPARE(backend->property("calls").toStringList().filter("react:").value(0), QStringLiteral("react:m4:like"));
        QTest::qWait(100);
        QCOMPARE(backend->property("calls").toStringList().filter("react:").size(), 1); // once, not liked and unliked
        // Grace's link message: my 👍 is already there, so a double click leaves it.
        backend->setProperty("calls", QVariantList());
        QVERIFY(QMetaObject::invokeMethod(item("messageList"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 1)));
        QVERIFY(QMetaObject::invokeMethod(row, "like"));
        QVERIFY(backend->property("calls").toStringList().filter("react:").isEmpty());
    }

    void theEmojiPickerOpensAtTheReactButtonAndFindsWhatIsTyped()
    {
        // React: the picker opens beside the button, its search focused; typed words find Teams'
        // emoji and Enter reacts with the first. The quick row is the learned one (👍 ❤️ 😆 😮 to
        // start), and the message box's emoji button puts the pick in the text.
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QTRY_VERIFY(shown("messageList"));
        backend->setProperty("calls", QVariantList());
        QQuickItem *row = nullptr;
        QVERIFY(QMetaObject::invokeMethod(item("messageList"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 2)));
        QVERIFY(row);
        QTest::mouseMove(window, row->mapToScene(QPointF(row->width() / 3, row->height() / 2)).toPoint());
        QQuickItem *react = nullptr;
        QTRY_VERIFY([&] {
            for (QQuickItem *b : row->findChildren<QQuickItem *>("reactButton")) if (b->isVisible()) react = b;
            return react != nullptr;
        }());
        const QPointF button = react->mapToScene(QPointF(react->width() / 2, react->height() / 2));
        emojis->setCustomEmoji({{"zzorgmoji;0-wus-d1-zz", "zzorgmoji", 1}}); // the organization's, from the chat service
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, button.toPoint());
        QTRY_VERIFY(shown("emojiSearch"));
        QQuickItem *search = item("emojiSearch");
        QTRY_VERIFY(search->hasActiveFocus());
        // Opened as one small row: the quick reactions, the search to their right; no grid until
        // something is typed.
        QVERIFY(!shown("emojiGrid"));
        QQuickItem *quickRowItem = item("emojiQuick");
        const QRectF quickRect(quickRowItem->mapToScene(QPointF(0, 0)), QSizeF(quickRowItem->width(), quickRowItem->height()));
        const QRectF searchRect(search->mapToScene(QPointF(0, 0)), QSizeF(search->width(), search->height()));
        QVERIFY(searchRect.left() >= quickRect.right());
        QVERIFY(qAbs(searchRect.center().y() - quickRect.center().y()) < 4);

        // To the button's right (Ada's message), its row level with the button.
        QVERIFY2(searchRect.left() > button.x() && quickRect.left() >= react->mapToScene(QPointF(react->width(), 0)).x(),
                 qPrintable(QString("row at %1, button right edge %2").arg(quickRect.left()).arg(react->mapToScene(QPointF(react->width(), 0)).x())));
        QVERIFY2(qAbs(quickRect.center().y() - button.y()) < 4, qPrintable(QString("row middle %1, button middle %2").arg(quickRect.center().y()).arg(button.y())));
        // Near the button: the picker's nearest corner within a few rows of it.
        QQuickItem *quickRow = item("emojiQuick");
        const QRectF picker = QRectF(quickRow->mapToScene(QPointF(0, 0)), search->mapToScene(QPointF(search->width(), search->height())));
        const qreal dx = qMax(0.0, qMax(picker.left() - button.x(), button.x() - picker.right()));
        const qreal dy = qMax(0.0, qMax(picker.top() - button.y(), button.y() - picker.bottom()));
        QVERIFY2(dx < 60 && dy < 60, qPrintable(QString("picker %1,%2 %3x%4, button %5,%6").arg(picker.x()).arg(picker.y())
                                                       .arg(picker.width()).arg(picker.height()).arg(button.x()).arg(button.y())));
        int quickShown = 0;
        for (QQuickItem *c : item("emojiQuick")->childItems()) quickShown += c->isVisible() && c->width() > 0;
        QCOMPARE(quickShown, 5);
        // The search is an empty box as wide as a quick reaction: no word in it.
        QVERIFY(search->property("placeholderText").toString().isEmpty());
        QQuickItem *firstQuick = nullptr;
        for (QQuickItem *c : item("emojiQuick")->childItems()) if (!firstQuick && c->isVisible() && c->width() > 0) firstQuick = c;
        QVERIFY(firstQuick);
        QCOMPARE(search->width(), firstQuick->width());
        QVariantList quick = emojis->quick();
        QStringList quickKeys;
        for (const auto &q : quick) quickKeys << q.toMap().value("key").toString();
        QCOMPARE(quickKeys, (QStringList{"like", "heart", "laugh", "surprised", "sad"}));
        screenshot("emoji-picker");
        for (const char c : QByteArray("fire")) QTest::keyClick(window, c);
        QTRY_COMPARE(emojis->query(), QStringLiteral("fire"));
        QTRY_VERIFY(shown("emojiGrid"));
        // The matches fill rows of eight inside the picker.
        QVERIFY(emojis->count() > 8);
        QTRY_VERIFY(item("emojiGrid")->width() >= search->mapToScene(QPointF(search->width(), 0)).x() - quickRowItem->mapToScene(QPointF(0, 0)).x() - 1);
        // Grown upward, the matches on top: the row stays level with the button.
        QTRY_VERIFY(qAbs(quickRowItem->mapToScene(QPointF(0, quickRowItem->height() / 2)).y() - button.y()) < 4);
        QVERIFY(item("emojiGrid")->mapToScene(QPointF(0, 0)).y() < button.y());
        screenshot("emoji-picker-search");
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(backend->property("calls").toStringList().filter("react:").value(0), QStringLiteral("react:m4:fire"));
        QTRY_VERIFY(!shown("emojiSearch"));
        QCOMPARE(emojis->query(), QString());

        // The message box: the pick goes into the text at the cursor.
        QQuickItem *emojiButton = item("composerEmojiButton");
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, emojiButton->mapToScene(QPointF(emojiButton->width() / 2, emojiButton->height() / 2)).toPoint());
        QTRY_VERIFY(shown("emojiSearch") && item("emojiSearch")->hasActiveFocus());
        // The organization's emoji are for reactions only: not offered here.
        QVERIFY(!emojis->withCustom());
        for (const char c : QByteArray("zzorgmoji")) QTest::keyClick(window, c);
        QTRY_COMPARE(emojis->query(), QStringLiteral("zzorgmoji"));
        QCOMPARE(emojis->count(), 0);
        item("emojiSearch")->setProperty("text", "");
        for (const char c : QByteArray("party popper")) QTest::keyClick(window, c);
        QTRY_VERIFY(emojis->count() > 0);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(item("composerInput")->property("text").toString().contains(QStringLiteral("🎉")));
        QTRY_VERIFY(!shown("emojiSearch"));
        item("composerInput")->setProperty("text", "");
        QTest::keyClick(window, Qt::Key_Escape);

        // My own message (its buttons at the bubble's start): to the button's right all the same.
        QQuickItem *mine = nullptr;
        QVERIFY(QMetaObject::invokeMethod(item("messageList"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, mine), Q_ARG(int, 0)));
        QVERIFY(mine && mine->property("mine").toBool());
        QTest::mouseMove(window, mine->mapToScene(QPointF(mine->width() * 0.8, mine->height() / 2)).toPoint());
        QQuickItem *myReact = nullptr;
        QTRY_VERIFY([&] {
            for (QQuickItem *b : mine->findChildren<QQuickItem *>("reactButton")) if (b->isVisible()) myReact = b;
            return myReact != nullptr;
        }());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, myReact->mapToScene(QPointF(myReact->width() / 2, myReact->height() / 2)).toPoint());
        QTRY_VERIFY(shown("emojiSearch"));
        QTRY_VERIFY(item("emojiQuick")->mapToScene(QPointF(0, 0)).x() >= myReact->mapToScene(QPointF(myReact->width(), 0)).x());
        screenshot("emoji-picker-own-message");
        // For a reaction the organization's emoji are found, drawn as their picture.
        QVERIFY(emojis->withCustom());
        for (const char c : QByteArray("zzorg")) QTest::keyClick(window, c);
        QTRY_COMPARE(emojis->count(), 1);
        QCOMPARE(emojis->at(0).value("key").toString(), QStringLiteral("zzorgmoji;0-wus-d1-zz"));
        // (Delegates are in the list's visual tree, not among its QObject children.)
        const std::function<bool(QQuickItem *)> pictureShown = [&](QQuickItem *i) {
            if (i->objectName() == QLatin1String("customEmojiPicture") && i->isVisible()) return true;
            for (QQuickItem *c : i->childItems()) if (pictureShown(c)) return true;
            return false;
        };
        QTRY_VERIFY(pictureShown(item("emojiGrid")));
        screenshot("emoji-picker-organization");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!shown("emojiSearch"));
    }

    void theMessageBoxFloatsOverTheBottomOfTheChat()
    {
        // A card in from the chat's edges (in line with the bubbles), its placeholder naming the chat.
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QQuickItem *card = item("composerCard");
        QQuickItem *chat = item("chat");
        QTRY_VERIFY(card->isVisible() && card->height() > 0);
        const QRectF c(card->mapToItem(chat, QPointF(0, 0)), card->size());
        QVERIFY2(chat->height() - c.bottom() >= 10, qPrintable(QString("%1 px from the bottom").arg(chat->height() - c.bottom())));
        QVERIFY(c.left() >= 40 && chat->width() - c.right() >= 10);
        QCOMPARE(item("composerInput")->property("placeholderText").toString(), QStringLiteral("Message in Project Falcon"));
        // One person: "Message Ada Lovelace".
        const QVariant members = backend->property("currentMembers");
        backend->setProperty("currentMembers", QVariantList{QVariantMap{{"name", "Ada Lovelace"}, {"mri", "8:orgid:ada"}}});
        selectChat("19:ada@unq.gbl.spaces", "Ada Lovelace");
        QTRY_COMPARE(item("composerInput")->property("placeholderText").toString(), QStringLiteral("Message Ada Lovelace"));
        backend->setProperty("currentMembers", members);
        // A code block being written, colored as it will be sent.
        item("composerInput")->setProperty("text", "see https://ci.example.com/runs/42 and `make`\n```bash\nansible-playbook site.yml\n```");
        // The box grew: the newest message is still in full view above it.
        QQuickItem *list = item("messageList");
        QQuickItem *newest = nullptr;
        QTRY_VERIFY(QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, newest), Q_ARG(int, 0)) && newest);
        QTRY_VERIFY2(newest->mapToItem(list, QPointF(0, newest->height())).y() <= list->height() + 1,
                     qPrintable(QString("newest ends at %1 of %2").arg(newest->mapToItem(list, QPointF(0, newest->height())).y()).arg(list->height())));
        screenshot("message-box-code");
        item("composerInput")->setProperty("text", "");
    }

    void aMenuEntryShowsTheStateItStandsFor()
    {
        // A tick follows what it stands for (my status, a setting), never the click: Qt's checkable
        // entries tick themselves on a click and stop following, so several statuses stayed ticked.
        QQmlComponent component(engine);
        component.setData("import QtQuick\nimport Omawarp\nimport \"file://" OMATEAMS_QML_DIR "\"\n"
                          "MenuEntry { property string presence: \"Busy\"; marked: presence === \"Away\"; onTriggered: {} }", QUrl());
        QObject *entry = component.create(engine->rootContext());
        QVERIFY2(entry, qPrintable(component.errorString()));
        QVERIFY(!entry->property("marked").toBool());
        QVERIFY(QMetaObject::invokeMethod(entry, "click"));
        QVERIFY(!entry->property("marked").toBool()); // clicked, but the status did not change
        entry->setProperty("presence", "Away");
        QVERIFY(entry->property("marked").toBool());  // the status changed: ticked
        entry->setProperty("presence", "Busy");
        QVERIFY(!entry->property("marked").toBool());
        delete entry;
    }

    void keepFullHistoryIsInTheMenuOfEveryChat()
    {
        // A one-to-one chat: its More menu has only "Keep full history" (adding people, renaming and
        // leaving are for group chats).
        const QVariant members = backend->property("currentMembers");
        backend->setProperty("currentMembers", QVariantList{QVariantMap{{"name", "Ada Lovelace"}, {"mri", "8:orgid:ada"}}});
        selectChat("19:falcon@thread.v2", "Ada Lovelace");
        QTRY_VERIFY(shown("chatMoreButton"));
        QQuickItem *button = item("chatMoreButton");
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, button->mapToScene(QPointF(button->width() / 2, button->height() / 2)).toPoint());
        QTRY_VERIFY(shown("keepFullHistory"));
        QQuickItem *entry = item("keepFullHistory");
        QVERIFY(!entry->property("marked").toBool());
        QTRY_VERIFY(entry->height() > 0);
        // Clicked as a menu entry is (a mouse click could land while the menu still opens).
        QVERIFY(QMetaObject::invokeMethod(entry, "click"));
        QTRY_VERIFY(backend->property("calls").toStringList().contains("keepFullHistory:true"));
        QVERIFY(entry->property("marked").toBool());
        // How far it has got shows under the chat's title.
        QCOMPARE(item("chatHeader")->property("subtitle").toString(), QStringLiteral("Keeping full history: back to 3 March 2024"));
        screenshot("keep-full-history");
        QVERIFY(QMetaObject::invokeMethod(backend, "setKeepFullHistory", Q_ARG(QVariant, false)));
        QCOMPARE(item("chatHeader")->property("subtitle").toString(), QString());
        backend->setProperty("currentMembers", members);
    }

    void askAgentRunsTheCommandOnTheChatWhenOneIsSet()
    {
        // Hidden with no agent command (the default); shown once one is set (agent-command-setting).
        selectChat("19:falcon@thread.v2", "Ada Lovelace");
        QTRY_VERIFY(shown("chatMoreButton"));
        QVERIFY(!shown("askAgentButton"));
        preferences->setAgentCommand("~/Scripts/bash/omateams-agent.sh");
        QTRY_VERIFY(shown("askAgentButton"));
        QQuickItem *button = item("askAgentButton");
        const QPoint middle = button->mapToScene(QPointF(button->width() / 2, button->height() / 2)).toPoint();
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, middle);
        QTRY_VERIFY(backend->property("calls").toStringList().contains("askAgent:~/Scripts/bash/omateams-agent.sh"));
        screenshot("ask-agent");
        // A command that could not run says so under the chat's title.
        backend->setProperty("agentError", "The agent command could not be started: /nowhere");
        // Clicked as a button is: a second mouse click on the same spot can be taken for a double click.
        QVERIFY(QMetaObject::invokeMethod(button, "click"));
        QTRY_COMPARE(item("chatHeader")->property("subtitle").toString(), QStringLiteral("The agent command could not be started: /nowhere"));
        backend->setProperty("agentError", "");
        preferences->setAgentCommand("");
        QTRY_VERIFY(!shown("askAgentButton"));
    }

    void aCallThatIsOverCanBeDismissedFromTheCallBar()
    {
        // A failed call's reason stays in the call bar until closed (an ordinary end goes by
        // itself after 5 seconds, nativecall.cpp); during a call there is no close button.
        backend->setProperty("nativeCallActive", true);
        backend->setProperty("nativeCallState", "In a call");
        QTRY_VERIFY(!shown("dismissCallState"));
        backend->setProperty("nativeCallActive", false);
        backend->setProperty("nativeCallState", "Call failed (Not found)");
        QTRY_VERIFY(shown("dismissCallState"));
        QQuickItem *button = item("dismissCallState");
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, button->mapToScene(QPointF(button->width() / 2, button->height() / 2)).toPoint());
        QTRY_VERIFY(backend->property("calls").toStringList().contains("dismissCallState"));
        QCOMPARE(backend->property("nativeCallState").toString(), QString());
        QTRY_VERIFY(!shown("dismissCallState")); // the bar is gone with its line
    }

    void ctrlFShowsTheChatsMatchesFromTheWholeDatabase()
    {
        // The hits come from the database (Backend::runChatSearch), not from the messages loaded:
        // the count is of every match, the list the newest of them. Each hit's chip shows it in the
        // chat (Backend::jumpToMessage): the search closes, the message is outlined, and a button
        // leads back to the newest messages.
        selectChat("19:releases@thread.tacv2", "Releases");
        MessageItem post = message("m5", "Grace Hopper", "8:orgid:grace", "Redeployed the cluster", 60 * 24 * 400);
        post.rootId = "m5";
        post.replyCount = 3;
        MessageItem reply = message("r9", "Alan Turing", "8:orgid:alan", "deploy is done", 60 * 24 * 700);
        reply.rootId = "p0";
        chatHits.setItems({post, reply});
        backend->setProperty("chatHitCount", 742);
        backend->setProperty("calls", QVariantList());
        call("openChat");
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        backend->setProperty("chatFilter", "deploy");
        QTRY_COMPARE(item("messageList")->property("count").toInt(), 2);
        QCOMPARE(item("chatHitCount")->property("text").toString(), QStringLiteral("742 found, newest 2 shown"));
        // Not everything is in the database yet: one click keeps the full history.
        QTRY_VERIFY(shown("searchKeepFullHistory"));
        backend->setProperty("fullHistoryComplete", true);
        QTRY_VERIFY(!shown("searchKeepFullHistory"));

        // (Delegates are in the list's visual tree, not among its QObject children.)
        const std::function<QQuickItem *(QQuickItem *, const QString &, const char *)> find = [&](QQuickItem *parent, const QString &messageId,
                                                                                               const char *name) -> QQuickItem * {
            for (QQuickItem *child : parent->childItems()) {
                const bool bubble = child->property("id").toString() == messageId && child->property("highlighted").isValid();
                if (bubble && !*name) return child;
                if (*name && child->objectName() == QLatin1String(name) && child->isVisible() && child->parentItem()
                    && child->parentItem()->property("id").toString() == messageId)
                    return child;
                if (QQuickItem *found = find(child, messageId, name)) return found;
            }
            return nullptr;
        };
        QQuickItem *chip = nullptr;
        QTRY_VERIFY((chip = find(item("messageList"), "r9", "replyChip")));
        QCOMPARE(chip->findChildren<QQuickItem *>().size() > 0, true);
        screenshot("chat-search-history");
        QTRY_VERIFY((chip = find(item("messageList"), "m5", "replyChip")));
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, chip->mapToScene(QPointF(chip->width() / 2, chip->height() / 2)).toPoint());
        QTRY_VERIFY(backend->property("calls").toStringList().contains("jump:m5"));
        QTRY_VERIFY(!shown("chatHitCount"));                         // the search closed
        QTRY_VERIFY(find(item("messageList"), "m5", "") && find(item("messageList"), "m5", "")->property("highlighted").toBool());
        // It glows softly in the accent, with no hard border, and comes up twice to draw the eye: it
        // fades in, dims and comes back once, and fades out by itself, while the message is still marked.
        QQuickItem *glow = nullptr;
        QTRY_VERIFY((glow = find(item("messageList"), "m5", "jumpGlow")));
        QCOMPARE(find(item("messageList"), "m5", "bubble")->property("border").value<QObject *>()->property("width").toReal(), 0.0);
        QQuickItem *marked = find(item("messageList"), "m5", "");
        int brights = 0;
        bool bright = false;
        bool markedAtEnd = false;
        QElapsedTimer watch;
        watch.start();
        while (watch.elapsed() < 3200) {
            const qreal opacity = glow->opacity();
            if (opacity > 0.95 && !bright) { bright = true; ++brights; }
            else if (opacity < 0.5 && bright) bright = false;
            if (brights > 0 && opacity == 0.0) { markedAtEnd = marked->property("highlighted").toBool(); break; }
            QTest::qWait(10);
        }
        QCOMPARE(brights, 2);           // up, and back up after the dip
        QCOMPARE(glow->opacity(), 0.0); // then gone
        QVERIFY(markedAtEnd);           // by itself, before the mark ended
        QTRY_VERIFY(shown("jumpToNewest"));
        screenshot("jumped-to-message");
        QQuickItem *back = item("jumpToNewest");
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, back->mapToScene(QPointF(back->width() / 2, back->height() / 2)).toPoint());
        QTRY_VERIFY(backend->property("calls").toStringList().contains("jumpToNewest"));
        QTRY_VERIFY(!shown("jumpToNewest"));
        backend->setProperty("fullHistoryComplete", false);
        chatHits.setItems({});
    }

    void showInThreadScrollsTheThreadToTheReply()
    {
        // A reply found by Ctrl+F: "Show in thread" opens the thread beside its post and scrolls the
        // thread to that reply, outlined, even when it starts far out of view.
        selectChat("19:releases@thread.tacv2", "Releases");
        const QVector<MessageItem> saved = thread.items();
        QVector<MessageItem> long_;
        for (int i = 40; i >= 1; --i)
            long_ << message(QString("r%1").arg(i), "Alan Turing", "8:orgid:alan", QString("reply %1 about the ldap password").arg(i), 100 - i);
        MessageItem post = message("m5", "Grace Hopper", "8:orgid:grace", "LDAP is down?", 200);
        long_ << post;
        thread.setItems(long_);
        MessageItem hit = long_[30]; // "r10": old, far up the thread
        hit.rootId = "m5";
        chatHits.setItems({hit});
        backend->setProperty("chatHitCount", 1);
        backend->setProperty("calls", QVariantList());
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        backend->setProperty("chatFilter", "ldap");
        const std::function<QQuickItem *(QQuickItem *, const QString &, const char *)> find = [&](QQuickItem *parent, const QString &messageId,
                                                                                               const char *name) -> QQuickItem * {
            for (QQuickItem *child : parent->childItems()) {
                if (!*name && child->property("id").toString() == messageId && child->property("highlighted").isValid()) return child;
                if (*name && child->objectName() == QLatin1String(name) && child->isVisible() && child->parentItem()
                    && child->parentItem()->property("id").toString() == messageId)
                    return child;
                if (QQuickItem *found = find(child, messageId, name)) return found;
            }
            return nullptr;
        };
        QQuickItem *chip = nullptr;
        QTRY_VERIFY((chip = find(item("messageList"), hit.id, "replyChip")));
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, chip->mapToScene(QPointF(chip->width() / 2, chip->height() / 2)).toPoint());
        QTRY_VERIFY(backend->property("calls").toStringList().contains("jump:" + hit.id));
        QTRY_VERIFY(shown("thread"));
        QQuickItem *list = item("threadList");
        QQuickItem *reply = nullptr;
        QTRY_VERIFY((reply = find(list, hit.id, "")) && reply->property("highlighted").toBool());
        // In view: its middle inside the thread list.
        QTRY_VERIFY([&] {
            const QPointF middle = reply->mapToItem(list, QPointF(reply->width() / 2, reply->height() / 2));
            return middle.y() > 0 && middle.y() < list->height();
        }());
        screenshot("show-in-thread");
        call("closeThread");
        QTRY_VERIFY(!shown("thread"));
        thread.setItems(saved);
        chatHits.setItems({});
        backend->setProperty("awayFromNewest", false);
    }

    void aQuoteLooksAsInTeams()
    {
        // "> …" (Teams' <blockquote>): a framed box with a bar, drawn as a table, not just indented.
        selectChat("19:falcon@thread.v2", "Project Falcon");
        MessageItem quoted = message("q1", "Sean Daigneault", "8:orgid:sean", "bunch of other things hid it from me.. not sure what you mean", 5);
        quoted.richText = "<blockquote>bunch of other things hid it from me..</blockquote><p>not sure what you mean by that, busy day with a bunch of meetings?</p>";
        chatHits.setItems({quoted});
        backend->setProperty("chatFilter", "bunch");
        const std::function<QQuickItem *(QQuickItem *)> body = [&](QQuickItem *parent) -> QQuickItem * {
            for (QQuickItem *child : parent->childItems()) {
                if (child->objectName() == QLatin1String("messageBody")) return child;
                if (QQuickItem *found = body(child)) return found;
            }
            return nullptr;
        };
        QQuickItem *text = nullptr;
        QTRY_VERIFY((text = body(item("messageList"))));
        QVERIFY(text->property("text").toString().contains("<table"));
        QVERIFY(!text->property("text").toString().contains("blockquote"));
        screenshot("quote");
        backend->setProperty("chatFilter", "");
        chatHits.setItems({});
    }

    void aLongCodeLineWrapsInsideItsBubble()
    {
        // Terminal output comes as <pre>: its long lines (and a run of 300 asterisks with no space)
        // wrap inside the bubble instead of running out of it.
        selectChat("19:falcon@thread.v2", "Project Falcon");
        MessageItem code = message("c1", "Sean Daigneault", "8:orgid:sean", "PLAY [all]", 5);
        code.richText = "<pre>PLAY [all] " + QString(300, '*') + "\nfatal: [prod-tt-devwkst-171.example.local]: UNREACHABLE! => "
                        "{\"changed\": false, \"msg\": \"Failed to connect to the host via ssh\"}</pre>";
        chatHits.setItems({code});
        backend->setProperty("chatFilter", "PLAY");
        const std::function<QQuickItem *(QQuickItem *)> body = [&](QQuickItem *parent) -> QQuickItem * {
            for (QQuickItem *child : parent->childItems()) {
                if (child->objectName() == QLatin1String("messageBody")) return child;
                if (QQuickItem *found = body(child)) return found;
            }
            return nullptr;
        };
        QQuickItem *text = nullptr;
        QTRY_VERIFY((text = body(item("messageList"))));
        QTRY_VERIFY(text->width() > 0);
        QVERIFY2(text->property("contentWidth").toReal() <= text->width() + 1,
                 qPrintable(QString("text %1 wide in %2").arg(text->property("contentWidth").toReal()).arg(text->width())));
        QVERIFY(text->property("lineCount").toInt() > 4); // wrapped, not two endless lines
        screenshot("long-code-line");
        backend->setProperty("chatFilter", "");
        chatHits.setItems({});
    }

    void aChannelThreadOpensBesideTheChat()
    {
        selectChat("19:general@thread.tacv2", "Engineering › General");
        QVERIFY(QMetaObject::invokeMethod(backend, "openThread", Q_ARG(QVariant, "m5")));
        call("openThread");
        QTRY_VERIFY(shown("thread"));
        QVERIFY(shown("chat"));
        screenshot("dark-thread");

        // Dragging the line between chat and thread 80 px to the left widens the thread, and the
        // width is kept: after closing and opening the thread again it comes back as dragged.
        QQuickItem *thread = item("thread");
        QQuickItem *handle = item("threadHandle");
        QTRY_VERIFY(thread->width() > 0 && handle->x() > 0); // laid out
        const qreal before = thread->width();
        const QPoint grab = handle->mapToScene(QPointF(0, handle->height() / 2)).toPoint();
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, grab);
        for (int dx = 10; dx <= 80; dx += 10) QTest::mouseMove(window, grab - QPoint(dx, 0));
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, grab - QPoint(80, 0));
        QTRY_COMPARE(thread->width(), before + 80);
        QCOMPARE(preferences->threadWidth(), int(before + 80));
        call("closeThread");
        QTRY_VERIFY(!shown("thread"));
        QVERIFY(QMetaObject::invokeMethod(backend, "openThread", Q_ARG(QVariant, "m5")));
        call("openThread");
        QTRY_VERIFY(shown("thread"));
        QTRY_COMPARE(thread->width(), before + 80);
        preferences->setThreadWidth(0);
        QTRY_COMPARE(thread->width(), before);
        call("closeThread");
        QTRY_VERIFY(!shown("thread"));
    }

    void replyInAThreadQuotesIntoTheThreadsOwnBox()
    {
        // With the chat and a thread side by side, each box has its own quote: Reply on a thread's
        // message quotes it above the thread's box only, and the chat's Reply above the chat's only.
        selectChat("19:general@thread.tacv2", "Engineering › General");
        QVERIFY(QMetaObject::invokeMethod(backend, "openThread", Q_ARG(QVariant, "m5")));
        call("openThread");
        QTRY_VERIFY(shown("thread"));
        QVERIFY(shown("chat"));
        backend->setProperty("calls", QVariantList());
        const auto reply = [this](const char *list, int index) {
            QQuickItem *row = nullptr;
            QVERIFY(QMetaObject::invokeMethod(item(list), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, index)));
            QVERIFY(row);
            QObject *entry = row->findChild<QObject *>("replyEntry");
            QVERIFY(entry);
            QVERIFY(QMetaObject::invokeMethod(entry, "click"));
        };
        const auto calls = [this] { return backend->property("calls").toStringList(); };

        reply("threadList", 0); // Grace's "Shipped it." (newest first)
        QTRY_VERIFY(shown("threadQuoteBanner"));
        QCOMPARE(calls(), QStringList({"threadQuote:r2"}));
        QVERIFY(!shown("quoteBanner"));
        screenshot("dark-thread-quote");

        reply("messageList", 1); // Grace's "The build is green again"
        QTRY_VERIFY(shown("quoteBanner"));
        QCOMPARE(calls().filter("uote:"), QStringList({"threadQuote:r2", "quote:m5"}));
        QVERIFY(shown("threadQuoteBanner"));

        // Another thread drops the thread's quote; the chat keeps its own until another chat.
        QVERIFY(QMetaObject::invokeMethod(backend, "openThread", Q_ARG(QVariant, "m4")));
        QTRY_VERIFY(!item("threadQuoteBanner")->isVisible());
        QVERIFY(shown("quoteBanner"));
        reply("threadList", 0);
        QTRY_VERIFY(shown("threadQuoteBanner"));
        call("closeThread");
        QTRY_VERIFY(!shown("thread"));
        QCOMPARE(backend->property("threadQuoteWho").toString(), QString());
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QTRY_VERIFY(!item("quoteBanner")->isVisible());
        QCOMPARE(backend->property("quoteWho").toString(), QString());
    }

    void theOpenConversationAndThreadComeBackAfterARestart()
    {
        // What is open is kept as it changes.
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QTRY_COMPARE(preferences->lastConversation(), QStringLiteral("19:falcon@thread.v2"));
        selectChat("19:general@thread.tacv2", "Engineering › General");
        QVERIFY(QMetaObject::invokeMethod(backend, "openThread", Q_ARG(QVariant, "m5")));
        call("openThread");
        QTRY_COMPARE(preferences->lastThread(), QStringLiteral("m5"));
        call("closeThread");
        QTRY_VERIFY(preferences->lastThread().isEmpty());

        // At start-up (restoreLastOpen, which Main calls once it is up) they open again.
        selectChat("19:falcon@thread.v2", "Project Falcon"); // something else open meanwhile
        preferences->setLastConversation("19:general@thread.tacv2");
        preferences->setLastThread("m5");
        backend->setProperty("calls", QVariantList());
        call("restoreLastOpen");
        const QStringList calls = backend->property("calls").toStringList();
        QVERIFY2(calls.contains("select:19:general@thread.tacv2") && calls.contains("thread:m5"), qPrintable(calls.join(", ")));
        QTRY_VERIFY(shown("thread"));
        call("closeThread");
        QTRY_VERIFY(!shown("thread"));

        // A conversation no longer known (left, hidden) is not reopened.
        preferences->setLastConversation("19:gone@thread.v2");
        backend->setProperty("calls", QVariantList());
        call("restoreLastOpen");
        QVERIFY(backend->property("calls").toStringList().filter("select:").isEmpty());
    }

    void aNarrowWindowShowsOneColumnAtATime()
    {
        window->resize(420, 760);
        QTRY_VERIFY(!shown("conversations"));
        QVERIFY(shown("chat")); // a chat is open
        window->setProperty("depth", 0);
        QTRY_VERIFY(shown("conversations"));
        QVERIFY(!shown("chat"));
        window->resize(1300, 820);
        QTRY_VERIFY(shown("chat"));
        window->setProperty("depth", 1);
    }

    void theDialogsOpenAndClose()
    {
        call("editMessage", "m6", "Sounds good");
        QTest::qWait(50);
        screenshot("dark-edit-dialog");
        QTest::keyClick(window, Qt::Key_Escape);
        call("confirmDelete", "m6");
        QTest::qWait(50);
        QTest::keyClick(window, Qt::Key_Escape);
        call("newChat");
        QTest::qWait(50);
        QTest::keyClick(window, Qt::Key_Escape);
        call("showPerson", "8:orgid:ada");
        QTest::qWait(50);
        // The person card's picture has the availability ring too (every avatar has, since 2026-12-01).
        {
            QQuickItem *ring = nullptr;
            for (QQuickItem *r : window->findChildren<QQuickItem *>("presenceRing"))
                if (r->isVisible() && r->width() >= theme->avatarSize() * 2 - 1) ring = r;
            QVERIFY(ring);
        }
        screenshot("dark-person");
        QTest::keyClick(window, Qt::Key_Escape);
        call("newMeeting");
        QTest::qWait(50);
        QTest::keyClick(window, Qt::Key_Escape);
        call("showSettings");
        QTest::qWait(50);
        screenshot("dark-settings");
        QTest::keyClick(window, Qt::Key_Escape);
        call("showImage", backend->property("pictureFile"), "https://example.com/diagram.png");
        QTest::qWait(50);
        QTest::keyClick(window, Qt::Key_Escape);
    }

    void theSettingsStayInsideTheirDialogWithASoundFileChosen()
    {
        // With a file chosen, the sound row shows the file and both None and Default: every row still
        // fits inside the dialog (the grid once ran past its frame, before omawarp's SoundSetting could
        // put its buttons under the choice).
        const QString sound = files.filePath("universfield-new-notification-09-352705-125763.mp3");
        OmawarpTest::writeFile(sound, "not really a sound");
        auto *choice = engine->singletonInstance<NotificationSound *>("Omawarp", "NotificationSound");
        QVERIFY(choice);
        QVERIFY(choice->choose(QUrl::fromLocalFile(sound)));
        call("showSettings");
        QObject *dialog = window->findChild<QObject *>("settingsDialog");
        QVERIFY(dialog);
        QTRY_VERIFY(dialog->property("opened").toBool());
        // The dialog's content, inside its padding.
        auto *content = dialog->property("contentItem").value<QQuickItem *>();
        QVERIFY(content);
        const qreal right = content->mapToScene(QPointF(content->width(), 0)).x() + 0.5;
        QTRY_VERIFY(item("soundSetting")->width() > 0);
        QTest::qWait(200); // the rows laid out for the chosen file
        for (const char *name : {"soundSetting", "audioInputCombo", "scrollSpeedCombo", "ownAvatarCombo"}) {
            QQuickItem *row = item(name);
            const qreal end = row->mapToScene(QPointF(row->width(), 0)).x();
            QVERIFY2(end <= right, qPrintable(QStringLiteral("%1 ends at %2, past the dialog's edge at %3").arg(name).arg(end).arg(right)));
        }
        screenshot("settings-sound-file");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!dialog->property("visible").toBool());
        choice->useDefault();
    }

    void aThemeChangeLeavesTheWindowsSizeAlone()
    {
        // Hyprland sizes the window (a tile); the answer about its rounding, which comes after the
        // window opens, and every theme switch must not put the starting size back.
        window->resize(1500, 900);
        QTRY_COMPARE(window->width(), 1500);
        theme->setRadius(3);
        writeColors(themeDir.path(), kDark + "orange = \"#ff9e64\"\n");
        QTest::qWait(400); // the theme's file watch waits 80 ms before reading
        QCOMPARE(window->width(), 1500);
        QCOMPARE(window->height(), 900);
        theme->setRadius(8);
        window->resize(1300, 820);
    }

    void aThemeSwitchRecolorsTheWindowAtOnce()
    {
        QCOMPARE(window->color(), QColor("#1a1b26"));
        const QColor darkAvatar = item("initials")->property("color").value<QColor>();
        writeColors(themeDir.path(), kLight);
        QTRY_COMPARE_WITH_TIMEOUT(window->color(), QColor("#eff1f5"), 5000);
        // Colors worked out by the theme's functions (a name's color) follow too, not only its properties.
        QVERIFY(item("initials")->property("color").value<QColor>() != darkAvatar);
        selectChat("19:falcon@thread.v2", "Project Falcon");
        screenshot("light-chat");
        screenshot("light-presence-rings");
        QVERIFY(QMetaObject::invokeMethod(backend, "setQuote", Q_ARG(QVariant, "m5")));
        screenshot("light-quote");
        QVERIFY(QMetaObject::invokeMethod(backend, "clearQuote"));
        writeColors(themeDir.path(), kDark);
        QTRY_COMPARE_WITH_TIMEOUT(window->color(), QColor("#1a1b26"), 5000);
    }

    void theChatSearchIsBehindItsButton()
    {
        call("selectTab", QStringLiteral("chats"));
        QTRY_VERIFY(!shown("chatSearchField"));
        // The search button, right of New chat, shows the field with the focus in it.
        QQuickItem *button = item("searchButton");
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, button->mapToScene(QPointF(button->width() / 2, button->height() / 2)).toPoint());
        QTRY_VERIFY(shown("chatSearchField"));
        QQuickItem *field = item("chatSearchField");
        QTRY_VERIFY(field->hasActiveFocus());
        // A search that finds nothing says so, not the last error the backend had.
        backend->setProperty("errorMessage", "reads (HTTP 404): thread not found");
        QSortFilterProxyModel *chats = qobject_cast<QSortFilterProxyModel *>(backend->property("filteredConversations").value<QObject *>());
        chats->setFilterFixedString("no such chat");
        field->setProperty("text", "no such chat");
        QTRY_COMPARE(item("chatList")->property("count").toInt(), 0);
        QCOMPARE(item("chatList")->property("emptyText").toString(), QStringLiteral("No chats found"));
        QVERIFY(item("chatList")->property("emptyExplanation").toString().isEmpty());
        chats->setFilterFixedString(QString());
        backend->setProperty("errorMessage", "");
        backend->setProperty("calls", QVariantList());
        field->setProperty("text", "falcon");
        QCOMPARE(backend->property("calls").toStringList().filter("filter:").last(), QStringLiteral("filter:falcon"));
        // It finds messages first.
        QTRY_VERIFY(shown("messageResults"));
        QVERIFY(!shown("chatList"));
        // Esc hides it, and the list is no longer filtered by words out of sight.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!shown("chatSearchField"));
        QCOMPARE(backend->property("calls").toStringList().filter("filter:").last(), QStringLiteral("filter:"));
        // Ctrl+K opens it too.
        call("focusSearch");
        QTRY_VERIFY(shown("chatSearchField"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!shown("chatSearchField"));
        // While "unread only" filters the list, its row stays in sight.
        backend->setProperty("unreadOnly", true);
        QTRY_VERIFY(shown("chatSearchField"));
        backend->setProperty("unreadOnly", false);
        QTRY_VERIFY(!shown("chatSearchField"));
    }

    void everyTabFitsInsideTheChatListColumn()
    {
        // Nothing of the column may reach past its right edge into the chat, whatever the tab.
        QQuickItem *page = item("conversations");
        const auto inside = [&](const char *name) {
            QQuickItem *button = item(name);
            const QPointF right = button->mapToItem(page, QPointF(button->width(), 0));
            return right.x() <= page->width() + 0.5;
        };
        for (const char *tab : {"chats", "activity", "teams", "calendar"}) {
            call("selectTab", QString::fromLatin1(tab));
            QTest::qWait(30);
            QVERIFY2(inside("moreButton"), qPrintable(QStringLiteral("%1: the menu button is outside the column").arg(QString::fromLatin1(tab))));
            if (qstrcmp(tab, "activity") == 0) QVERIFY2(inside("markAllRead"), "the activity filters push the mark-read button out of the column");
        }
        call("selectTab", QStringLiteral("chats"));
    }

    void aGifInAMessagePlaysWhileTheWindowIsInFront()
    {
        // A Giphy GIF (the media cache knows it by its first bytes) is drawn animated, and stands
        // still while the window is in the background, as animated emoji do.
        selectChat("19:falcon@thread.v2", "Project Falcon");
        // (Delegates are in the list's visual tree, not among its QObject children.)
        const auto named = [](QQuickItem *root, const QString &name) {
            QList<QQuickItem *> found;
            std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
                if (i->objectName() == name) found << i;
                for (QQuickItem *c : i->childItems()) walk(c);
            };
            walk(root);
            return found;
        };
        QQuickItem *gif = nullptr;
        QTRY_VERIFY(!named(window->contentItem(), "messageGif").isEmpty());
        gif = named(window->contentItem(), "messageGif").first();
        QTRY_COMPARE(gif->property("status").toInt(), 1); // Image.Ready
        QVERIFY(gif->property("frameCount").toInt() > 1);
        QVERIFY(gif->property("playing").toBool());
        window->setProperty("animate", false);
        QTRY_VERIFY(!gif->property("playing").toBool());
        window->setProperty("animate", true);
        // The other picture stays a plain, still Image, with no animated one beside it.
        int stills = 0, gifs = 0;
        for (QQuickItem *p : named(window->contentItem(), "messagePicture")) (p->property("animated").toBool() ? gifs : stills) += 1;
        QCOMPARE(gifs, 1);
        QVERIFY(stills >= 1);
        QCOMPARE(named(window->contentItem(), "messageGif").size(), 1);
    }

    void anIdleWindowDrawsNothing()
    {
        // Nothing may animate for good: a picture that never downloads once kept a spinner turning
        // and the window drawing about twelve frames a second (3% of a core) while nothing changed.
        selectChat("19:falcon@thread.v2", "Project Falcon");
        const QVariant picture = backend->property("pictureFile");
        backend->setProperty("pictureFile", "");
        QTest::qWait(1500);                        // what opening the chat moves settles
        item("chatList")->forceActiveFocus();     // no text cursor blinking (opening a chat focuses the box)
        window->setProperty("animate", false);    // in the background: animated emoji stand still too
        QTest::qWait(300);
        int frames = 0;
        auto counting = connect(window, &QQuickWindow::frameSwapped, this, [&] { ++frames; });
        QTest::qWait(1500);
        disconnect(counting);
        backend->setProperty("pictureFile", picture);
        window->setProperty("animate", true);
        QCOMPARE(frames, 0);
    }

    void aChannelCanBeShownAmongTheChats()
    {
        call("selectTab", QStringLiteral("teams"));
        QTest::qWait(30);
        // The first channel's row (what its right-click entry "Show in Chat list" calls).
        QQuickItem *row = nullptr;
        QVERIFY(QMetaObject::invokeMethod(item("channelList"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 0)));
        QVERIFY(row);
        QVERIFY(!row->property("inChats").toBool());
        QVERIFY(QMetaObject::invokeMethod(row, "toggleInChats"));
        QCOMPARE(backend->property("calls").toStringList().last(), QStringLiteral("inChats:19:general@thread.tacv2"));
        QTRY_VERIFY(row->property("inChats").toBool());
        QVERIFY(QMetaObject::invokeMethod(row, "toggleInChats"));
        QCOMPARE(backend->property("calls").toStringList().last(), QStringLiteral("outOfChats:19:general@thread.tacv2"));
        QTRY_VERIFY(!row->property("inChats").toBool());
        call("selectTab", QStringLiteral("chats"));
    }

    void clickingAnActivityEntryOpensItsChatAtTheMessageAndMarksItRead()
    {
        // The entry opens its chat at the message it is about (Backend::openActivityItem jumps to it),
        // and each Activity entry has its own read flag in Teams: opening one sets it.
        call("selectTab", QStringLiteral("activity"));
        QQuickItem *list = item("activityList");
        QTRY_VERIFY(list->isVisible());
        QQuickItem *row = nullptr;
        QTRY_VERIFY(QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 0)) && row);
        backend->setProperty("calls", QVariantList());
        // Marking it read rebuilds the list here (as Backend once did, which destroyed the row
        // mid-click so its chat never opened): the click must still open the chat.
        const QVector<ActivityItem> before = activity.items();
        auto rebuild = connect(backend, SIGNAL(activityReadRequested(QString)), this, SLOT(rebuildActivity()));
        Q_UNUSED(rebuild);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint());
        QTRY_VERIFY(backend->property("calls").toStringList().contains("openActivity:a1"));
        QVERIFY(backend->property("calls").toStringList().contains("select:19:releases@thread.tacv2"));
        QVERIFY(backend->property("calls").toStringList().indexOf("select:19:releases@thread.tacv2")
                < backend->property("calls").toStringList().indexOf("openActivity:a1")); // opened first
        QTRY_COMPARE(item("chat")->property("highlightedId").toString(), QStringLiteral("m1")); // at the message
        disconnect(backend, SIGNAL(activityReadRequested(QString)), this, SLOT(rebuildActivity()));
        activity.setItems(before);
        call("selectTab", QStringLiteral("chats"));
    }

    void clickingAReplysQuoteJumpsToTheQuotedMessage()
    {
        // As in Teams, a reply's quote card leads to the message it quotes (Backend::jumpToQuote, the
        // quote's id and whether the click was in the thread pane). When the message is not saved here,
        // the line under the title says so and what fetches it.
        const auto quoteCard = [this](const char *list, int index) -> QQuickItem * {
            QQuickItem *row = nullptr;
            QMetaObject::invokeMethod(item(list), "positionViewAtIndex", Q_ARG(int, index), Q_ARG(int, 1)); // ListView.Center
            if (!QMetaObject::invokeMethod(item(list), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, index)) || !row) return nullptr;
            QQuickItem *card = nullptr;
            std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
                if (i->objectName() == QLatin1String("replyQuote") && i->isVisible()) card = i;
                for (QQuickItem *c : i->childItems()) walk(c);
            };
            walk(row);
            return card;
        };
        const auto click = [this](QQuickItem *card) {
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, card->mapToScene(QPointF(card->width() / 2, card->height() / 2)).toPoint());
        };
        const auto calls = [this] { return backend->property("calls").toStringList(); };
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QCOMPARE(messages.items().at(3).id, QStringLiteral("m3r"));
        const QString quotedId = QString::number(messages.items().at(3).quoteTime);
        QQuickItem *card = nullptr;
        QTRY_VERIFY((card = quoteCard("messageList", 3)));
        backend->setProperty("calls", QVariantList());
        click(card);
        QTRY_VERIFY(calls().contains("quoteJump:" + quotedId + ":false"));
        QVERIFY(calls().filter("react:").isEmpty()); // a click on the card is not the bubble's

        // Not saved here: Keep full history fetches it; with it on already, it is not saved yet. The card
        // is found again before each click: rows laid out after it was found (a picture's size) move it.
        backend->setProperty("quoteKept", false);
        QTRY_VERIFY((card = quoteCard("messageList", 3)));
        click(card);
        QTRY_COMPARE(item("chatHeader")->property("subtitle").toString(),
                     QStringLiteral("That message is older than what is saved here: Keep full history in the ⋮ menu fetches it"));
        screenshot("dark-quote-not-kept");
        backend->setProperty("keepFullHistory", true);
        QTRY_VERIFY((card = quoteCard("messageList", 3)));
        click(card);
        QTRY_COMPARE(item("chatHeader")->property("subtitle").toString(), QStringLiteral("That message is not saved here yet"));
        backend->setProperty("keepFullHistory", false);
        backend->setProperty("quoteKept", true);

        // In the thread pane, the thread's own quote card.
        const QVector<MessageItem> saved = thread.items();
        QVector<MessageItem> withQuote = saved;
        withQuote[0].quoteFrom = "Alan Turing";
        withQuote[0].quoteText = "Version 2.0 goes out today.";
        withQuote[0].quoteTime = 1700000000100;
        thread.setItems(withQuote);
        selectChat("19:general@thread.tacv2", "Engineering › General");
        QVERIFY(QMetaObject::invokeMethod(backend, "openThread", Q_ARG(QVariant, "m5")));
        call("openThread");
        QTRY_VERIFY(shown("thread"));
        QTRY_VERIFY(item("thread")->width() > 0); // laid out
        QTRY_VERIFY((card = quoteCard("threadList", 0)) && card->mapToScene(QPointF(0, 0)).x() >= item("thread")->mapToScene(QPointF(0, 0)).x());
        click(card);
        QTRY_VERIFY(calls().contains("quoteJump:1700000000100:true"));
        call("closeThread");
        QTRY_VERIFY(!shown("thread"));
        thread.setItems(saved);
    }

    void showInChatStaysOnTheMessageWhileTheJumpSettles()
    {
        // Show in chat on a hit far back, in Backend's order: the search closes (the chat's rows come
        // back for a moment), the stretch around the hit replaces them, and the list grows as the search
        // bar goes. The view first sits at the stretch's newest end; from there it must not load the
        // next newer page (in a channel that once left it 36 posts past the hit) nor be pulled back to
        // the newest, and it ends with the hit in the middle.
        selectChat("19:releases@thread.tacv2", "Releases");
        const QVector<MessageItem> saved = messages.items();
        QVector<MessageItem> stretch; // newest first, rows of different heights
        for (int i = 0; i < 41; ++i) {
            QString text = QStringLiteral("post %1").arg(i);
            for (int l = 0; l < (i * 7) % 6; ++l) text += QStringLiteral("\nline %1 of a longer post").arg(l);
            MessageItem m = message(QStringLiteral("s%1").arg(i), "Grace Hopper", "8:orgid:grace", text, 60 * 24 * 10 + i * 60);
            m.rootId = m.id;
            m.replyCount = i % 3;
            stretch << m;
        }
        chatHits.setItems({stretch[20]});
        call("openChat");
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        backend->setProperty("chatFilter", "post");
        QTRY_COMPARE(item("messageList")->property("count").toInt(), 1);
        QQuickItem *row = nullptr;
        QTRY_VERIFY(QMetaObject::invokeMethod(item("messageList"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 0)) && row);
        QQuickItem *chip = nullptr;
        std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
            if (i->objectName() == QLatin1String("replyChip") && i->isVisible()) chip = i;
            for (QQuickItem *c : i->childItems()) walk(c);
        };
        walk(row);
        QVERIFY(chip);

        Hook stretchIn, grow;
        stretchIn.fire = [&] { if (backend->property("chatFilter").toString().isEmpty()) messages.setItems(stretch); };
        grow.fire = [&] { QQuickItem *list = item("messageList"); list->setHeight(list->height() + 40); };
        connect(backend, SIGNAL(chatFilterChanged()), &stretchIn, SLOT(run()));
        connect(backend, SIGNAL(jumpedTo(QString,QString,QString)), &grow, SLOT(run()));
        backend->setProperty("awayFromNewest", true); // Backend sets it before the search closes
        backend->setProperty("calls", QVariantList());
        QObject *jumpScroll = window->findChild<QObject *>("jumpScroll");
        QVERIFY(jumpScroll);
        QSignalSpy scrolled(jumpScroll, SIGNAL(started()));
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, chip->mapToScene(QPointF(chip->width() / 2, chip->height() / 2)).toPoint());
        QTRY_VERIFY(backend->property("calls").toStringList().contains("jump:s20"));

        // A row beside the hit grows while it settles (a picture appearing): the hit stays where it
        // is, put back at once rather than scrolled back at the end.
        QQuickItem *list = item("messageList");
        QTest::qWait(100);
        const auto offset = [&]() -> qreal {
            QQuickItem *target = nullptr;
            QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, target), Q_ARG(int, 20));
            return target ? target->mapToItem(list, QPointF(0, 0)).y() : -1e6;
        };
        const qreal before = offset();
        MessageItem taller = stretch[19];
        for (int l = 0; l < 12; ++l) taller.content += QStringLiteral("\nanother line %1").arg(l);
        taller.richText = taller.content.toHtmlEscaped().replace("\n", "<br>");
        messages.merge({taller});
        QTest::qWait(60);
        QVERIFY(!item("chat")->property("settlingId").toString().isEmpty()); // well inside the settling
        QVERIFY2(qAbs(offset() - before) < 2, qPrintable(QStringLiteral("moved from %1 to %2").arg(before).arg(offset())));

        QTRY_VERIFY_WITH_TIMEOUT(item("chat")->property("settlingId").toString().isEmpty(), 3000);
        disconnect(backend, nullptr, &stretchIn, nullptr);
        disconnect(backend, nullptr, &grow, nullptr);
        QTest::qWait(100);
        QCOMPARE(backend->property("calls").toStringList().filter(QRegularExpression("^load")), QStringList());
        int center = -1;
        QVERIFY(QMetaObject::invokeMethod(list, "indexAt", Q_RETURN_ARG(int, center), Q_ARG(qreal, list->width() / 2),
                                          Q_ARG(qreal, list->property("contentY").toReal() + list->height() / 2)));
        QCOMPARE(center, 20);
        QCOMPARE(scrolled.count(), 0); // new rows from the database: no place to scroll from, it snaps
        screenshot("jump-settled");

        backend->setProperty("awayFromNewest", false);
        messages.setItems(saved);
        chatHits.setItems({});
    }

    void aJumpToAMessageShownScrollsThereSmoothly()
    {
        // A message already in the chat (a reply's quote a little way up): the view scrolls to it with
        // a short ease-out, from where it was, and ends with it in the middle.
        selectChat("19:releases@thread.tacv2", "Releases");
        const QVector<MessageItem> saved = messages.items();
        QVector<MessageItem> rows; // newest first
        for (int i = 0; i < 41; ++i) {
            MessageItem m = message(QStringLiteral("s%1").arg(i), "Grace Hopper", "8:orgid:grace", QStringLiteral("post %1").arg(i), 60 * 24 * 10 + i * 60);
            m.rootId = m.id;
            rows << m;
        }
        messages.setItems(rows);
        QQuickItem *list = item("messageList");
        QTRY_COMPARE(list->property("count").toInt(), 41);
        QVERIFY(QMetaObject::invokeMethod(list, "positionViewAtBeginning")); // at the newest
        QTest::qWait(50);
        const qreal start = list->property("contentY").toReal();
        QObject *jumpScroll = window->findChild<QObject *>("jumpScroll");
        QVERIFY(jumpScroll);
        QSignalSpy scrolled(jumpScroll, SIGNAL(started()));
        QVERIFY(QMetaObject::invokeMethod(backend, "jumpToMessage", Q_ARG(QVariant, "s8")));
        QTRY_COMPARE(scrolled.count(), 1);
        QCOMPARE(jumpScroll->property("from").toReal(), start); // from where the view was
        QTRY_VERIFY(!jumpScroll->property("running").toBool());
        QTRY_VERIFY(item("chat")->property("settlingId").toString().isEmpty());
        int center = -1;
        QVERIFY(QMetaObject::invokeMethod(list, "indexAt", Q_RETURN_ARG(int, center), Q_ARG(qreal, list->width() / 2),
                                          Q_ARG(qreal, list->property("contentY").toReal() + list->height() / 2)));
        QCOMPARE(center, 8);

        backend->setProperty("awayFromNewest", false);
        messages.setItems(saved);
    }

    void aPicturesPlaceHasItsShapeBeforeItIsDecoded()
    {
        // A picture's place in its bubble has the downloaded file's shape (backend.mediaSize) before
        // the picture is decoded, so nothing around it moves when it appears. No file to decode stands
        // for one still decoding.
        selectChat("19:falcon@thread.v2", "Project Falcon");
        const QVector<MessageItem> saved = messages.items();
        const QVariant savedFile = backend->property("pictureFile");
        backend->setProperty("pictureFile", "");
        backend->setProperty("pictureSize", QSizeF(640, 360));
        MessageItem m = message("pic", "Ada Lovelace", "8:orgid:ada", "", 5);
        m.images = {"https://example.com/still-decoding.png"};
        messages.setItems({m});
        QQuickItem *picture = nullptr;
        std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
            if (i->objectName() == QLatin1String("messagePicture") && i->isVisible()) picture = i;
            for (QQuickItem *c : i->childItems()) walk(c);
        };
        QTRY_VERIFY((walk(item("messageList")), picture && picture->width() > 0));
        QVERIFY(picture->property("status").toInt() != 1); // not decoded (Image.Ready is 1)
        QVERIFY2(qAbs(picture->height() - picture->width() * 360 / 640) < 1,
                 qPrintable(QStringLiteral("%1 x %2").arg(picture->width()).arg(picture->height())));

        backend->setProperty("pictureSize", QSizeF(0, 0));
        backend->setProperty("pictureFile", savedFile);
        messages.setItems(saved);
    }

    void theSmoothScrollStartsWhereTheViewWasAndGoesStraightThere()
    {
        // Rows of different heights, so the ones not made yet are only estimated. The scroll's first
        // frame still shows what was shown, the view only moves toward the message, and it arrives
        // where it ends: no jump away first and no correction after.
        selectChat("19:releases@thread.tacv2", "Releases");
        const QVector<MessageItem> saved = messages.items();
        QVector<MessageItem> rows; // newest first
        for (int i = 0; i < 41; ++i) {
            QString text = QStringLiteral("post %1").arg(i);
            for (int l = 0; l < (i * 7) % 6; ++l) text += QStringLiteral("\nline %1 of a longer post").arg(l);
            MessageItem m = message(QStringLiteral("s%1").arg(i), "Grace Hopper", "8:orgid:grace", text, 60 * 24 * 10 + i * 60);
            m.richText = text.toHtmlEscaped().replace("\n", "<br>");
            rows << m;
        }
        messages.setItems(rows);
        QQuickItem *list = item("messageList");
        QTRY_COMPARE(list->property("count").toInt(), 41);
        QVERIFY(QMetaObject::invokeMethod(list, "positionViewAtBeginning"));
        QTest::qWait(100);
        const auto rowAtCenter = [list] {
            int row = -1;
            QMetaObject::invokeMethod(list, "indexAt", Q_RETURN_ARG(int, row), Q_ARG(qreal, list->width() / 2),
                                      Q_ARG(qreal, list->property("contentY").toReal() + list->height() / 2));
            return row;
        };
        const int shownBefore = rowAtCenter();
        QObject *jumpScroll = window->findChild<QObject *>("jumpScroll");
        QVERIFY(jumpScroll);
        int shownAtStart = -2;
        Hook atStart;
        atStart.fire = [&] { shownAtStart = rowAtCenter(); };
        connect(jumpScroll, SIGNAL(started()), &atStart, SLOT(run()));
        QVERIFY(QMetaObject::invokeMethod(backend, "jumpToMessage", Q_ARG(QVariant, "s12")));
        QTRY_VERIFY(jumpScroll->property("running").toBool());
        QCOMPARE(shownAtStart, shownBefore);
        qreal last = list->property("contentY").toReal();
        const qreal to = jumpScroll->property("to").toReal();
        const bool up = to < last;
        while (jumpScroll->property("running").toBool()) {
            const qreal now = list->property("contentY").toReal();
            QVERIFY2(up ? now <= last + 0.5 : now >= last - 0.5, qPrintable(QStringLiteral("went back from %1 to %2").arg(last).arg(now)));
            last = now;
            QTest::qWait(5);
        }
        QTest::qWait(50);
        QVERIFY2(qAbs(list->property("contentY").toReal() - to) < 2,
                 qPrintable(QStringLiteral("ended at %1, then put at %2").arg(to).arg(list->property("contentY").toReal())));
        QCOMPARE(rowAtCenter(), 12);
        // Nothing moves when the jump stops settling either.
        const qreal arrived = list->property("contentY").toReal();
        QTRY_VERIFY(item("chat")->property("settlingId").toString().isEmpty());
        QTest::qWait(100);
        QVERIFY2(qAbs(list->property("contentY").toReal() - arrived) < 0.5,
                 qPrintable(QStringLiteral("moved from %1 to %2 at the end").arg(arrived).arg(list->property("contentY").toReal())));

        backend->setProperty("awayFromNewest", false);
        messages.setItems(saved);
    }

    void untilTheWindowHasItsSizeOnlyTheBackgroundIsDrawn()
    {
        // At start-up the window is drawn at its starting size first, and Hyprland stretches those
        // frames to fill the tile until one at the tile's size comes. Until the size changes, only
        // the background is drawn (a stretched plain color shows nothing); with no change of size
        // (a floating window) the interface comes after a moment anyway.
        QQuickItem *content = window->property("contentItem").value<QQuickItem *>();
        QVERIFY(content && content->isVisible());
        QVERIFY(QMetaObject::invokeMethod(window, "awaitSize")); // as at start-up
        QVERIFY(!content->isVisible());
        QCOMPARE(window->color(), QColor("#1a1b26")); // the theme's background
        window->resize(1302, 820); // the compositor's size
        QTRY_VERIFY(content->isVisible());

        QVERIFY(QMetaObject::invokeMethod(window, "awaitSize"));
        QTest::qWait(150);
        QVERIFY(!content->isVisible()); // no size yet
        QTRY_VERIFY_WITH_TIMEOUT(content->isVisible(), 1000);
        window->resize(1300, 820);
    }

    void aReaderWhoScrolledUpKeepsThePlaceWhenTheLivePageArrives()
    {
        // Start-up shows the saved rows and the reader scrolls up; the live newest page is then merged
        // in (Backend: MessageModel::reaches), new messages going in at the bottom, and what the
        // reader is looking at stays where it is.
        selectChat("19:releases@thread.tacv2", "Releases");
        const QVector<MessageItem> saved = messages.items();
        QVector<MessageItem> rows; // newest first
        for (int i = 0; i < 41; ++i)
            rows << message(QStringLiteral("s%1").arg(i), "Grace Hopper", "8:orgid:grace", QStringLiteral("post %1").arg(i), 60 * 24 * 10 + i * 60);
        messages.setItems(rows);
        QQuickItem *list = item("messageList");
        QTRY_COMPARE(list->property("count").toInt(), 41);
        QVERIFY(QMetaObject::invokeMethod(list, "positionViewAtIndex", Q_ARG(int, 20), Q_ARG(int, 1))); // scrolled up
        QTest::qWait(50);
        const auto placeOf = [list](int row) {
            QQuickItem *shown = nullptr;
            QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, shown), Q_ARG(int, row));
            return shown ? shown->mapToItem(list, QPointF(0, 0)).y() : -1e6;
        };
        const qreal before = placeOf(20);
        QVector<MessageItem> page; // the live page: three new messages, then the newest saved ones
        for (int i = 3; i >= 1; --i)
            page << message(QStringLiteral("n%1").arg(i), "Alan Turing", "8:orgid:alan", QStringLiteral("new %1").arg(i), 60 * 24 * 10 - i * 60);
        for (int i = 0; i < 10; ++i) page << rows[i];
        QVERIFY(messages.reaches(page));
        messages.merge(page);
        QTRY_COMPARE(list->property("count").toInt(), 44);
        QTest::qWait(50);
        QVERIFY2(qAbs(placeOf(23) - before) < 1, qPrintable(QStringLiteral("moved from %1 to %2").arg(before).arg(placeOf(23))));
        messages.setItems(saved);
    }

    void myNewestMessagesMarkHasItsPlaceBeforeTheReadPositionsCome()
    {
        // My newest message in a chat shows a tick next to its time from the start; when the read
        // positions arrive it becomes an eye ("Seen by 2 of 3" in its tooltip), and neither the mark
        // nor the bubble changes size.
        selectChat("19:falcon@thread.v2", "Project Falcon");
        const QVector<MessageItem> saved = messages.items();
        messages.setReadHorizons({});
        messages.setItems(saved); // as opened from the database: no read positions yet
        messages.setTracksReads(true);
        QQuickItem *row = nullptr;
        QTRY_VERIFY(QMetaObject::invokeMethod(item("messageList"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 0)) && row);
        QVERIFY(row->property("mine").toBool());
        QQuickItem *mark = nullptr;
        QQuickItem *bubble = nullptr;
        std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
            if (i->objectName() == QLatin1String("readMark")) mark = i;
            if (i->objectName() == QLatin1String("bubble")) bubble = i;
            for (QQuickItem *c : i->childItems()) walk(c);
        };
        walk(row);
        QVERIFY(mark && bubble);
        QTRY_VERIFY(mark->isVisible());
        QCOMPARE(mark->property("name").toString(), QStringLiteral("check"));
        QCOMPARE(mark->property("tip").toString(), QStringLiteral("Sent"));
        const qreal markWidth = mark->width();
        const qreal bubbleWidth = bubble->width();
        const qreal bubbleHeight = bubble->height();

        messages.setReadHorizons({QDateTime::currentMSecsSinceEpoch(), QDateTime::currentMSecsSinceEpoch(), minutesAgo(60)});
        QTRY_COMPARE(mark->property("name").toString(), QStringLiteral("eye"));
        QCOMPARE(mark->property("tip").toString(), QStringLiteral("Seen by 2 of 3"));
        QCOMPARE(mark->width(), markWidth);
        QCOMPARE(bubble->width(), bubbleWidth);
        QCOMPARE(bubble->height(), bubbleHeight);
        screenshot("read-mark");
        messages.setTracksReads(false);
    }

    void theSidebarIsDarkerAndWhatIsOnItFollows()
    {
        // The left column is the theme's chrome, darker than the chat beside it (as Herdr's and
        // omawarp's sidebars). What is drawn on it takes its shades from it: the open chat's tint is of
        // the sidebar, an avatar's ring is its row's color (not the background's, which showed as a
        // lighter circle), and the chat keeps the background.
        call("selectTab", QStringLiteral("chats"));
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QCOMPARE(item("sidebarFill")->property("color").value<QColor>(), theme->chrome());
        QVERIFY(theme->chrome() != window->color());
        QQuickItem *list = item("chatList");
        QTRY_VERIFY(list->property("count").toInt() > 1);
        int open = 0, idle = 0;
        for (int i = 0; i < list->property("count").toInt(); ++i) {
            QQuickItem *row = nullptr;
            QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, i));
            if (!row || !row->property("fill").isValid()) continue;
            const QColor fill = row->property("fill").value<QColor>();
            if (row->property("highlighted").toBool()) {
                ++open;
                QCOMPARE(fill, Theme::mix(theme->chrome(), theme->accentColor(), .16));
            } else if (!row->property("hovered").toBool()) {
                ++idle;
                QCOMPARE(fill, theme->chrome());
            }
            QQuickItem *avatar = row->findChild<QQuickItem *>("sidebarAvatar");
            QVERIFY(avatar);
            QCOMPARE(avatar->property("ring").value<QColor>(), fill);
        }
        QCOMPARE(open, 1);
        QVERIFY(idle > 0);
        // The chat beside it: its avatars' rings are the background.
        QQuickItem *bubbleRow = nullptr;
        QTRY_VERIFY(QMetaObject::invokeMethod(item("messageList"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, bubbleRow), Q_ARG(int, 1)) && bubbleRow);
        QQuickItem *messageAvatar = bubbleRow->findChild<QQuickItem *>("messageAvatar");
        QVERIFY(messageAvatar);
        QCOMPARE(messageAvatar->property("ring").value<QColor>(), window->color());
        screenshot("sidebar-chrome");
    }

    void myBarSitsAtTheBottomOfTheSidebar()
    {
        // Me, new chat, search, refresh and the menu are a bar at the bottom of the left column, under
        // the list; the tabs are at the top, and the status menu opens inside the window.
        call("selectTab", QStringLiteral("chats"));
        QQuickItem *page = item("conversations");
        QQuickItem *bar = item("sidebarBar");
        QQuickItem *list = item("chatList");
        QTRY_VERIFY(bar->isVisible() && list->isVisible());
        const QRectF barRect(bar->mapToItem(page, QPointF(0, 0)), bar->size());
        const QRectF listRect(list->mapToItem(page, QPointF(0, 0)), list->size());
        QVERIFY2(page->height() - barRect.bottom() <= theme->spacing() + 1,
                 qPrintable(QStringLiteral("%1 px from the bottom").arg(page->height() - barRect.bottom())));
        QVERIFY(listRect.bottom() <= barRect.top());
        QQuickItem *tab = nullptr;
        for (QQuickItem *t : page->findChildren<QQuickItem *>())
            if (t->inherits("QQuickTabButton") && t->isVisible()) { tab = t; break; }
        QVERIFY(tab);
        QVERIFY(tab->mapToItem(page, QPointF(0, 0)).y() < listRect.top());
        QVERIFY(bar->findChild<QQuickItem *>("searchButton") && bar->findChild<QQuickItem *>("moreButton"));

        // The status menu opens just above the bar, inside the window (not where the pointer happens to be).
        QQuickItem *me = nullptr;
        for (QQuickItem *c : bar->findChildren<QQuickItem *>())
            if (c->findChild<QQuickItem *>("sidebarAvatar") && c->inherits("QQuickItemDelegate")) { me = c; break; }
        QVERIFY(me);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, me->mapToScene(QPointF(me->width() / 2, me->height() / 2)).toPoint());
        QObject *menu = nullptr;
        QTRY_VERIFY([&] {
            for (QObject *o : window->findChildren<QObject *>())
                if (o->inherits("QQuickPopup") && o->property("opened").toBool()) { menu = o; return true; }
            return false;
        }());
        QQuickItem *menuItem = menu->property("contentItem").value<QQuickItem *>()->parentItem();
        QTRY_VERIFY(menuItem && menuItem->height() > theme->controlHeight() * 2); // laid out
        const QRectF menuRect(menuItem->mapToScene(QPointF(0, 0)), menuItem->size());
        QVERIFY2(menuRect.top() >= 0 && menuRect.bottom() <= barRect.top() + page->mapToScene(QPointF(0, 0)).y()
                     && barRect.top() + page->mapToScene(QPointF(0, 0)).y() - menuRect.bottom() < theme->largeSpacing() * 2,
                 qPrintable(QStringLiteral("menu from %1 to %2, the bar at %3").arg(menuRect.top()).arg(menuRect.bottom()).arg(barRect.top())));
        screenshot("sidebar-bar-menu");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!menu->property("opened").toBool());

        // The menu: above the bar too, its right edge on the button's, inside the window.
        QQuickItem *more = bar->findChild<QQuickItem *>("moreButton");
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, more->mapToScene(QPointF(more->width() / 2, more->height() / 2)).toPoint());
        QObject *moreMenu = nullptr;
        QTRY_VERIFY([&] {
            for (QObject *o : window->findChildren<QObject *>())
                if (o->inherits("QQuickPopup") && o->property("opened").toBool()) { moreMenu = o; return true; }
            return false;
        }());
        QQuickItem *moreItem = moreMenu->property("contentItem").value<QQuickItem *>()->parentItem();
        QTRY_VERIFY(moreItem && moreItem->height() > theme->controlHeight() * 2); // laid out
        const QRectF moreRect(moreItem->mapToScene(QPointF(0, 0)), moreItem->size());
        const qreal barTopInScene = bar->mapToScene(QPointF(0, 0)).y();
        QVERIFY2(moreRect.left() >= 0 && moreRect.bottom() <= barTopInScene, qPrintable(QStringLiteral("menu %1,%2 %3x%4, bar top %5").arg(moreRect.left()).arg(moreRect.top()).arg(moreRect.width()).arg(moreRect.height()).arg(barTopInScene)));
        QVERIFY(qAbs(moreRect.right() - more->mapToScene(QPointF(more->width(), 0)).x()) < 2);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!moreMenu->property("opened").toBool());
    }

    void ctrlPOpensTheCommandPaletteAndCtrlGGoesToAChat()
    {
        // As OmaBraids' and omaci's: one list to type into, narrowed to what holds every word typed;
        // Up and Down move, Enter picks, Esc closes. Ctrl+P lists OmaTeams' commands with their keys,
        // then every window's (omawarp's CommandPalette); Ctrl+G the chats and channels.
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QObject *picker = window->findChild<QObject *>("picker");
        QVERIFY(picker);
        backend->setProperty("calls", QVariantList());
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(picker->property("visible").toBool());
        QTRY_VERIFY(item("paletteField")->hasActiveFocus());
        const auto shownNames = [picker] {
            QStringList names;
            for (const QVariant &v : picker->property("shown").toList()) names << v.toMap().value("name").toString();
            return names;
        };
        const auto keyOf = [picker](const QString &name) {
            for (const QVariant &v : picker->property("shown").toList())
                if (v.toMap().value("name").toString() == name) return v.toMap().value("key").toString();
            return QStringLiteral("(none)");
        };
        QVERIFY(shownNames().contains(QStringLiteral("Find in this chat"))); // a chat is open
        QCOMPARE(shownNames().first(), QStringLiteral("New chat")); // OmaTeams' own first
        QCOMPARE(keyOf(QStringLiteral("Go to chat")), QStringLiteral("ctrl+g")); // then every window's
        QCOMPARE(keyOf(QStringLiteral("Sidebar: chats")), QStringLiteral("ctrl+1"));
        QCOMPARE(keyOf(QStringLiteral("Sidebar: activity")), QStringLiteral("ctrl+2")); // beside Chat
        QCOMPARE(keyOf(QStringLiteral("Sidebar: calendar")), QStringLiteral("ctrl+4"));
        QVERIFY(shownNames().contains(QStringLiteral("Scroll faster")));
        QCOMPARE(keyOf(QStringLiteral("Show the keys")), QStringLiteral("f1"));
        QCOMPARE(keyOf(QStringLiteral("Close the window")), QStringLiteral("ctrl+w"));
        QCOMPARE(shownNames().last(), QStringLiteral("Quit"));
        QCOMPARE(shownNames().count(QStringLiteral("Quit")), 1); // not OmaTeams' own as well
        screenshot("command-palette");
        OmawarpTest::typeInto(window, "stat busy");
        QTRY_COMPARE(shownNames(), QStringList({QStringLiteral("Set status: Busy")}));
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!picker->property("visible").toBool());
        QTRY_VERIFY(backend->property("calls").toStringList().contains("availability:Busy"));

        // Nothing matches: it says so; Esc closes.
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(picker->property("visible").toBool());
        OmawarpTest::typeInto(window, "zzz no such command");
        QTRY_VERIFY(shown("pickerEmpty"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!picker->property("visible").toBool());

        // Ctrl+G: the chats and channels; the arrows move, Enter opens the one marked.
        QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
        QTRY_VERIFY(picker->property("visible").toBool());
        QCOMPARE(picker->property("title").toString(), QStringLiteral("Go to chat"));
        QCOMPARE(shownNames().size(), 3);
        screenshot("go-to-chat");
        // The open list follows the chats and channels (Backend makes it on request): a chat that came
        // shows once the chats change, and goes once the channels change after it went.
        const QVariantMap launch{{"id", "19:launch@thread.v2"}, {"name", "Launch party"}, {"detail", "Group chat"}, {"glyph", "chats"}};
        backend->setProperty("goToNew", QVariantList{launch});
        conversations.setUnread("19:grace@unq.gbl.spaces", true);
        QTRY_COMPARE(shownNames().size(), 4);
        QCOMPARE(shownNames().first(), QStringLiteral("Launch party"));
        backend->setProperty("goToNew", QVariantList());
        channels.setItems(QVector<ChannelItem>(channels.items()));
        QTRY_COMPARE(shownNames().size(), 3);
        conversations.setUnread("19:grace@unq.gbl.spaces", false);
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Down);
        QTRY_COMPARE(picker->property("current").toInt(), 2);
        QTest::keyClick(window, Qt::Key_Up);
        QTRY_COMPARE(picker->property("current").toInt(), 1);
        OmawarpTest::typeInto(window, "eng rel"); // typing starts again from the top of what matches
        QTRY_COMPARE(shownNames(), QStringList({QStringLiteral("Engineering › Releases")}));
        QCOMPARE(picker->property("current").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!picker->property("visible").toBool());
        QTRY_VERIFY(backend->property("calls").toStringList().contains("select:19:releases@thread.tacv2"));
        selectChat("19:falcon@thread.v2", "Project Falcon");
    }

    void f1AndCtrlQuestionShowTheKeysAndEscClosesThem()
    {
        // omawarp's key list (Help), filled by CommandPalette: the window's group, then OmaTeams'.
        QObject *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("visible").toBool());
        const auto groups = [help](const char *side) {
            QStringList names;
            for (const QVariant &g : help->property(side).toList()) names << g.toMap().value("group").toString();
            return names;
        };
        QCOMPARE(groups("leftKeys"), QStringList({QStringLiteral("Window"), QStringLiteral("Chats")}));
        QCOMPARE(groups("rightKeys"), QStringList({QStringLiteral("Message box"), QStringLiteral("Pictures")}));
        screenshot("key-list");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_Slash, Qt::ControlModifier | Qt::ShiftModifier); // Ctrl+?
        QTRY_VERIFY(help->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_F1); // the same key closes it
        QTRY_VERIFY(!help->property("visible").toBool());
    }

    void ctrlNumberShowsATabAndAltNumberOpensThatRowOnScreen()
    {
        // omawarp's NumberKeys: Ctrl+1 to Ctrl+4 the tabs, Alt+1 to Alt+9 the rows of the list shown,
        // counted from the top of the screen.
        // In the order drawn: Chat, Activity, Teams, Calendar.
        QList<QQuickItem *> buttons;
        for (QQuickItem *t : OmawarpTest::itemsUnder(item("conversations")))
            if (t->inherits("QQuickTabButton")) buttons << t;
        std::sort(buttons.begin(), buttons.end(), [](QQuickItem *a, QQuickItem *b) { return a->mapToScene({}).x() < b->mapToScene({}).x(); });
        QStringList drawn;
        for (QQuickItem *b : buttons) drawn << b->property("text").toString();
        QCOMPARE(drawn, QStringList({QStringLiteral("Chat"), QStringLiteral("Activity"), QStringLiteral("Teams"), QStringLiteral("Calendar")}));
        QTest::keyClick(window, Qt::Key_2, Qt::ControlModifier);
        QTRY_VERIFY(item("conversations")->property("activityView").toBool());
        QTest::keyClick(window, Qt::Key_3, Qt::ControlModifier);
        QTRY_VERIFY(item("conversations")->property("teamsView").toBool());
        QTest::keyClick(window, Qt::Key_4, Qt::ControlModifier);
        QTRY_VERIFY(item("conversations")->property("calendarView").toBool());
        QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier);
        QTRY_VERIFY(item("conversations")->property("chatsView").toBool());
        QQuickItem *list = item("chatList");
        QMetaObject::invokeMethod(list, "positionViewAtBeginning");
        QQuickItem *second = nullptr;
        QTRY_VERIFY(QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, second), Q_ARG(int, 1)) && second);
        const QString id = second->property("id").toString();
        QVERIFY(!id.isEmpty());
        backend->setProperty("calls", QVariantList());
        QTest::keyClick(window, Qt::Key_2, Qt::AltModifier);
        QTRY_VERIFY(backend->property("calls").toStringList().contains("select:" + id));
        // A number past the rows on screen does nothing.
        backend->setProperty("calls", QVariantList());
        QTest::keyClick(window, Qt::Key_9, Qt::AltModifier);
        QTest::qWait(50);
        QVERIFY(backend->property("calls").toStringList().filter("select:").isEmpty());
        selectChat("19:falcon@thread.v2", "Project Falcon");
    }

    void aQuotesNameAndTextShowAsTypedInTheBanner()
    {
        // The banner over the message box draws the quoted name in bold: both come from Teams, and a
        // '<' or '&' in them shows as typed, not as formatting or a link.
        const QString who = QStringLiteral("Ada <b>Love</b> & co");
        const QString text = QStringLiteral("x < y && <a href=\"https://example.com\">link</a> &amp;");
        const auto shownText = [this](const char *banner) {
            QTextDocument document;
            document.setHtml(item(banner)->property("text").toString());
            return document.toPlainText();
        };
        selectChat("19:falcon@thread.v2", "Project Falcon");
        backend->setProperty("quoteText", text);
        backend->setProperty("quoteWho", who);
        QTRY_VERIFY(shown("quoteBanner"));
        QCOMPARE(shownText("quoteBanner"), who + ": " + text);
        QVERIFY(item("quoteBanner")->property("text").toString().startsWith(QStringLiteral("<b>"))); // the name still bold
        backend->setProperty("quoteWho", "");
        backend->setProperty("quoteText", "");

        // The thread's banner the same.
        selectChat("19:general@thread.tacv2", "Engineering › General");
        QVERIFY(QMetaObject::invokeMethod(backend, "openThread", Q_ARG(QVariant, "m5")));
        call("openThread");
        QTRY_VERIFY(shown("thread"));
        backend->setProperty("threadQuoteText", text);
        backend->setProperty("threadQuoteWho", who);
        QTRY_VERIFY(shown("threadQuoteBanner"));
        QCOMPARE(shownText("threadQuoteBanner"), who + ": " + text);
        backend->setProperty("threadQuoteWho", "");
        backend->setProperty("threadQuoteText", "");
        call("closeThread");
        QTRY_VERIFY(!shown("thread"));
    }

    void theMessageMenuCopiesTheMessagesId()
    {
        // ⋮ → Copy message ID puts the message's id on the clipboard, to name it while testing.
        selectChat("19:falcon@thread.v2", "Project Falcon");
        backend->setProperty("calls", QVariantList());
        QQuickItem *row = nullptr;
        QTRY_VERIFY(QMetaObject::invokeMethod(item("messageList"), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 1)) && row);
        QObject *entry = row->findChild<QObject *>("copyIdEntry");
        QVERIFY(entry);
        QCOMPARE(entry->property("text").toString(), QStringLiteral("Copy message ID"));
        QVERIFY(QMetaObject::invokeMethod(entry, "click"));
        QTRY_COMPARE(backend->property("calls").toStringList().filter("copy:"), QStringList({"copy:m5"}));
    }

    void anActivityEntryWhoseMessageIsNotSavedSaysSoUnderTheTitle()
    {
        // The database lacks the message: the chat opens at the newest, and the line under its title
        // says why for a few seconds.
        const QVector<ActivityItem> before = activity.items();
        ActivityItem missing = before.first();
        missing.id = "missing";
        activity.setItems({missing});
        call("selectTab", QStringLiteral("activity"));
        QQuickItem *list = item("activityList");
        QTRY_VERIFY(list->isVisible());
        QQuickItem *row = nullptr;
        QTRY_VERIFY(QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, row), Q_ARG(int, 0)) && row);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint());
        QTRY_COMPARE(item("chatHeader")->property("subtitle").toString(), QStringLiteral("That message is not saved here yet: showing the newest"));
        screenshot("dark-activity-missing");
        // Another chat drops it.
        selectChat("19:general@thread.tacv2", "General");
        QTRY_COMPARE(item("chatHeader")->property("subtitle").toString(), backend->property("fullHistoryStatus").toString());
        activity.setItems(before);
        call("selectTab", QStringLiteral("chats"));
    }

    void typingAtInTheChatListsItsMembers()
    {
        selectChat("19:falcon@thread.v2", "Project Falcon");
        QQuickItem *input = item("composerInput");
        input->forceActiveFocus();
        for (QChar c : QStringLiteral("@ad")) QTest::keyClick(window, c.toLatin1());
        QObject *popup = nullptr;
        for (QObject *o : window->findChildren<QObject *>())
            if (o->inherits("QQuickPopup") && o->property("candidates").isValid() && o->property("opened").toBool()) popup = o;
        QVERIFY(popup);
        const QVariantList candidates = popup->property("candidates").toList();
        QCOMPARE(candidates.size(), 1);
        QCOMPARE(candidates.first().toMap().value("name").toString(), QStringLiteral("Ada Lovelace"));
        screenshot("dark-mention");
        QTest::keyClick(window, Qt::Key_Escape);
        input->setProperty("text", "");
    }

    void theOtherTabsShowTheirLists()
    {
        for (const char *tab : {"activity", "teams", "calendar"}) {
            call("selectTab", QString::fromLatin1(tab));
            QTest::qWait(30);
            screenshot(QStringLiteral("dark-tab-%1").arg(QString::fromLatin1(tab)));
        }
        call("selectTab", QStringLiteral("chats"));
    }

    void withoutASessionTheLoginPageShows()
    {
        backend->setProperty("state", 1); // SignedOut
        backend->setProperty("loginPageShown", true);
        QTRY_VERIFY(shown("login"));
        QVERIFY(!shown("conversations"));
        screenshot("dark-login");
        // Nothing to go to or run before signing in: Ctrl+G, Ctrl+P and the key list do nothing.
        QObject *picker = window->findChild<QObject *>("picker");
        QVERIFY(picker);
        QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_P, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_F1);
        QTest::qWait(50);
        QVERIFY(!picker->property("visible").toBool());
        QVERIFY(!item("help")->isVisible());
        backend->setProperty("loginPageShown", false);
        backend->setProperty("state", 4);
        QTRY_VERIFY(shown("conversations"));
        // Signed in, Ctrl+G is back.
        QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier);
        QTRY_VERIFY(picker->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!picker->property("visible").toBool());
    }

    // --- start-up from the cache ---------------------------------------------------------------

    void whileConnectingTheCachedChatsShowAndTheBoxWaits()
    {
        selectChat("19:falcon@thread.v2", "Project Falcon");
        // The chat and the list keep their size whether the status shows or not (it floats).
        QTRY_VERIFY(!shown("statusLine"));
        const QSizeF chatBefore = item("chat")->size(), listBefore = item("conversations")->size();
        backend->setProperty("state", 3); // Connecting
        backend->setProperty("connectionStatus", "Loading profile...");
        QTRY_VERIFY(shown("statusLine"));
        QCOMPARE(item("chat")->size(), chatBefore);
        QCOMPARE(item("conversations")->size(), listBefore);
        // Over the bottom-left corner of the chat list's column, just above the bar at its bottom.
        QQuickItem *bar = item("statusBar");
        const QPointF corner = bar->mapToScene(QPointF(0, bar->height()));
        const qreal barTop = item("sidebarBar")->mapToScene(QPointF(0, 0)).y();
        QVERIFY2(corner.x() < 20 && corner.y() < barTop && barTop - corner.y() < 30,
                 qPrintable(QStringLiteral("ends at %1, the bar starts at %2").arg(corner.y()).arg(barTop)));
        QVERIFY(bar->mapToScene(QPointF(bar->width(), 0)).x() <= item("conversations")->width());
        QCOMPARE(item("statusLine")->property("text").toString(), QStringLiteral("Loading profile..."));
        QVERIFY(shown("conversations"));
        QVERIFY(shown("messageList")); // cached messages can be read
        QQuickItem *input = item("composerInput");
        QVERIFY(!input->isEnabled());
        QVERIFY(input->property("placeholderText").toString().startsWith(QStringLiteral("Connecting")));
        screenshot("dark-connecting");

        backend->setProperty("connectionStatus", "Offline: trying to connect again...");
        QTRY_COMPARE(item("statusLine")->property("text").toString(), QStringLiteral("Offline: trying to connect again..."));

        backend->setProperty("state", 4); // Connected, and the list fetched
        backend->setProperty("connectionStatus", "");
        QTRY_VERIFY(!shown("statusLine"));
        QVERIFY(input->isEnabled());
        QVERIFY(!input->property("placeholderText").toString().startsWith(QStringLiteral("Connecting")));
    }

    void anEndedSessionKeepsTheChatsAndAsksToSignInAgain()
    {
        backend->setProperty("calls", QVariantList());
        backend->setProperty("state", 1); // SignedOut
        backend->setProperty("sessionEnded", true);
        QTRY_VERIFY(shown("sessionBanner"));
        QVERIFY(shown("conversations"));
        QVERIFY(!shown("login"));
        QVERIFY(!item("composerInput")->isEnabled());
        screenshot("dark-session-ended");
        // Nothing opens on its own: only the banner's button starts the sign-in.
        QVERIFY(!backend->property("calls").toStringList().contains("startLogin"));
        QVERIFY(QMetaObject::invokeMethod(item("sessionBanner"), "action"));
        QVERIFY(backend->property("calls").toStringList().contains("startLogin"));

        backend->setProperty("state", 2); // WaitingForCode: the sign-in window is open
        QTRY_VERIFY(item("sessionBanner")->property("text").toString().contains(QStringLiteral("window")));
        QVERIFY(QMetaObject::invokeMethod(item("sessionBanner"), "action"));
        QVERIFY(backend->property("calls").toStringList().contains("cancelLogin"));

        backend->setProperty("sessionEnded", false);
        backend->setProperty("state", 4);
        QTRY_VERIFY(!shown("sessionBanner"));
    }
};

QTEST_MAIN(WindowTest)
#include "tst_window.moc"
