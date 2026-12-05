// The list models behind the interface (src/models.cpp): ordering, updates, signals.
#include "models.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QtTest>

namespace {
ConversationItem conversation(const QString &id, qint64 lastActivity, bool pinned = false, bool unread = false)
{
    ConversationItem c;
    c.id = id; c.title = id; c.lastActivity = lastActivity; c.pinned = pinned; c.unread = unread;
    return c;
}
MessageItem message(const QString &id, qint64 timestamp, bool mine = false, const QString &content = QStringLiteral("hi"))
{
    MessageItem m;
    m.id = id; m.timestamp = timestamp; m.mine = mine; m.content = content;
    return m;
}
QStringList ids(const QAbstractItemModel &model, int role)
{
    QStringList out;
    for (int i = 0; i < model.rowCount(); ++i) out << model.index(i, 0).data(role).toString();
    return out;
}
}

class ModelsTest : public QObject
{
    Q_OBJECT
private slots:
    void conversationsSortPinnedFirstThenNewest()
    {
        ConversationModel m;
        m.setItems({conversation("old", 100), conversation("pinned", 50, true), conversation("new", 200)});
        QCOMPARE(ids(m, ConversationModel::IdRole), QStringList({"pinned", "new", "old"}));
        QCOMPARE(m.rowCount(), 3);
        QVERIFY(m.find("old"));
        QVERIFY(!m.find("missing"));
        QVERIFY(!m.data(m.index(7), ConversationModel::IdRole).isValid());
    }

    void conversationUpsertMovesAnExistingRow()
    {
        ConversationModel m;
        m.setItems({conversation("a", 300), conversation("b", 200), conversation("c", 100)});
        QSignalSpy inserted(&m, &QAbstractItemModel::rowsInserted);
        m.upsert(conversation("c", 400));
        QCOMPARE(ids(m, ConversationModel::IdRole), QStringList({"c", "a", "b"}));
        QCOMPARE(inserted.count(), 1);
        m.upsert(conversation("d", 250));
        QCOMPARE(ids(m, ConversationModel::IdRole), QStringList({"c", "a", "d", "b"}));
    }

    void conversationFlagsPinToTheTopAndMute()
    {
        ConversationModel m;
        m.setItems({conversation("a", 300), conversation("b", 200)});
        m.setFlags("b", true, true);
        QCOMPARE(ids(m, ConversationModel::IdRole), QStringList({"b", "a"}));
        QCOMPARE(m.index(0).data(ConversationModel::PinnedRole).toBool(), true);
        QCOMPARE(m.index(0).data(ConversationModel::MutedRole).toBool(), true);
        m.setFlags("b", true, true); // unchanged: no move
        QCOMPARE(ids(m, ConversationModel::IdRole), QStringList({"b", "a"}));
    }

    void conversationUnreadCountAndSignals()
    {
        ConversationModel m;
        m.setItems({conversation("a", 300), conversation("b", 200, false, true)});
        QCOMPARE(m.unreadCount(), 1);
        QSignalSpy changed(&m, &QAbstractItemModel::dataChanged);
        m.setUnread("a", true);
        QCOMPARE(m.unreadCount(), 2);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.first().at(2).value<QList<int>>(), QList<int>{ConversationModel::UnreadRole});
        m.setUnread("a", true); // already unread: no signal
        QCOMPARE(changed.count(), 1);
        m.setTitle("a", "Renamed");
        m.setPeer("a", "8:orgid:x");
        QCOMPARE(m.find("a")->title, QStringLiteral("Renamed"));
        QCOMPARE(m.index(0).data(ConversationModel::PeerRole).toString(), QStringLiteral("8:orgid:x"));
        m.remove("a");
        QCOMPARE(m.rowCount(), 1);
        QCOMPARE(m.unreadCount(), 1);
    }

    void aChatWeAreNotInIsReadForGood()
    {
        ConversationModel m;
        m.setItems({conversation("a", 300, false, true), conversation("b", 200, false, true)});
        QCOMPARE(m.unreadCount(), 2);
        QSignalSpy changed(&m, &QAbstractItemModel::dataChanged);

        m.setNotMember("a");

        QCOMPARE(m.unreadCount(), 1); // "a" can never be read: it is no longer unread
        QVERIFY(m.find("a")->notMember);
        QVERIFY(!m.find("a")->unread);
        QVERIFY(!m.find("b")->notMember);
        QCOMPARE(m.index(0).data(ConversationModel::NotMemberRole).toBool(), true);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.first().at(2).value<QList<int>>(), QList<int>({ConversationModel::NotMemberRole, ConversationModel::UnreadRole}));

        m.setNotMember("a"); // known already: no signal
        QCOMPARE(changed.count(), 1);
        m.setNotMember("nobody"); // not in the list: nothing happens
        QCOMPARE(changed.count(), 1);
    }

    void conversationFilterByTitleAndUnread()
    {
        ConversationModel m;
        m.setItems({conversation("Alice", 300, false, true), conversation("Albert", 200), conversation("Bob", 100, false, true)});
        ConversationFilter f;
        f.setSourceModel(&m);
        f.setFilterRole(ConversationModel::TitleRole);
        f.setFilterCaseSensitivity(Qt::CaseInsensitive);
        f.setFilterFixedString("al");
        QCOMPARE(f.rowCount(), 2);
        f.setUnreadOnly(true);
        QCOMPARE(ids(f, ConversationModel::IdRole), QStringList({"Alice"}));
        f.setFilterFixedString(QString());
        QCOMPARE(ids(f, ConversationModel::IdRole), QStringList({"Alice", "Bob"}));
        f.setUnreadOnly(false);
        QCOMPARE(f.rowCount(), 3);
    }

    void messagesMergeAddsNewerAndUpdatesShown()
    {
        MessageModel m;
        MessageItem shown = message("200", 200);
        shown.replyCount = 3;
        m.setItems({shown, message("100", 100)});
        QSignalSpy changed(&m, &QAbstractItemModel::dataChanged);
        MessageItem edited = message("200", 200, false, "edited");
        edited.edited = true;
        edited.reactions = {QVariantMap{{"key", "like"}}};
        m.merge({message("300", 300), edited, message("50", 50)}); // 50 is older: history paging, not merged
        QCOMPARE(ids(m, MessageModel::IdRole), QStringList({"300", "200", "100"}));
        const MessageItem *row = m.find("200");
        QCOMPARE(row->content, QStringLiteral("edited"));
        QVERIFY(row->edited);
        QCOMPARE(row->replyCount, 3); // kept: replies are counted by the thread, not the page
        QCOMPARE(row->reactions.size(), 1);
        QCOMPARE(changed.count(), 2); // content, then reactions
        m.merge({message("300", 300)}); // nothing new: no change
        QCOMPARE(m.rowCount(), 3);
    }

    void aChannelPostWithANewReplyMovesToTheNewestByOneMove()
    {
        // Teams' order for a channel: by activity (the newest reply). A reply to the oldest post
        // moves it to the newest end with a single row move: no reset, the view keeps its place.
        MessageModel m;
        auto post = [](const QString &id, qint64 ts) { MessageItem p = message(id, ts); p.rootId = id; p.activity = ts; return p; };
        m.setItems({post("300", 300), post("200", 200), post("100", 100)});
        QSignalSpy moved(&m, &QAbstractItemModel::rowsMoved);
        QSignalSpy reset(&m, &QAbstractItemModel::modelReset);
        m.setActivity("100", 400);
        m.keepActivityOrder();
        QCOMPARE(ids(m, MessageModel::IdRole), QStringList({"100", "300", "200"}));
        QCOMPARE(moved.count(), 1);
        QCOMPARE(reset.count(), 0);
        // In order already: nothing moves.
        m.keepActivityOrder();
        QCOMPARE(moved.count(), 1);
        // A fresh page with a post older by its own time but newest by activity is added, not skipped.
        MessageItem late = post("50", 50);
        late.activity = 500;
        m.merge({late});
        QCOMPARE(ids(m, MessageModel::IdRole).first(), QStringLiteral("50"));
    }

    void messagesAppendOlderSkipsKnownIds()
    {
        MessageModel m;
        m.setItems({message("200", 200), message("100", 100)});
        m.appendOlder({message("100", 100), message("90", 90), message("80", 80)});
        QCOMPARE(ids(m, MessageModel::IdRole), QStringList({"200", "100", "90", "80"}));
        m.appendOlder({message("80", 80)});
        QCOMPARE(m.rowCount(), 4);
    }

    void messagesSeenLineUnderNewestOwnMessage()
    {
        MessageModel m;
        m.setItems({message("400", 400), message("300", 300, true), message("250", 250, true)});
        m.setReadHorizons({300, 250, 350});
        QCOMPARE(m.find("300")->seenCount, 2); // two members reached id 300
        QCOMPARE(m.find("300")->seenTotal, 3);
        QCOMPARE(m.find("250")->seenCount, -1); // only the newest own message shows it
        QCOMPARE(m.find("400")->seenCount, -1);
        QCOMPARE(m.index(1).data(MessageModel::SeenCountRole).toInt(), 2);
        m.setItems({}); // another conversation: horizons forgotten
        m.setItems({message("1", 1, true)});
        QCOMPARE(m.find("1")->seenTotal, 0);
    }

    void myNewestMessageInAChatHasItsMarkBeforeTheReadPositionsCome()
    {
        // In a chat my newest message carries its mark from the start, "sent" (0) until the read
        // positions arrive, so the mark's place is there before them; a channel has none.
        MessageModel m;
        m.setItems({message("400", 400), message("300", 300, true), message("250", 250, true)});
        QCOMPARE(m.find("300")->seenCount, -1); // not a chat (yet)
        QSignalSpy changed(&m, &MessageModel::dataChanged);
        m.setTracksReads(true);
        QCOMPARE(m.find("300")->seenCount, 0);
        QCOMPARE(m.find("300")->seenTotal, 0);
        QCOMPARE(m.find("250")->seenCount, -1);
        QCOMPARE(m.find("400")->seenCount, -1);
        QVERIFY(changed.count() > 0);
        m.setReadHorizons({300, 250});
        QCOMPARE(m.find("300")->seenCount, 1);
        QCOMPARE(m.find("300")->seenTotal, 2);
        m.setItems({});
        m.setTracksReads(false); // a channel
        m.setItems({message("2", 2, true)});
        QCOMPARE(m.find("2")->seenCount, -1);
    }

    void messagesReplyCountAndReactions()
    {
        MessageModel m;
        m.setItems({message("1", 1)});
        QSignalSpy changed(&m, &QAbstractItemModel::dataChanged);
        m.setReplyCount("1", 2);
        m.setReplyCount("1", 2);
        m.setReactions("1", {QVariantMap{{"key", "heart"}}});
        QCOMPARE(changed.count(), 2);
        QCOMPARE(m.index(0).data(MessageModel::ReplyCountRole).toInt(), 2);
        QCOMPARE(m.index(0).data(MessageModel::ReactionsRole).toList().size(), 1);
        QCOMPARE(m.roleNames().value(MessageModel::RichTextRole), QByteArray("richText"));
    }

    void channelsUpdateActivity()
    {
        ChannelModel m;
        ChannelItem general; general.id = "19:g@thread.tacv2"; general.name = "General"; general.general = true;
        ChannelItem dev; dev.id = "19:d@thread.tacv2"; dev.name = "Dev";
        m.setItems({general, dev});
        QSignalSpy changed(&m, &QAbstractItemModel::dataChanged);
        m.updateActivity(dev.id, 500, true);
        m.updateActivity(dev.id, 500, true);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(m.find(dev.id)->lastActivity, qint64(500));
        QCOMPARE(m.index(1).data(ChannelModel::UnreadRole).toBool(), true);
        QCOMPARE(m.index(0).data(ChannelModel::GeneralRole).toBool(), true);
        QVERIFY(!m.find("nope"));
    }

    void activitySortsNewestFirstAndMarksRead()
    {
        ActivityModel m;
        ActivityItem a; a.id = "a"; a.timestamp = 100;
        ActivityItem b; b.id = "b"; b.timestamp = 300;
        ActivityItem c; c.id = "c"; c.timestamp = 200; c.read = true;
        m.setItems({a, b, c});
        QCOMPARE(ids(m, ActivityModel::IdRole), QStringList({"b", "c", "a"}));
        QCOMPARE(m.unreadCount(), 2);
        QSignalSpy changed(&m, &QAbstractItemModel::dataChanged);
        m.markAllRead();
        QCOMPARE(m.unreadCount(), 0);
        QCOMPARE(changed.count(), 1);
        m.markAllRead();
        QCOMPARE(changed.count(), 1);
    }

    void calendarAllDayAndTimeRange()
    {
        CalendarModel m;
        CalendarEvent allDay;
        allDay.id = "1"; allDay.iCalUid = "u1";
        allDay.start = QDateTime(QDate(2026, 11, 13), QTime(0, 0));
        allDay.end = QDateTime(QDate(2026, 11, 14), QTime(0, 0));
        CalendarEvent meeting;
        meeting.id = "2"; meeting.iCalUid = "u2";
        meeting.start = QDateTime(QDate(2026, 11, 13), QTime(10, 0));
        meeting.end = QDateTime(QDate(2026, 11, 13), QTime(10, 30));
        m.setItems({allDay, meeting});
        QCOMPARE(m.index(0).data(CalendarModel::AllDayRole).toBool(), true);
        QCOMPARE(m.index(1).data(CalendarModel::AllDayRole).toBool(), false);
        QVERIFY(m.index(1).data(CalendarModel::TimeRangeRole).toString().contains(QStringLiteral(" – ")));
        QVERIFY(m.index(1).data(CalendarModel::DayRole).toString().contains(QStringLiteral("13")));
        QSignalSpy changed(&m, &QAbstractItemModel::dataChanged);
        m.setMyResponse("u2", "Accepted");
        QCOMPARE(changed.count(), 1);
        QCOMPARE(m.index(1).data(CalendarModel::MyResponseRole).toString(), QStringLiteral("Accepted"));
        QCOMPARE(m.items().size(), 2);
    }

    void calendarNowRole()
    {
        CalendarModel m;
        CalendarEvent e;
        e.id = "1";
        e.start = QDateTime::currentDateTime().addSecs(-600);
        e.end = QDateTime::currentDateTime().addSecs(600);
        CalendarEvent past = e;
        past.id = "2"; past.start = e.start.addDays(-1); past.end = e.end.addDays(-1);
        m.setItems({e, past});
        QCOMPARE(m.index(0).data(CalendarModel::NowRole).toBool(), true);
        QCOMPARE(m.index(1).data(CalendarModel::NowRole).toBool(), false);
    }

    void aPendingQuoteIsPickedFromItsOwnListAndUsedOnce()
    {
        // Backend keeps one quote for the chat and one for the thread, each picked from its own list:
        // a thread's reply is not in the chat's list, so the chat's quote could never pick it.
        MessageItem reply = message("r2", 200, false, QStringLiteral("Shipped\n   it, <b>finally</b>."));
        reply.from = QStringLiteral("Grace Hopper");
        reply.fromId = QStringLiteral("8:orgid:grace");
        MessageModel chat, thread;
        chat.setItems({message("r1", 100)});
        thread.setItems({reply, message("r1", 100)});

        PendingQuote quote;
        QVERIFY(!quote.pick(chat, "r2"));
        QVERIFY(quote.isEmpty());
        QVERIFY(quote.pick(thread, "r2"));
        QCOMPARE(quote.id, QStringLiteral("r2"));
        QCOMPARE(quote.who, QStringLiteral("Grace Hopper"));
        QCOMPARE(quote.mri, QStringLiteral("8:orgid:grace"));
        QCOMPARE(quote.text, QStringLiteral("Shipped it, <b>finally</b>.")); // on one line; escaped when sent
        QVERIFY(!quote.pick(thread, "missing"));
        QCOMPARE(quote.id, QStringLiteral("r2")); // a message not there leaves the quote as it was

        // Taken for the message sent: Teams' reply blockquote, and nothing left to send twice.
        const QString html = quote.take();
        QVERIFY(html.startsWith(QStringLiteral("<blockquote itemscope=\"\" itemtype=\"http://schema.skype.com/Reply\" itemid=\"r2\">")));
        QVERIFY(html.contains(QStringLiteral("itemid=\"8:orgid:grace\">Grace Hopper</strong>")));
        QVERIFY(html.contains(QStringLiteral("<p itemprop=\"preview\">Shipped it, &lt;b&gt;finally&lt;/b&gt;.</p>")));
        QVERIFY(quote.isEmpty());
        QCOMPARE(quote.take(), QString());

        // Teams' preview stops at 200 characters.
        thread.setItems({message("long", 300, false, QString(250, QLatin1Char('x')))});
        QVERIFY(quote.pick(thread, "long"));
        QCOMPARE(quote.text.size(), 200);
    }

    void aQuotedPictureIsACameraInThePreview()
    {
        // Teams draws no quote card when the preview is empty, so a reply to a message that is only
        // a picture lost its quote. Teams writes each picture as a camera (OST docs/spec/messages-and-composer.md).
        MessageItem picture = message("p1", 100, true, QString());
        picture.from = QStringLiteral("Me");
        picture.fromId = QStringLiteral("8:orgid:me");
        picture.images = {QStringLiteral("https://as-api.asm.skype.com/v1/objects/0-a/views/imgo")};
        MessageItem both = message("p2", 200, true, QStringLiteral("Now it's me doing it."));
        both.images = picture.images;
        MessageModel chat;
        chat.setItems({both, picture});

        PendingQuote quote;
        QVERIFY(quote.pick(chat, "p1"));
        QCOMPARE(quote.text, QString::fromUtf8("📷"));
        QVERIFY(quote.take().contains(QString::fromUtf8("<p itemprop=\"preview\">📷</p>")));
        QVERIFY(quote.pick(chat, "p2"));
        QCOMPARE(quote.text, QString::fromUtf8("Now it's me doing it. 📷"));
    }

    void aQuoteNamesTheQuotedMessageInTheProperties()
    {
        // Teams sends the quoted message in properties.qtdMsgs too, a JSON string (OST src/api/messages.rs).
        MessageItem quoted = message("1796419266990", 100, false, QStringLiteral("hi"));
        quoted.fromId = QStringLiteral("8:orgid:sean");
        MessageModel chat;
        chat.setItems({quoted});
        PendingQuote quote;
        QVERIFY(quote.pick(chat, "1796419266990"));
        QJsonObject properties{{QStringLiteral("mentions"), QStringLiteral("[]")}};
        QVERIFY(quote.take(&properties).startsWith(QStringLiteral("<blockquote")));
        QCOMPARE(properties.value(QStringLiteral("mentions")).toString(), QStringLiteral("[]")); // kept
        const QJsonArray quotes = QJsonDocument::fromJson(properties.value(QStringLiteral("qtdMsgs")).toString().toUtf8()).array();
        QCOMPARE(quotes.size(), 1);
        const QJsonObject q = quotes.first().toObject();
        QCOMPARE(q.value(QStringLiteral("messageId")).toString(), QStringLiteral("1796419266990"));
        QCOMPARE(q.value(QStringLiteral("sender")).toString(), QStringLiteral("8:orgid:sean"));
        QCOMPARE(q.value(QStringLiteral("time")).toInteger(), 1796419266990LL);
        QVERIFY(q.contains(QStringLiteral("replyChainId")) && q.value(QStringLiteral("replyChainId")).isNull());

        // Nothing pending: the properties stay as they were.
        QJsonObject untouched;
        QCOMPARE(quote.take(&untouched), QString());
        QVERIFY(untouched.isEmpty());
    }

    void aFreshPageReachesWhatIsShownOrLeavesAGap()
    {
        // Start-up shows the saved rows; the live newest page is merged into them when it reaches back
        // to them, and replaces them only when more came than a page holds (a gap between).
        MessageModel model;
        model.setItems({message("s3", 300), message("s2", 200), message("s1", 100)});
        QVERIFY(model.reaches({message("n5", 500), message("n4", 400), message("s3", 300)}));  // overlaps
        QVERIFY(model.reaches({message("n5", 500), message("n4", 400), message("x", 250)}));   // reaches past the newest
        QVERIFY(model.reaches({message("n4", 400), message("n3", 300)}));                     // meets it
        QVERIFY(!model.reaches({message("n6", 600), message("n5", 500), message("n4", 400)})); // a gap
        QVERIFY(!model.reaches({}));
        QVERIFY(!MessageModel().reaches({message("n4", 400)}));
    }

    void goToChatListsChatsAndChannelsNewestFirst()
    {
        // Ctrl+G: every chat and channel, newest activity first; a channel as "Team › Channel" and once,
        // though it is also among the chats; a chat we are no longer in is left out.
        ConversationModel chats;
        ConversationItem ada = conversation("19:ada", 500);
        ada.title = "Ada Lovelace"; ada.type = "oneToOne";
        ConversationItem falcon = conversation("19:falcon", 300);
        falcon.title = "Project Falcon"; falcon.type = "chat";
        ConversationItem standup = conversation("19:standup", 100);
        standup.title = "Standup"; standup.type = "meeting";
        ConversationItem shown = conversation("19:general", 400);
        shown.title = "Engineering › General"; shown.type = "channel";
        ConversationItem gone = conversation("19:gone", 600);
        gone.title = "Left this one"; gone.notMember = true;
        chats.setItems({gone, ada, shown, falcon, standup});
        ChannelModel channels;
        ChannelItem general;
        general.id = "19:general"; general.name = "General"; general.teamName = "Engineering"; general.lastActivity = 400;
        ChannelItem releases;
        releases.id = "19:releases"; releases.name = "Releases"; releases.teamName = "Engineering"; releases.lastActivity = 200;
        channels.setItems({general, releases});

        const QVariantList targets = goToTargets(chats, channels);
        QStringList names, ids;
        for (const QVariant &t : targets) { names << t.toMap().value("name").toString(); ids << t.toMap().value("id").toString(); }
        QCOMPARE(names, QStringList({"Ada Lovelace", "Engineering › General", "Project Falcon", "Engineering › Releases", "Standup"}));
        QCOMPARE(ids.count("19:general"), 1);
        QVERIFY(!ids.contains("19:gone"));
        QCOMPARE(targets[0].toMap().value("detail").toString(), QStringLiteral("Chat"));
        QCOMPARE(targets[1].toMap().value("detail").toString(), QStringLiteral("Channel"));
        QCOMPARE(targets[2].toMap().value("detail").toString(), QStringLiteral("Group chat"));
        QCOMPARE(targets[4].toMap().value("detail").toString(), QStringLiteral("Meeting chat"));
    }

    void aClickedQuoteGoesWhereItsMessageIsShown()
    {
        // From the thread pane, a message of the open thread scrolls the thread; a message the chat
        // shows scrolls the chat, with nothing reloaded; anything else is looked up in the database.
        MessageModel chat, thread;
        chat.setItems({message("m2", 200), message("p1", 100)});
        thread.setItems({message("r1", 150), message("p1", 100)});
        QCOMPARE(quoteTarget(chat, thread, "r1", true), QuoteTarget::Thread);
        QCOMPARE(quoteTarget(chat, thread, "p1", true), QuoteTarget::Thread); // the thread's post, in the thread
        QCOMPARE(quoteTarget(chat, thread, "m2", true), QuoteTarget::Chat);
        QCOMPARE(quoteTarget(chat, thread, "m2", false), QuoteTarget::Chat);
        QCOMPARE(quoteTarget(chat, thread, "r1", false), QuoteTarget::Store); // the chat's click: the jump opens the thread
        QCOMPARE(quoteTarget(chat, thread, "old", false), QuoteTarget::Store);
        QCOMPARE(quoteTarget(chat, thread, "old", true), QuoteTarget::Store);
        QCOMPARE(quoteTarget(chat, thread, "", false), QuoteTarget::Store);
    }
};

QTEST_GUILESS_MAIN(ModelsTest)
#include "tst_models.moc"
