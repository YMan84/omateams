// OmaTeams' desktop notifications (src/notifier.*), sent to omawarp's RecordingSender instead of
// Omarchy's helper: what each card says, the command a click or a button starts (OmaTeams again,
// with a request the open window understands, StartRequest), text from Teams as it is in the headline
// and body (escaped once, by omawarp's sender) and only after OmaTeams' own words in a command, the
// person's photo, and the incoming call's card going away when the call is answered or declined, or
// turning into "Missed call".
#include "models.h"
#include "notifier.h"
#include "omawarptest.h"
#include "startrequest.h"

#include <QtTest>

namespace {
const QString kProgram = QStringLiteral("/usr/bin/omateams");
const QString kCall = QStringLiteral("3f2504e0-4f89-11d3-9a0c-0305e82c3301");

// What a button's command makes the started OmaTeams ask: its words, then the card's outside text.
QStringList requestOf(const QStringList &command, const QStringList &with = {})
{
    return StartRequest::fromArguments(command + with);
}

// A sender whose cards get their ids only when the test says so, as the shell's come a moment later.
class SlowSender : public CardSender
{
public:
    void send(const Card &card, std::function<void(uint)> done = {}) override
    {
        cards << card;
        pending << done;
    }
    void answer(uint id) { if (auto done = pending.takeFirst()) done(id); }
    QList<Card> cards;
    QList<std::function<void(uint)>> pending;
};
}

class NotifierTest : public QObject
{
    Q_OBJECT
private slots:
    void aMessagesCardOpensItsChatThroughOmaTeams()
    {
        OmawarpTest::RecordingSender sender;
        Notifier notifier(&sender, kProgram);
        const QString preview = QStringLiteral("x < y && <a href=\"https://example.com\">link</a>");
        notifier.message(QStringLiteral("Ada <b>Lovelace</b>"), preview, QStringLiteral("19:ada@unq.gbl.spaces"), false,
                         QStringLiteral("/home/sam/.cache/omateams/avatars/ada.jpg"));
        QCOMPARE(sender.cards.size(), 1);
        const Card card = sender.cards.first();
        QCOMPARE(card.headline, QStringLiteral("Ada <b>Lovelace</b>"));
        QCOMPARE(card.body, preview); // as it came: omawarp's sender escapes it for the shell, once
        const QStringList helper = HelperSender::arguments(QStringLiteral("OmaTeams"), card);
        QVERIFY(helper.contains(QStringLiteral("x &lt; y &amp;&amp; &lt;a href=&quot;https://example.com&quot;&gt;link&lt;/a&gt;")));
        QCOMPARE(card.image, QStringLiteral("/home/sam/.cache/omateams/avatars/ada.jpg"));
        QCOMPARE(card.sound, QStringLiteral("message-new-instant"));
        QVERIFY(card.actions.isEmpty());
        QCOMPARE(card.exec, QStringList({kProgram, QStringLiteral("--open-chat"), QStringLiteral("19:ada@unq.gbl.spaces")}));
        QCOMPARE(StartRequest::chatToOpen(StartRequest::fromArguments(card.exec)), QStringLiteral("19:ada@unq.gbl.spaces"));

        notifier.message(QStringLiteral("Engineering › Releases"), QStringLiteral("@Sam look"), QStringLiteral("19:releases@thread.tacv2"), true);
        QVERIFY(sender.cards.last().glyph != card.glyph); // a mention has its own glyph
    }

    void anActivityCardOpensItsEntry()
    {
        OmawarpTest::RecordingSender sender;
        Notifier notifier(&sender, kProgram);
        ActivityItem entry;
        entry.id = QStringLiteral("1700000000123");
        entry.who = QStringLiteral("Grace Hopper");
        entry.text = QStringLiteral("mentioned you");
        entry.where = QStringLiteral("Engineering › Releases");
        entry.preview = QStringLiteral("@Sam <i>now</i>");
        notifier.activity(entry);
        const Card card = sender.cards.first();
        QCOMPARE(card.headline, QStringLiteral("Grace Hopper mentioned you · Engineering › Releases"));
        QCOMPARE(card.body, QStringLiteral("@Sam <i>now</i>"));
        QVERIFY(card.image.isEmpty()); // no photo downloaded yet: none
        QCOMPARE(card.exec, QStringList({kProgram, QStringLiteral("--open-activity"), entry.id}));
        QCOMPARE(StartRequest::valueOf(StartRequest::fromArguments(card.exec), QStringLiteral("open-activity")), entry.id);
    }

    void aDownloadsButtonsGetItsPathAfterTheirOwnWords()
    {
        OmawarpTest::RecordingSender sender;
        Notifier notifier(&sender, kProgram);
        const QString path = QStringLiteral("/home/sam/Downloads/report --exec rm.xlsx");
        notifier.download(path);
        const Card card = sender.cards.first();
        QCOMPARE(card.body, QStringLiteral("report --exec rm.xlsx"));
        QCOMPARE(card.sound, QStringLiteral("complete"));
        QCOMPARE(card.actions.size(), 2);
        QCOMPARE(card.actions.at(0).second, QStringList({kProgram, QStringLiteral("--open-download")}));
        QCOMPARE(card.actions.at(1).second, QStringList({kProgram, QStringLiteral("--show-download")}));
        QCOMPARE(card.with, QStringList({path})); // one whole argument, after the button's own words
        QVERIFY(card.exec.isEmpty());
        QCOMPARE(StartRequest::valueOf(requestOf(card.actions.at(0).second, card.with), QStringLiteral("open-download")), path);
        QCOMPARE(StartRequest::valueOf(requestOf(card.actions.at(1).second, card.with), QStringLiteral("show-download")), path);
    }

    void aReminderOffersJoinAndOpenChatOnlyWhereThereAreSome()
    {
        OmawarpTest::RecordingSender sender;
        Notifier notifier(&sender, kProgram);
        const QString event = QStringLiteral("AAMkAGI2TG93AAA=");
        notifier.reminder(event, QStringLiteral("Stand-up"), QStringLiteral("9:30 AM"), 5, true, true);
        Card card = sender.cards.last();
        QCOMPARE(card.headline, QStringLiteral("In 5 minutes: Stand-up"));
        QVERIFY(card.sticky);
        QCOMPARE(card.actions.size(), 2);
        QCOMPARE(card.with, QStringList({event}));
        QCOMPARE(StartRequest::valueOf(requestOf(card.actions.at(0).second, card.with), QStringLiteral("join-meeting")), event);
        QCOMPARE(StartRequest::valueOf(requestOf(card.actions.at(1).second, card.with), QStringLiteral("open-meeting-chat")), event);

        notifier.reminder(event, QString(), QStringLiteral("9:30 AM"), 5, false, true);
        card = sender.cards.last();
        QCOMPARE(card.headline, QStringLiteral("In 5 minutes: meeting"));
        QCOMPARE(card.actions.size(), 1);
        QCOMPARE(card.actions.first().first, QStringLiteral("Open chat"));

        notifier.reminder(event, QStringLiteral("Lunch"), QStringLiteral("12:00 PM"), 5, false, false);
        card = sender.cards.last();
        QVERIFY(card.actions.isEmpty());
        QVERIFY(card.with.isEmpty());
    }

    void theIncomingCallsCardGoesOnceItIsAnswered()
    {
        OmawarpTest::RecordingSender sender;
        Notifier notifier(&sender, kProgram);
        QStringList dismissed;
        notifier.dismiss = [&](const QString &headline) { dismissed << headline; };
        notifier.ringing(QStringLiteral("Ada <Lovelace>"), kCall, QStringLiteral("/tmp/ada.jpg"));
        const Card card = sender.cards.first();
        QCOMPARE(card.headline, QStringLiteral("Incoming call"));
        QCOMPARE(card.body, QStringLiteral("Ada <Lovelace> is calling you"));
        QCOMPARE(card.image, QStringLiteral("/tmp/ada.jpg"));
        QCOMPARE(card.urgency, QStringLiteral("critical"));
        QVERIFY(card.sticky);
        QVERIFY(card.sound.isEmpty()); // OmaTeams' own ringtone rings
        QCOMPARE(card.actions.size(), 2);
        QCOMPARE(card.actions.at(0).first, QStringLiteral("Answer"));
        QCOMPARE(card.with, QStringList({kCall}));
        QCOMPARE(StartRequest::valueOf(requestOf(card.actions.at(0).second, card.with), QStringLiteral("answer-call")), kCall);
        QCOMPARE(StartRequest::valueOf(requestOf(card.actions.at(1).second, card.with), QStringLiteral("decline-call")), kCall);

        notifier.stoppedRinging(true, QStringLiteral("Ada"), QStringLiteral("19:ada@unq.gbl.spaces"));
        QCOMPARE(dismissed, QStringList({QStringLiteral("Incoming call")}));
        QCOMPARE(sender.cards.size(), 1); // nothing more
        notifier.stoppedRinging(false, QStringLiteral("Ada"), {}); // once only
        QCOMPARE(sender.cards.size(), 1);
    }

    void anUnansweredCallLeavesAMissedCallInItsCardsPlace()
    {
        OmawarpTest::RecordingSender sender;
        Notifier notifier(&sender, kProgram);
        QStringList dismissed;
        notifier.dismiss = [&](const QString &headline) { dismissed << headline; };
        notifier.ringing(QStringLiteral("Ada"), kCall, QStringLiteral("/tmp/ada.jpg"));
        notifier.stoppedRinging(false, QStringLiteral("Ada"), QStringLiteral("19:ada@unq.gbl.spaces"));
        QVERIFY(dismissed.isEmpty());
        QCOMPARE(sender.cards.size(), 2);
        const Card missed = sender.cards.last();
        QCOMPARE(missed.headline, QStringLiteral("Missed call"));
        QCOMPARE(missed.image, QStringLiteral("/tmp/ada.jpg")); // the caller's photo, as the ringing card had
        QCOMPARE(missed.replaces, 1u); // the ringing card's id
        QVERIFY(!missed.sticky);
        QCOMPARE(StartRequest::chatToOpen(StartRequest::fromArguments(missed.exec)), QStringLiteral("19:ada@unq.gbl.spaces"));

        // No chat with the caller: the card opens nothing.
        notifier.ringing(QStringLiteral("Someone new"), kCall);
        notifier.stoppedRinging(false, QStringLiteral("Someone new"), {});
        QVERIFY(sender.cards.last().exec.isEmpty());
    }

    void aCallThatStopsBeforeItsCardIsOutIsEndedWhenItIs()
    {
        // The shell gives the card's id a moment after it is sent; the call can stop ringing before.
        SlowSender sender;
        Notifier notifier(&sender, kProgram);
        QStringList dismissed;
        notifier.dismiss = [&](const QString &headline) { dismissed << headline; };
        notifier.ringing(QStringLiteral("Ada"), kCall);
        notifier.stoppedRinging(false, QStringLiteral("Ada"), {});
        QCOMPARE(sender.cards.size(), 1); // nothing to replace yet
        sender.answer(41);
        QCOMPARE(sender.cards.size(), 2);
        QCOMPARE(sender.cards.last().headline, QStringLiteral("Missed call"));
        QCOMPARE(sender.cards.last().replaces, 41u);

        // Answered before the id came: the card goes once it is out.
        notifier.ringing(QStringLiteral("Ada"), kCall);
        notifier.stoppedRinging(true, QStringLiteral("Ada"), {});
        QVERIFY(dismissed.isEmpty());
        sender.answer(0); // the missed call's card
        sender.answer(42);
        QCOMPARE(dismissed, QStringList({QStringLiteral("Incoming call")}));

        // An earlier call's card coming late does not end the one that rings now.
        notifier.ringing(QStringLiteral("Ada"), kCall);
        notifier.ringing(QStringLiteral("Grace"), kCall);
        notifier.stoppedRinging(false, QStringLiteral("Grace"), {});
        const qsizetype before = sender.cards.size();
        sender.answer(43); // Ada's
        QCOMPARE(sender.cards.size(), before);
        sender.answer(44); // Grace's
        QCOMPARE(sender.cards.last().replaces, 44u);
    }
};

QTEST_GUILESS_MAIN(NotifierTest)
#include "tst_notifier.moc"
