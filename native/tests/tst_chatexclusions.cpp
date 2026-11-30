// Chats the Teams service will not let the user use (src/chatexclusions.cpp): recognising the "not a member"
// answer, finding the chat it is about, hiding on this computer, and the file format. Pure functions.
#include "chatexclusions.h"

#include <QJsonDocument>
#include <QtTest>

namespace {
// The shape of the real answer (ids made up).
const QString kNotMember = QStringLiteral(
    "Error transferring https://amer.ng.msg.teams.microsoft.com/v1/users/ME/conversations/19%3A0123abcd%40thread.tacv2/messages?startTime=0&pageSize=50 "
    "- server replied with status code 403 — {\"errorCode\":209,\"message\":\"{\\\"subCode\\\":\\\"AclCheckFailed\\\",\\\"details\\\":\\\"The initiator "
    "8:orgid:0000 is not a member of the roster 92:0123abcd@thread.tacv2\\\"}\"}");
}

ConversationItem chat(const QString &id, bool unread)
{
    ConversationItem c;
    c.id = id;
    c.unread = unread;
    return c;
}

class ChatExclusionsTest : public QObject
{
    Q_OBJECT

private slots:
    // --- recognising the answer -----------------------------------------------------------

    void theNotAMemberAnswerIsRecognised() { QVERIFY(ChatExclusions::isNotMemberError(403, kNotMember)); }

    void otherRefusalsAreNot()
    {
        QVERIFY(!ChatExclusions::isNotMemberError(400, kNotMember)); // only a 403
        QVERIFY(!ChatExclusions::isNotMemberError(403, "server replied with status code 403 — {\"errorCode\":209,\"message\":\"Forbidden\"}"));
        QVERIFY(!ChatExclusions::isNotMemberError(0, QString()));
        QVERIFY(!ChatExclusions::isNotMemberError(401, "token expired"));
    }

    // --- which chat -----------------------------------------------------------------------

    void theChatIsFoundInAMessagesUrl()
    {
        QCOMPARE(ChatExclusions::conversationIdIn(kNotMember), QString("19:0123abcd@thread.tacv2"));
    }

    void theChatIsFoundInAThreadUrl()
    {
        QCOMPARE(ChatExclusions::conversationIdIn("Error transferring https://x/v1/threads/19%3A09ab%40thread.tacv2/consumptionhorizons - 403"), QString("19:09ab@thread.tacv2"));
    }

    void thePropertyUrlOfAHideIsRecognised()
    {
        QCOMPARE(ChatExclusions::conversationIdIn("Error transferring https://x/v1/users/ME/conversations/19%3A77cd%40thread.tacv2/properties?name=hidden - server replied"),
                 QString("19:77cd@thread.tacv2"));
    }

    void anErrorWithoutAChatUrlHasNoChat()
    {
        QVERIFY(ChatExclusions::conversationIdIn("missing chat token").isEmpty());
        QVERIFY(ChatExclusions::conversationIdIn(QString()).isEmpty());
        QVERIFY(ChatExclusions::conversationIdIn("https://x/v1/users/ME/properties").isEmpty());
    }

    // --- what an error means -------------------------------------------------------------------

    void aMessagesRefusalForAChatWeAreNotInNamesThatChat()
    {
        const auto a = ChatExclusions::classifyError("messages", 403, kNotMember);

        QCOMPARE(a.kind, ChatExclusions::ErrorAction::NotMember);
        QCOMPARE(a.id, QString("19:0123abcd@thread.tacv2"));
    }

    void theReadMarkersRefusalDoesToo()
    {
        const QString text = QString(kNotMember).replace("/v1/users/ME/conversations/19%3A0123abcd%40thread.tacv2/messages?startTime=0&pageSize=50",
                                                         "/v1/threads/19%3A0123abcd%40thread.tacv2/consumptionhorizons");

        const auto a = ChatExclusions::classifyError("reads", 403, text);

        QCOMPARE(a.kind, ChatExclusions::ErrorAction::NotMember);
        QCOMPARE(a.id, QString("19:0123abcd@thread.tacv2"));
    }

    void readMarkersThatCannotBeHadAreNoError()
    {
        // The personal notes chat has no read markers: the service answers 404 ThreadNotFound, every
        // time the chat is opened. Read markers only feed the "Seen by" line: nothing to show.
        const QString text = "Error transferring https://amer.ng.msg.teams.microsoft.com/v1/threads/48%3Anotes/consumptionhorizons "
                             "- server replied with status code 404 — {\"errorCode\":404,\"message\":\"{\\\"subCode\\\":\\\"ThreadNotFound\\\"}\"}";

        const auto a = ChatExclusions::classifyError("reads", 404, text);

        QCOMPARE(a.kind, ChatExclusions::ErrorAction::Quiet);
        QCOMPARE(a.id, QString("48:notes"));
        // Other failures of read markers (throttled, offline) are quiet too.
        QCOMPARE(ChatExclusions::classifyError("reads", 0, "network down").kind, ChatExclusions::ErrorAction::Quiet);
        // Other requests' failures are still errors.
        QCOMPARE(ChatExclusions::classifyError("messages", 404, text).kind, ChatExclusions::ErrorAction::None);
    }

    void aRefusedHideIsHiddenHereInstead()
    {
        // The service's answer to hiding a chat it does not allow the property for.
        const QString text = "Error transferring https://amer.ng.msg.teams.microsoft.com/v1/users/ME/conversations/19%3A0123abcd%40thread.tacv2/properties?name=hidden "
                             "- server replied with status code 400 — {\"errorCode\":201,\"message\":\"hidden: Conversation property is not allowed\"}";

        const auto a = ChatExclusions::classifyError("property hidden", 400, text);

        QCOMPARE(a.kind, ChatExclusions::ErrorAction::HideRefused);
        QCOMPARE(a.id, QString("19:0123abcd@thread.tacv2"));
    }

    void aRefusedHideWithoutAChatInTheTextIsStillAHideRefused()
    {
        const auto a = ChatExclusions::classifyError("property hidden", 0, "network down");

        QCOMPARE(a.kind, ChatExclusions::ErrorAction::HideRefused);
        QVERIFY(a.id.isEmpty());
    }

    void notAMemberWinsOverARefusedHide()
    {
        // Hiding a chat we are not in is refused with the not-a-member answer: it is that chat's state we learn.
        QString text = kNotMember;
        text.replace("/messages?startTime=0&pageSize=50", "/properties?name=hidden");

        QCOMPARE(ChatExclusions::classifyError("property hidden", 403, text).kind, ChatExclusions::ErrorAction::NotMember);
    }

    void ordinaryErrorsAreLeftAlone()
    {
        QCOMPARE(ChatExclusions::classifyError("messages", 500, "Error transferring https://x/v1/users/ME/conversations/19%3Aa%40thread.v2/messages - 500").kind,
                 ChatExclusions::ErrorAction::None);
        QCOMPARE(ChatExclusions::classifyError("send", 403, "server replied with status code 403 — forbidden").kind, ChatExclusions::ErrorAction::None);
        QCOMPARE(ChatExclusions::classifyError("property pinned", 400, "Error ... /conversations/19%3Aa%40thread.v2/properties?name=pinned").kind,
                 ChatExclusions::ErrorAction::None);
    }

    void aNotAMemberAnswerWithoutAChatInTheTextIsOrdinary()
    {
        const QString text = "403 {\"subCode\":\"AclCheckFailed\",\"details\":\"The initiator x is not a member of the roster y\"}";

        QCOMPARE(ChatExclusions::classifyError("messages", 403, text).kind, ChatExclusions::ErrorAction::None);
    }

    // --- not a member ---------------------------------------------------------------------

    void aChatIsNotAMemberOnceTheServerSaidSo()
    {
        ChatExclusions e;
        QVERIFY(!e.isNotMember("19:a"));

        e.addNotMember("19:a");

        QVERIFY(e.isNotMember("19:a"));
        QVERIFY(!e.isNotMember("19:b"));
        QVERIFY(!e.isEmpty());
    }

    // --- hidden on this computer ----------------------------------------------------------

    void aHiddenChatStaysHiddenUntilSomethingNewArrives()
    {
        ChatExclusions e;
        e.hide("19:a", 1000);

        QVERIFY(e.isHidden("19:a", 1000)); // nothing new
        QVERIFY(e.isHidden("19:a", 900));  // an older time (a clock that differs) does not show it either
        QVERIFY(!e.isHidden("19:a", 1001)); // a newer message does
        QVERIFY(!e.isHidden("19:b", 0));    // another chat
    }

    void unhidingShowsTheChatAgain()
    {
        ChatExclusions e;
        e.hide("19:a", 1000);

        e.unhide("19:a");

        QVERIFY(!e.isHidden("19:a", 500));
        QVERIFY(e.isEmpty());
    }

    // --- which chats to ask about ---------------------------------------------------------------

    void onlyUnreadChatsAreAskedAbout()
    {
        const ChatExclusions e;

        QCOMPARE(e.chatsToProbe({chat("a", true), chat("b", false), chat("c", true)}, {}, {}, QString(), 20), QStringList({"a", "c"}));
    }

    void channelsTheOpenChatAndKnownOnesAreLeftOut()
    {
        ChatExclusions e;
        e.addNotMember("known");

        const QStringList ids = e.chatsToProbe({chat("channel", true), chat("open", true), chat("known", true), chat("asked", true), chat("new", true)},
                                               {"asked"}, {"channel"}, "open", 20);

        QCOMPARE(ids, QStringList({"new"}));
    }

    void aChatAlreadyFlaggedInTheListIsNotAskedAgain()
    {
        ConversationItem c = chat("a", true);
        c.notMember = true;

        QVERIFY(ChatExclusions().chatsToProbe({c}, {}, {}, QString(), 20).isEmpty());
    }

    void atMostTheLimitAreAsked()
    {
        QVector<ConversationItem> items;
        for (int i = 0; i < 30; ++i) items << chat(QString::number(i), true);

        QCOMPARE(ChatExclusions().chatsToProbe(items, {}, {}, QString(), 20).size(), 20);
        QCOMPARE(ChatExclusions().chatsToProbe(items, {}, {}, QString(), 0).size(), 0);
    }

    // --- the file ---------------------------------------------------------------------------

    void theFileKeepsEverythingAndSurvivesAParseRoundTrip()
    {
        ChatExclusions e;
        e.addNotMember("19:a@thread.tacv2");
        e.hide("19:b@thread.tacv2", 1732968000123LL);

        const QByteArray bytes = QJsonDocument(e.toJson()).toJson(QJsonDocument::Compact);
        const ChatExclusions back = ChatExclusions::fromJson(QJsonDocument::fromJson(bytes).object());

        QVERIFY(back.isNotMember("19:a@thread.tacv2"));
        QVERIFY(back.isHidden("19:b@thread.tacv2", 1732968000123LL));
        QVERIFY(!back.isHidden("19:b@thread.tacv2", 1732968000124LL)); // millisecond precision is kept
    }

    void anEmptyOrDamagedFileIsNothing()
    {
        QVERIFY(ChatExclusions::fromJson({}).isEmpty());
        // Entries that are not chat ids are ignored.
        QVERIFY(ChatExclusions::fromJson(QJsonDocument::fromJson("{\"notMember\":[1,null,\"\"],\"hidden\":{}}").object()).isEmpty());
    }
};

QTEST_GUILESS_MAIN(ChatExclusionsTest)
#include "tst_chatexclusions.moc"
