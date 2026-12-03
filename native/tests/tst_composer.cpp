// The message composer (qml/Composer.qml) in a QML engine with a stand-in backend:
// files wait as attachments until Enter, and never follow the user to another chat.
#include "markdownhighlighter.h"

#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QQuickStyle>
#include <QTemporaryDir>
#include <QtTest>

#include "preferences.h"
#include "theme.h"

class BackendStub : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool uploading READ uploading CONSTANT)
    Q_PROPERTY(double uploadProgress READ uploadProgress CONSTANT)
    Q_PROPERTY(QVariantList currentMembers READ currentMembers NOTIFY currentMembersChanged)
public:
    bool uploading() const { return false; }
    double uploadProgress() const { return -1; }
    QVariantList currentMembers() const { return members; }
    QVariantList members;
    void setMembers(const QVariantList &list) { members = list; emit currentMembersChanged(); }
signals:
    void currentMembersChanged();
    void picturesMessageDone(int id, bool sent);
public:

    Q_INVOKABLE void userTyping() {}
    Q_INVOKABLE bool clipboardHasImage() const { return hasImage; }
    Q_INVOKABLE QUrl stageClipboardImage() { calls << "stage"; return QUrl::fromLocalFile("/tmp/image-pasted.png"); }
    Q_INVOKABLE void sendAttachments(const QVariantList &urls, bool inThread)
    {
        QStringList list;
        for (const QVariant &u : urls) list << u.toString();
        calls << QStringLiteral("attachments(%1;%2)").arg(list.join(','), inThread ? "thread" : "chat");
    }
    Q_INVOKABLE void sendMessageWithMentions(const QString &text, const QVariantList &, bool) { calls << "mentions:" + text; }
    Q_INVOKABLE int sendWithPictures(const QString &text, const QVariantList &mentions, const QVariantList &pictures, bool inThread)
    {
        QStringList list;
        for (const QVariant &u : pictures) list << u.toString();
        calls << QStringLiteral("pictures(%1;%2;%3;%4 mentions)").arg(text, list.join(','), inThread ? "thread" : "chat").arg(mentions.size());
        return nextPictureMessage;
    }

    bool hasImage = false;
    int nextPictureMessage = 7; // what sendWithPictures answers; 0: it could not start
    QStringList calls; // what the composer asked the backend to do, in order
};

class ComposerTest : public QObject
{
    Q_OBJECT
    QTemporaryDir themeDir;
    Theme theme{themeDir.path()};
    Preferences preferences{themeDir.filePath("settings.ini")};
    QQmlEngine engine;
    BackendStub backend;
    QQuickWindow window;
    QQuickItem *composer = nullptr;
    QQmlComponent *component = nullptr;

    QVariantList attachments() const { return composer->property("attachments").toList(); }
    void add(const QStringList &urls)
    {
        QVariantList list;
        for (const QString &u : urls) list << QUrl(u);
        QVERIFY(QMetaObject::invokeMethod(composer, "addFiles", Q_ARG(QVariant, QVariant::fromValue(list))));
    }
    void typeInto(const QString &text) { QQuickItem *input = composer->findChild<QQuickItem *>("composerInput"); QVERIFY(input); input->setProperty("text", text); }

private slots:
    void initTestCase()
    {
        QQuickStyle::setStyle(QStringLiteral("Basic")); // as the app
        qmlRegisterType<MarkdownHighlighter>("OmaTeams", 1, 0, "MarkdownHighlighter");
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("preferences", &preferences);
        component = new QQmlComponent(&engine, QUrl::fromLocalFile(QStringLiteral(OMATEAMS_QML_DIR "/Composer.qml")));
        if (component->isError()) qWarning() << component->errors();
        QVERIFY2(component->isReady(), qPrintable(component->errorString()));
    }
    void cleanupTestCase() { delete component; }

    void init()
    {
        backend.calls.clear();
        backend.hasImage = false;
        backend.nextPictureMessage = 7;
        composer = qobject_cast<QQuickItem *>(component->create());
        QVERIFY(composer);
        composer->setParentItem(window.contentItem());
        composer->setWidth(600);
        window.resize(640, 200);
        window.show();
    }
    void cleanup() { delete composer; composer = nullptr; }

    // --- @mentions -------------------------------------------------------------------------

    QObject *mentionPopup() const
    {
        for (QObject *o : composer->findChildren<QObject *>())
            if (o->inherits("QQuickPopup") && o->property("candidates").isValid()) return o;
        return nullptr;
    }
    void typeKeys(const QString &keys)
    {
        for (QChar c : keys) QTest::keyClick(&window, c.toLatin1());
    }
    QStringList candidateNames() const
    {
        QStringList names;
        for (const QVariant &v : mentionPopup()->property("candidates").toList()) names << v.toMap().value("name").toString();
        return names;
    }

    void typingAtListsTheMembersWhoseNamesMatch()
    {
        backend.setMembers({QVariantMap{{"mri", "8:orgid:nisha"}, {"name", "Nisha Patel"}}, QVariantMap{{"mri", "8:orgid:bob"}, {"name", "Bob Smith"}}});
        composer->findChild<QQuickItem *>("composerInput")->forceActiveFocus();
        typeKeys("hi @");
        QTRY_VERIFY(mentionPopup()->property("opened").toBool());
        QCOMPARE(candidateNames(), (QStringList{"Nisha Patel", "Bob Smith"}));
        typeKeys("ni");
        QCOMPARE(candidateNames(), QStringList{"Nisha Patel"});
        // Tab takes the first, as a mention with its MRI.
        QTest::keyClick(&window, Qt::Key_Tab);
        QTRY_VERIFY(!mentionPopup()->property("opened").toBool());
        QCOMPARE(composer->findChild<QQuickItem *>("composerInput")->property("text").toString(), QStringLiteral("hi @Nisha Patel "));
        QCOMPARE(composer->property("mentions").toList().first().toMap().value("mri").toString(), QStringLiteral("8:orgid:nisha"));
        backend.setMembers({});
    }

    void membersThatComeInLaterAnswerAnAtTypedBefore()
    {
        // A channel's team roster arrives after the channel opens: the "@" already typed gets the popup then.
        backend.setMembers({});
        composer->findChild<QQuickItem *>("composerInput")->forceActiveFocus();
        typeKeys("@bo");
        QTest::qWait(50);
        QVERIFY(!mentionPopup()->property("opened").toBool());
        backend.setMembers({QVariantMap{{"mri", "8:orgid:nisha"}, {"name", "Nisha Patel"}}, QVariantMap{{"mri", "8:orgid:bob"}, {"name", "Bob Smith"}}});
        QTRY_VERIFY(mentionPopup()->property("opened").toBool());
        QCOMPARE(candidateNames(), QStringList{"Bob Smith"});
        backend.setMembers({});
    }

    // --- staging ----------------------------------------------------------------------------

    void filesWaitAsAttachmentsWithTheirNames()
    {
        add({"file:///home/me/My%20Report.pdf", "file:///home/me/photo.JPG"});
        const QVariantList list = attachments();
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[0].toMap().value("name").toString(), QStringLiteral("My Report.pdf"));
        QCOMPARE(list[0].toMap().value("image").toBool(), false);
        QCOMPARE(list[1].toMap().value("image").toBool(), true); // by extension, any case
        QVERIFY(backend.calls.isEmpty()); // nothing is sent yet
    }

    void theSameFileIsStagedOnce()
    {
        add({"file:///a/x.txt", "file:///a/x.txt"});
        add({"file:///a/x.txt", "file:///a/y.txt"});
        QCOMPARE(attachments().size(), 2);
    }

    void anAttachmentCanBeRemoved()
    {
        add({"file:///a/1.txt", "file:///a/2.txt", "file:///a/3.txt"});
        QVERIFY(QMetaObject::invokeMethod(composer, "removeAttachment", Q_ARG(QVariant, 1)));
        const QVariantList list = attachments();
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[0].toMap().value("name").toString(), QStringLiteral("1.txt"));
        QCOMPARE(list[1].toMap().value("name").toString(), QStringLiteral("3.txt"));
    }

    void changingChatOrThreadDropsTheAttachments()
    {
        composer->setProperty("target", "chat-a");
        add({"file:///a/1.txt"});
        QCOMPARE(attachments().size(), 1);
        composer->setProperty("target", "chat-a"); // same chat: kept
        QCOMPARE(attachments().size(), 1);
        composer->setProperty("target", "chat-b");
        QCOMPARE(attachments().size(), 0);
    }

    // --- code blocks ------------------------------------------------------------------------

    QQuickItem *input() const { return composer->findChild<QQuickItem *>("composerInput"); }
    void focusInput()
    {
        QTRY_VERIFY(window.isExposed());
        window.requestActivate();
        QMetaObject::invokeMethod(composer, "focusInput");
        QTRY_VERIFY(input()->hasActiveFocus());
    }

    void theCodeButtonPutsTheSelectedLinesInABlock()
    {
        typeInto("before\nls -la\ncat x\nafter");
        // "ls" to "ca": the two whole lines go in, the fences on lines of their own.
        const QString text = input()->property("text").toString();
        QVERIFY(QMetaObject::invokeMethod(input(), "select", Q_ARG(int, int(text.indexOf("ls"))), Q_ARG(int, int(text.indexOf("cat") + 2))));
        QVERIFY(QMetaObject::invokeMethod(composer, "insertCodeBlock"));
        QCOMPARE(input()->property("text").toString(), QStringLiteral("before\n```\nls -la\ncat x\n```\nafter"));
    }

    void withNothingSelectedAnEmptyBlockStartsAtTheCursor()
    {
        typeInto("look:");
        input()->setProperty("cursorPosition", 5);
        QVERIFY(QMetaObject::invokeMethod(composer, "insertCodeBlock"));
        QCOMPARE(input()->property("text").toString(), QStringLiteral("look:\n```\n\n```"));
        QCOMPARE(input()->property("cursorPosition").toInt(), 10); // on the empty line inside
        QVERIFY(composer->property("visible").toBool());
        QVariant inside;
        QVERIFY(QMetaObject::invokeMethod(composer, "inCodeBlock", Q_RETURN_ARG(QVariant, inside)));
        QVERIFY(inside.toBool());
    }

    void enterInsideACodeBlockAddsALineAndCtrlEnterSends()
    {
        focusInput();
        QSignalSpy sent(composer, SIGNAL(send(QString)));
        // Ctrl+Shift+C starts a block; Enter in it adds a line, not a message.
        QTest::keyClick(&window, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(input()->property("text").toString(), QStringLiteral("```\n\n```"));
        for (const char c : QByteArray("ls")) QTest::keyClick(&window, c);
        QTest::keyClick(&window, Qt::Key_Return);
        QCOMPARE(sent.count(), 0);
        QCOMPARE(input()->property("text").toString(), QStringLiteral("```\nls\n\n```"));
        // Ctrl+Enter sends from anywhere.
        QTest::keyClick(&window, Qt::Key_Return, Qt::ControlModifier);
        QCOMPARE(sent.count(), 1);
        QCOMPARE(sent.first().first().toString(), QStringLiteral("```\nls\n\n```"));
        // Outside a block Enter sends, as before.
        typeInto("hi");
        input()->setProperty("cursorPosition", 2);
        QTest::keyClick(&window, Qt::Key_Return);
        QCOMPARE(sent.count(), 2);
    }

    void theButtonsAndSendAreInsideTheCard()
    {
        QQuickItem *card = composer->findChild<QQuickItem *>("composerCard");
        QVERIFY(card);
        const QRectF frame(card->mapToScene(QPointF(0, 0)), card->size());
        for (const char *name : {"composerInput", "composerEmojiButton", "codeBlockButton", "sendButton"}) {
            QQuickItem *i = composer->findChild<QQuickItem *>(name);
            QVERIFY2(i && i->isVisible(), name);
            const QRectF r(i->mapToScene(QPointF(0, 0)), i->size());
            QVERIFY2(frame.contains(r), qPrintable(QString("%1 outside the card").arg(name)));
        }
        // Text first, Send last.
        QVERIFY(composer->findChild<QQuickItem *>("composerInput")->mapToScene(QPointF(0, 0)).x()
                < composer->findChild<QQuickItem *>("sendButton")->mapToScene(QPointF(0, 0)).x());
    }

    // --- sending ----------------------------------------------------------------------------

    void enterWithOnlyFilesSendsThem()
    {
        add({"file:///a/1.txt", "file:///a/2.pdf"});
        QSignalSpy sent(composer, SIGNAL(send(QString)));
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        QCOMPARE(sent.count(), 0); // no text, no message
        QCOMPARE(backend.calls, QStringList{"attachments(file:///a/1.txt,file:///a/2.pdf;chat)"});
        QCOMPARE(attachments().size(), 0);
    }

    // Teams sends text and a pasted picture as one message: so does the box, the pictures after the text.
    void textAndPicturesGoAsOneMessage()
    {
        add({"file:///a/1.png", "file:///a/notes.txt", "file:///a/2.jpg"});
        typeInto("look at these");
        QSignalSpy sent(composer, SIGNAL(send(QString)));
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        QCOMPARE(sent.count(), 0); // not a message of its own
        QCOMPARE(backend.calls, QStringList{"pictures(look at these;file:///a/1.png,file:///a/2.jpg;chat;0 mentions)"});
        // Until it is on its way the box keeps everything, and Enter does not send it twice.
        QCOMPARE(input()->property("text").toString(), QStringLiteral("look at these"));
        QCOMPARE(attachments().size(), 3);
        QVERIFY(composer->property("sending").toBool());
        QVERIFY(input()->property("readOnly").toBool());
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        QCOMPARE(backend.calls.size(), 1);
        emit backend.picturesMessageDone(6, true); // another send's: not this box's
        QCOMPARE(attachments().size(), 3);
        // Sent: the other files follow, and the box is emptied.
        emit backend.picturesMessageDone(7, true);
        QCOMPARE(backend.calls, (QStringList{"pictures(look at these;file:///a/1.png,file:///a/2.jpg;chat;0 mentions)", "attachments(file:///a/notes.txt;chat)"}));
        QCOMPARE(input()->property("text").toString(), QString());
        QCOMPARE(attachments().size(), 0);
        QVERIFY(!composer->property("sending").toBool());
    }

    void onlyPicturesGoAsOneMessageWithoutText()
    {
        add({"file:///a/1.png", "file:///a/2.png"});
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        QCOMPARE(backend.calls, QStringList{"pictures(;file:///a/1.png,file:///a/2.png;chat;0 mentions)"});
    }

    void mentionsGoWithThePictures()
    {
        composer->setProperty("mentions", QVariantList{QVariantMap{{"mri", "8:orgid:bob"}, {"name", "Bob Smith"}}});
        add({"file:///a/1.png"});
        typeInto("@Bob Smith see");
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        QCOMPARE(backend.calls, QStringList{"pictures(@Bob Smith see;file:///a/1.png;chat;1 mentions)"});
    }

    void whatCouldNotBeSentStaysInTheBox()
    {
        add({"file:///a/1.png"});
        typeInto("hello");
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        emit backend.picturesMessageDone(7, false); // an upload failed
        QCOMPARE(input()->property("text").toString(), QStringLiteral("hello"));
        QCOMPARE(attachments().size(), 1);
        QVERIFY(!composer->property("sending").toBool()); // Enter tries again
        backend.nextPictureMessage = 0; // a picture that cannot be read: it does not even start
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        QCOMPARE(input()->property("text").toString(), QStringLiteral("hello"));
        QCOMPARE(attachments().size(), 1);
        QVERIFY(!composer->property("sending").toBool());
    }

    void inAThreadThePicturesGoToTheThread()
    {
        composer->setProperty("inThread", true);
        add({"file:///a/1.png"});
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        QCOMPARE(backend.calls, QStringList{"pictures(;file:///a/1.png;thread;0 mentions)"});
    }

    void leavingTheChatWhilePicturesUploadEmptiesTheBox()
    {
        composer->setProperty("target", "chat-a");
        add({"file:///a/1.png"});
        typeInto("hello");
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        composer->setProperty("target", "chat-b"); // the message still goes to chat-a
        QCOMPARE(input()->property("text").toString(), QString());
        QCOMPARE(attachments().size(), 0);
        QVERIFY(!composer->property("sending").toBool());
        emit backend.picturesMessageDone(7, true);
        QCOMPARE(backend.calls.size(), 1); // nothing more from chat-b's box
    }

    void textGoesFirstThenTheAttachments()
    {
        add({"file:///a/1.txt"});
        typeInto("see attached");
        QSignalSpy sent(composer, SIGNAL(send(QString)));
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        QCOMPARE(sent.count(), 1);
        QCOMPARE(sent[0].at(0).toString(), QStringLiteral("see attached"));
        QCOMPARE(backend.calls, QStringList{"attachments(file:///a/1.txt;chat)"});
        QCOMPARE(composer->findChild<QQuickItem *>("composerInput")->property("text").toString(), QString()); // field cleared too
    }

    void inAThreadTheAttachmentsGoToTheThread()
    {
        composer->setProperty("inThread", true);
        add({"file:///a/1.txt"});
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        QCOMPARE(backend.calls, QStringList{"attachments(file:///a/1.txt;thread)"});
    }

    void enterWithNothingDoesNothing()
    {
        QSignalSpy sent(composer, SIGNAL(send(QString)));
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        typeInto("   ");
        QVERIFY(QMetaObject::invokeMethod(composer, "submit"));
        QCOMPARE(sent.count(), 0);
        QVERIFY(backend.calls.isEmpty());
    }

    // --- keyboard ---------------------------------------------------------------------------

    void escapeDiscardsTheAttachments()
    {
        add({"file:///a/1.txt"});
        QTRY_VERIFY(window.isExposed());
        QTest::keyClick(&window, Qt::Key_Escape);
        QCOMPARE(attachments().size(), 0);
        QVERIFY(backend.calls.isEmpty()); // discarded, not sent
    }

    void aPastedPictureBecomesAnAttachment()
    {
        backend.hasImage = true;
        add({"file:///a/1.txt"}); // gives the field the focus
        QTRY_VERIFY(window.isExposed());
        QTest::keyClick(&window, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(backend.calls, QStringList{"stage"});
        const QVariantList list = attachments();
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[1].toMap().value("name").toString(), QStringLiteral("image-pasted.png"));
        QCOMPARE(list[1].toMap().value("image").toBool(), true);
    }

    // --- looks ------------------------------------------------------------------------------

    void theAttachmentsAreDrawn()
    {
        QTemporaryDir dir;
        QImage picture(200, 120, QImage::Format_RGB32);
        picture.fill(QColor(0x3d, 0xae, 0xe9));
        const QString imagePath = dir.filePath("holiday photo.png");
        QVERIFY(picture.save(imagePath));
        QFile pdf(dir.filePath("Contract 2026.pdf"));
        QVERIFY(pdf.open(QIODevice::WriteOnly));
        add({QUrl::fromLocalFile(imagePath).toString(), QUrl::fromLocalFile(pdf.fileName()).toString()});
        typeInto("Here are the files");
        window.resize(640, 140);
        QTRY_VERIFY(window.isExposed());
        QTest::qWait(300); // layout and the thumbnail load
        const QImage shot = window.grabWindow();
        QVERIFY(!shot.isNull());
        // The attachments take room above the text field.
        QQuickItem *input = composer->findChild<QQuickItem *>("composerInput");
        QVERIFY(input->mapToItem(composer, QPointF(0, 0)).y() > 20);
        if (const QByteArray out = qgetenv("OMATEAMS_TEST_SCREENSHOT"); !out.isEmpty()) shot.save(QString::fromLocal8Bit(out));
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");
    QGuiApplication app(argc, argv);
    ComposerTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_composer.moc"
