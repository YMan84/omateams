// The chat service client (src/teamsclient.cpp) against a fake HTTP server on loopback:
// what it sends (method, path, query, headers, body) and what it emits for the answers.
#include "fakeserver.h"
#include "teamsclient.h"
#include "picturemessage.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>
#include <QImage>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QtTest>

namespace {
TeamsTokens bearerTokens(const QString &base)
{
    TeamsTokens t;
    t.chatBearer = "chat-bearer";
    t.skypeToken = "skype-token";
    t.chatServiceBase = base;
    return t;
}
}

class TeamsClientTest : public QObject
{
    Q_OBJECT
    FakeServer server;
    TeamsClient client;

    // Runs `call`, waits for the server to see one more request and, when given, for `spy` to get a signal.
    template <typename Call> const Request &send(Call call, QSignalSpy *spy = nullptr)
    {
        const qsizetype expected = server.requests.size() + 1;
        call();
        if (!server.waitForRequests(expected)) QTest::qFail("the server saw no request", __FILE__, __LINE__);
        if (spy && spy->isEmpty()) spy->wait(5000);
        return server.requests.last();
    }

private slots:
    void initTestCase() { QVERIFY(server.start()); }

    void init()
    {
        server.reset();
        client.setTokens(bearerTokens(server.base()));
        TeamsHosts hosts;
        hosts.teams = hosts.presence = hosts.media = server.base();
        client.setHosts(hosts);
    }

    // --- authentication headers -----------------------------------------------------------

    void bearerTokenWinsAndTheClientIdentifiesAsTeamsWeb()
    {
        QSignalSpy spy(&client, &TeamsClient::selfPropertiesFetched);
        const Request &r = send([&] { client.fetchSelfProperties(); }, &spy);
        QCOMPARE(r.method, QByteArray("GET"));
        QCOMPARE(r.path(), QStringLiteral("/v1/users/ME/properties"));
        QCOMPARE(r.headers.value("authorization"), QByteArray("Bearer chat-bearer"));
        QVERIFY(!r.headers.contains("x-skypetoken"));
        QVERIFY(r.headers.value("user-agent").contains("Teams/"));
        QCOMPARE(r.headers.value("origin"), QByteArray("https://teams.microsoft.com"));
        QCOMPARE(r.headers.value("accept"), QByteArray("application/json; ver=1.0;"));
        QCOMPARE(r.headers.value("x-stratus-caller"), QByteArray("skypeteams"));
        QCOMPARE(spy.count(), 1);
    }

    void skypeTokenIsUsedWhenThereIsNoBearer()
    {
        TeamsTokens t = bearerTokens(server.base());
        t.chatBearer.clear();
        client.setTokens(t);
        QVERIFY(client.canFetch());
        QSignalSpy spy(&client, &TeamsClient::selfPropertiesFetched);
        const Request &r = send([&] { client.fetchSelfProperties(); }, &spy);
        QCOMPARE(r.headers.value("x-skypetoken"), QByteArray("skype-token"));
        QVERIFY(!r.headers.contains("authorization"));
    }

    void noTokenMeansNoRequest()
    {
        client.setTokens({});
        QVERIFY(!client.canFetch());
        QSignalSpy errors(&client, &TeamsClient::errorOccurred);
        client.fetchConversations();
        client.sendMessage("19:a", "<p>x</p>", "Me");
        QCOMPARE(errors.count(), 2);
        QCOMPARE(errors[0].at(1).toInt(), 0);
        QCOMPARE(errors[0].at(2).toString(), QStringLiteral("missing chat token"));
        QTest::qWait(100);
        QVERIFY(server.requests.isEmpty());
    }

    // --- reading --------------------------------------------------------------------------

    void fetchConversationsFullAndIncremental()
    {
        server.answer = R"({"conversations":[{"id":"19:a"},{"id":"19:b"}]})";
        QSignalSpy spy(&client, &TeamsClient::conversationsFetched);
        const Request &full = send([&] { client.fetchConversations(); }, &spy);
        QCOMPARE(full.path(), QStringLiteral("/v1/users/ME/conversations"));
        QCOMPARE(full.query("startTime"), QStringLiteral("0"));
        QCOMPARE(full.query("pageSize"), QStringLiteral("100"));
        QCOMPARE(full.query("view"), QStringLiteral("msnp24Equivalent"));
        QVERIFY(full.query("targetType").contains(QStringLiteral("Thread")));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy[0].at(0).toJsonArray().size(), 2);
        QCOMPARE(spy[0].at(1).toBool(), false);

        spy.clear();
        const Request &incremental = send([&] { client.fetchConversations(1700000000000); }, &spy);
        QCOMPARE(incremental.query("startTime"), QStringLiteral("1700000000000"));
        QCOMPARE(spy[0].at(1).toBool(), true);
    }

    void fetchMessagesEncodesTheConversationIdAndPages()
    {
        server.answer = R"({"messages":[{"id":"1"}]})";
        QSignalSpy spy(&client, &TeamsClient::messagesFetched);
        const Request &newest = send([&] { client.fetchMessages("19:abc@thread.v2"); }, &spy);
        QCOMPARE(newest.path(), QStringLiteral("/v1/users/ME/conversations/19%3Aabc%40thread.v2/messages"));
        QCOMPARE(newest.query("startTime"), QStringLiteral("0"));
        QCOMPARE(newest.query("pageSize"), QString::number(TeamsClient::kHistoryPageSize));
        QVERIFY(newest.query("endTime").isEmpty());
        QCOMPARE(spy[0].at(0).toString(), QStringLiteral("19:abc@thread.v2"));
        QCOMPARE(spy[0].at(1).toJsonArray().size(), 1);
        QCOMPARE(spy[0].at(2).toBool(), false);

        spy.clear();
        const Request &older = send([&] { client.fetchMessages("19:abc@thread.v2", 1700000000000); }, &spy);
        QCOMPARE(older.query("endTime"), QStringLiteral("1700000000000"));
        QCOMPARE(spy[0].at(2).toBool(), true);
    }

    void aHistoryPageIsAskedForApartFromTheOpenChat()
    {
        // The "Keep full history" crawl: pages of its own size, answered on a signal of their own, so
        // they never mix with the pages of the chat on screen.
        server.answer = R"({"messages":[{"id":"1"},{"id":"2"}]})";
        QSignalSpy pages(&client, &TeamsClient::historyPageFetched);
        QSignalSpy chat(&client, &TeamsClient::messagesFetched);
        const Request &r = send([&] { client.fetchHistoryPage("19:abc@thread.v2", 1700000000000, 25); }, &pages);
        QCOMPARE(r.path(), QStringLiteral("/v1/users/ME/conversations/19%3Aabc%40thread.v2/messages"));
        QCOMPARE(r.query("pageSize"), QStringLiteral("25"));
        QCOMPARE(r.query("endTime"), QStringLiteral("1700000000000"));
        QCOMPARE(pages[0].at(0).toString(), QStringLiteral("19:abc@thread.v2"));
        QCOMPARE(pages[0].at(1).toLongLong(), qint64(1700000000000));
        QCOMPARE(pages[0].at(2).toJsonArray().size(), 2);
        QCOMPARE(chat.count(), 0);
        // The newest page: no endTime.
        pages.clear();
        const Request &newest = send([&] { client.fetchHistoryPage("19:abc@thread.v2", 0, 25); }, &pages);
        QVERIFY(newest.query("endTime").isEmpty());
    }

    void fetchReadHorizons()
    {
        server.answer = R"({"id":"19:t","consumptionhorizons":[]})";
        QSignalSpy spy(&client, &TeamsClient::readHorizonsFetched);
        const Request &r = send([&] { client.fetchReadHorizons("19:t@thread.v2"); }, &spy);
        QCOMPARE(r.path(), QStringLiteral("/v1/threads/19%3At%40thread.v2/consumptionhorizons"));
        QCOMPARE(spy[0].at(0).toString(), QStringLiteral("19:t@thread.v2"));
        QCOMPARE(spy[0].at(1).toJsonObject().value("id").toString(), QStringLiteral("19:t"));
    }

    void fetchThreadMembersAsksForTheFirstHundred()
    {
        server.answer = R"({"members":[]})";
        QSignalSpy spy(&client, &TeamsClient::threadMembersFetched);
        const Request &r = send([&] { client.fetchThreadMembers("19:team@thread.tacv2"); }, &spy);
        QCOMPARE(r.path(), QStringLiteral("/v1/threads/19%3Ateam%40thread.tacv2/members"));
        QCOMPARE(r.query("view"), QStringLiteral("msnp24Equivalent"));
        QCOMPARE(r.query("pageSize"), QStringLiteral("100"));
        QCOMPARE(spy[0].at(0).toString(), QStringLiteral("19:team@thread.tacv2"));
    }

    void fetchCustomEmojiAsksTheChatServiceAggregator()
    {
        server.answer = R"({"categories":[]})";
        QSignalSpy spy(&client, &TeamsClient::customEmojiFetched);
        const Request &r = send([&] { client.fetchCustomEmoji("csa-token"); }, &spy);
        QCOMPARE(r.method, QByteArray("GET"));
        QCOMPARE(r.path(), QStringLiteral("/api/csa/api/v1/customemoji/metadata"));
        QCOMPARE(r.headers.value("authorization"), QByteArray("Bearer csa-token"));
        QCOMPARE(r.headers.value("x-ms-client-type"), QByteArray("web"));
        QVERIFY(spy[0].at(0).toJsonObject().contains("categories"));
    }

    void anAnswerThatIsNotJsonGivesEmptyResults()
    {
        server.answer = "<html>gateway</html>";
        QSignalSpy spy(&client, &TeamsClient::conversationsFetched);
        send([&] { client.fetchConversations(); }, &spy);
        QCOMPARE(spy.count(), 1);
        QVERIFY(spy[0].at(0).toJsonArray().isEmpty());
    }

    // --- sending --------------------------------------------------------------------------

    void sendMessageBody()
    {
        QSignalSpy sent(&client, &TeamsClient::messageSent);
        const Request &r = send([&] { client.sendMessage("19:abc@thread.v2", "<p>hi</p>", "Andrea", {}, {{"mentions", "[]"}}); }, &sent);
        QCOMPARE(r.method, QByteArray("POST"));
        QCOMPARE(r.path(), QStringLiteral("/v1/users/ME/conversations/19%3Aabc%40thread.v2/messages"));
        QCOMPARE(r.headers.value("content-type"), QByteArray("application/json"));
        const QJsonObject body = r.json();
        QCOMPARE(body.value("content").toString(), QStringLiteral("<p>hi</p>"));
        QCOMPARE(body.value("messagetype").toString(), QStringLiteral("RichText/Html"));
        QCOMPARE(body.value("contenttype").toString(), QStringLiteral("text"));
        QCOMPARE(body.value("imdisplayname").toString(), QStringLiteral("Andrea"));
        QVERIFY(body.value("clientmessageid").toString().toLongLong() > 1700000000000);
        QCOMPARE(body.value("properties").toObject().value("mentions").toString(), QStringLiteral("[]"));
        QCOMPARE(sent.count(), 1);
        QCOMPARE(sent[0].at(0).toString(), QStringLiteral("19:abc@thread.v2"));
    }

    void aChannelReplyGoesToThePostsThread()
    {
        QSignalSpy sent(&client, &TeamsClient::messageSent);
        const Request &r = send([&] { client.sendMessage("19:chan@thread.tacv2", "<p>re</p>", "Me", "1700000000100"); }, &sent);
        QCOMPARE(r.path(), QStringLiteral("/v1/users/ME/conversations/19%3Achan%40thread.tacv2%3Bmessageid%3D1700000000100/messages"));
        QVERIFY(!r.json().contains("properties")); // none given: none sent
    }

    void editDeleteAndTyping()
    {
        QSignalSpy changed(&client, &TeamsClient::messageChanged);
        const Request &edit = send([&] { client.editMessage("19:a", "55", "<p>new</p>"); }, &changed);
        QCOMPARE(edit.method, QByteArray("PUT"));
        QCOMPARE(edit.path(), QStringLiteral("/v1/users/ME/conversations/19%3Aa/messages/55"));
        QCOMPARE(edit.json().value("content").toString(), QStringLiteral("<p>new</p>"));

        changed.clear();
        const Request &del = send([&] { client.deleteMessage("19:a", "55"); }, &changed);
        QCOMPARE(del.method, QByteArray("DELETE"));
        QCOMPARE(del.path(), QStringLiteral("/v1/users/ME/conversations/19%3Aa/messages/55"));
        QCOMPARE(changed.count(), 1);

        const Request &typing = send([&] { client.sendTyping("19:a"); });
        QCOMPARE(typing.method, QByteArray("POST"));
        QCOMPARE(typing.json().value("messagetype").toString(), QStringLiteral("Control/Typing"));
        QCOMPARE(typing.json().value("contenttype").toString(), QStringLiteral("Application/Message"));
    }

    void markReadSendsTheConsumptionHorizon()
    {
        const Request &r = send([&] { client.markRead("19:a", "1700000000100", "42"); });
        QCOMPARE(r.method, QByteArray("PUT"));
        QCOMPARE(r.path(), QStringLiteral("/v1/users/ME/conversations/19%3Aa/properties"));
        QCOMPARE(r.query("name"), QStringLiteral("consumptionhorizon"));
        const QString horizon = r.json().value("consumptionhorizon").toString();
        QVERIFY2(QRegularExpression(QStringLiteral("^1700000000100;\\d{13};42$")).match(horizon).hasMatch(), qPrintable(horizon));
    }

    void anActivityEntryIsMarkedReadByItsOwnProperty()
    {
        // The feed's horizon leaves each entry's "isread" as it was: Teams sets it per entry.
        const Request &r = send([&] { client.markActivityItemRead("1764590000123"); });
        QCOMPARE(r.method, QByteArray("PUT"));
        QCOMPARE(r.path(), QStringLiteral("/v1/users/ME/conversations/48%3Anotifications/messages/1764590000123/properties"));
        QCOMPARE(r.query("name"), QStringLiteral("isread"));
        QCOMPARE(r.json().value("isread").toString(), QStringLiteral("true"));
    }

    // --- reactions ------------------------------------------------------------------------

    void addingAReactionIsAPutWithATimestamp()
    {
        const Request &r = send([&] { client.setReaction("19:a", "55", "like", true); });
        QCOMPARE(r.method, QByteArray("PUT"));
        QCOMPARE(r.path(), QStringLiteral("/v1/users/ME/conversations/19%3Aa/messages/55/properties"));
        QCOMPARE(r.query("name"), QStringLiteral("emotions"));
        const QJsonObject emotion = r.json().value("emotions").toObject();
        QCOMPARE(emotion.value("key").toString(), QStringLiteral("like"));
        QVERIFY(emotion.contains("value"));
    }

    void removingAReactionIsADeleteWithoutTimestamp()
    {
        const Request &r = send([&] { client.setReaction("19:a", "55", "heart", false); });
        QCOMPARE(r.method, QByteArray("DELETE"));
        const QJsonObject emotion = r.json().value("emotions").toObject();
        QCOMPARE(emotion.value("key").toString(), QStringLiteral("heart"));
        QVERIFY(!emotion.contains("value"));
    }

    void aFailedReactionIsReported()
    {
        server.status = 500;
        server.answer = "boom";
        QSignalSpy failed(&client, &TeamsClient::reactionFailed);
        QSignalSpy errors(&client, &TeamsClient::errorOccurred);
        send([&] { client.setReaction("19:a", "55", "like", true); }, &failed);
        QCOMPARE(failed.count(), 1);
        QCOMPARE(failed[0].at(0).toString(), QStringLiteral("19:a"));
        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors[0].at(1).toInt(), 500);
    }

    void aSuccessfulReactionIsSilent()
    {
        QSignalSpy failed(&client, &TeamsClient::reactionFailed);
        QSignalSpy errors(&client, &TeamsClient::errorOccurred);
        send([&] { client.setReaction("19:a", "55", "like", true); });
        QTest::qWait(150);
        QCOMPARE(failed.count() + errors.count(), 0);
    }

    // --- errors ---------------------------------------------------------------------------

    void httpErrorsCarryTheStatusAndTheStartOfTheBody()
    {
        server.status = 401;
        server.answer = "token expired " + QByteArray(500, 'x');
        QSignalSpy errors(&client, &TeamsClient::errorOccurred);
        QSignalSpy fetched(&client, &TeamsClient::conversationsFetched);
        send([&] { client.fetchConversations(); }, &errors);
        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors[0].at(0).toString(), QStringLiteral("conversations"));
        QCOMPARE(errors[0].at(1).toInt(), 401);
        const QString message = errors[0].at(2).toString();
        QVERIFY(message.contains(QStringLiteral("token expired")));
        QVERIFY(message.size() < 600); // the body is cut, not logged whole
        QCOMPARE(fetched.count(), 0);
    }

    void networkErrorsHaveStatusZero()
    {
        FakeServer gone;
        QVERIFY(gone.start());
        const QString base = gone.base();
        gone.stop();
        TeamsClient lonely;
        lonely.setTokens(bearerTokens(base));
        QSignalSpy errors(&lonely, &TeamsClient::errorOccurred);
        lonely.fetchConversations();
        QVERIFY(errors.wait(5000));
        QCOMPARE(errors[0].at(1).toInt(), 0);
    }

    // --- chats and members ----------------------------------------------------------------

    void newOneToOneChatBodyAndIdFromTheAnswer()
    {
        server.answer = R"({"id":"19:new@unq.gbl.spaces"})";
        QSignalSpy created(&client, &TeamsClient::chatCreated);
        const Request &r = send([&] { client.createChat({"8:orgid:bob"}, "8:orgid:me", true); }, &created);
        QCOMPARE(r.method, QByteArray("POST"));
        QCOMPARE(r.path(), QStringLiteral("/v1/threads"));
        const QJsonObject body = r.json();
        const QJsonArray members = body.value("members").toArray();
        QCOMPARE(members.size(), 2);
        QCOMPARE(members[0].toObject().value("id").toString(), QStringLiteral("8:orgid:bob"));
        QCOMPARE(members[0].toObject().value("role").toString(), QStringLiteral("User"));
        QCOMPARE(members[1].toObject().value("id").toString(), QStringLiteral("8:orgid:me"));
        QCOMPARE(members[1].toObject().value("role").toString(), QStringLiteral("Admin"));
        const QJsonObject properties = body.value("properties").toObject();
        QCOMPARE(properties.value("threadType").toString(), QStringLiteral("chat"));
        QCOMPARE(properties.value("uniquerosterthread").toString(), QStringLiteral("true"));
        QCOMPARE(properties.value("fixedRoster").toString(), QStringLiteral("true"));
        QCOMPARE(created[0].at(0).toString(), QStringLiteral("19:new@unq.gbl.spaces"));
    }

    void groupChatHasNoFixedRosterAndTheIdCanComeFromTheLocationHeader()
    {
        server.answer = "{}";
        server.extraHeaders = "Location: https://emea.ng.msg.teams.microsoft.com/v1/threads/19%3Agroup%40thread.v2\r\n";
        QSignalSpy created(&client, &TeamsClient::chatCreated);
        const Request &r = send([&] { client.createChat({"8:orgid:a", "8:orgid:b"}, "8:orgid:me", false); }, &created);
        const QJsonObject properties = r.json().value("properties").toObject();
        QVERIFY(!properties.contains("fixedRoster"));
        QVERIFY(!properties.contains("uniquerosterthread"));
        QCOMPARE(r.json().value("members").toArray().size(), 3);
        QCOMPARE(created[0].at(0).toString(), QStringLiteral("19:group@thread.v2"));
    }

    void conversationPropertiesTopicAndMembers()
    {
        const Request &prop = send([&] { client.setConversationProperty("19:a", "favorite", "true"); });
        QCOMPARE(prop.method, QByteArray("PUT"));
        QCOMPARE(prop.path(), QStringLiteral("/v1/users/ME/conversations/19%3Aa/properties"));
        QCOMPARE(prop.query("name"), QStringLiteral("favorite"));
        QCOMPARE(prop.json().value("favorite").toString(), QStringLiteral("true"));

        const Request &topic = send([&] { client.setThreadTopic("19:g@thread.v2", "Project Falcon"); });
        QCOMPARE(topic.path(), QStringLiteral("/v1/threads/19%3Ag%40thread.v2/properties"));
        QCOMPARE(topic.query("name"), QStringLiteral("topic"));
        QCOMPARE(topic.json().value("topic").toString(), QStringLiteral("Project Falcon"));

        const Request &add = send([&] { client.addMember("19:g@thread.v2", "8:orgid:bob"); });
        QCOMPARE(add.method, QByteArray("PUT"));
        QCOMPARE(add.path(), QStringLiteral("/v1/threads/19%3Ag%40thread.v2/members/8%3Aorgid%3Abob"));
        QCOMPARE(add.json().value("role").toString(), QStringLiteral("User"));

        const Request &remove = send([&] { client.removeMember("19:g@thread.v2", "8:orgid:bob"); });
        QCOMPARE(remove.method, QByteArray("DELETE"));
        QCOMPARE(remove.path(), QStringLiteral("/v1/threads/19%3Ag%40thread.v2/members/8%3Aorgid%3Abob"));
    }

    // --- sign-in, CSA, profiles, calendar, search -----------------------------------------

    void skypeTokenFromTheAuthService()
    {
        server.answer = R"({"tokens":{"skypeToken":"st","expiresIn":86400},"region":"emea"})";
        QSignalSpy ready(&client, &TeamsClient::skypeTokenReady);
        const Request &r = send([&] { client.fetchSkypeToken("spaces-access"); }, &ready);
        QCOMPARE(r.method, QByteArray("POST"));
        QCOMPARE(r.path(), QStringLiteral("/api/authsvc/v1.0/authz"));
        QCOMPARE(r.headers.value("authorization"), QByteArray("Bearer spaces-access"));
        QCOMPARE(ready.count(), 1);
        QCOMPARE(ready[0].at(0).toString(), QStringLiteral("st"));
        QCOMPARE(ready[0].at(1).toString(), QStringLiteral("emea"));
        QCOMPARE(ready[0].at(2).toInt(), 86400);
    }

    void theMediaGatewayComesWithTheSkypeToken()
    {
        // authsvc's regionGtms (OST src/auth/skype.rs): amsV2 serves the organization's emoji pictures.
        const QJsonObject answer{{"tokens", QJsonObject{{"skypeToken", "st"}, {"expiresIn", 86400}}}, {"region", "amer"},
                                 {"regionGtms", QJsonObject{{"amsV2", "https://us-prod.asyncgw.teams.microsoft.com/"}}}};
        server.answer = QJsonDocument(answer).toJson(QJsonDocument::Compact);
        QSignalSpy ready(&client, &TeamsClient::skypeTokenReady);
        send([&] { client.fetchSkypeToken("x"); }, &ready);
        QCOMPARE(client.mediaGateway(), QStringLiteral("https://us-prod.asyncgw.teams.microsoft.com"));
    }

    void skypeTokenInTheOlderAnswerShape()
    {
        server.answer = R"({"skypeToken":{"skypetoken":"st2"},"region":"amer"})";
        QSignalSpy ready(&client, &TeamsClient::skypeTokenReady);
        send([&] { client.fetchSkypeToken("x"); }, &ready);
        QCOMPARE(ready[0].at(0).toString(), QStringLiteral("st2"));
        QCOMPARE(ready[0].at(1).toString(), QStringLiteral("amer"));
    }

    void anAnswerWithoutASkypeTokenIsAnError()
    {
        server.answer = R"({"region":"emea"})";
        QSignalSpy ready(&client, &TeamsClient::skypeTokenReady);
        QSignalSpy errors(&client, &TeamsClient::errorOccurred);
        send([&] { client.fetchSkypeToken("x"); }, &errors);
        QCOMPARE(ready.count(), 0);
        QCOMPARE(errors[0].at(0).toString(), QStringLiteral("authsvc"));
        QCOMPARE(errors[0].at(2).toString(), QStringLiteral("answer without skypeToken"));
    }

    void chatsAndTeamsNeedBothTokens()
    {
        server.answer = R"({"chats":[],"teams":[{"id":"t"}]})";
        QSignalSpy spy(&client, &TeamsClient::chatsAndTeamsFetched);
        const Request &r = send([&] { client.fetchChatsAndTeams("csa-bearer"); }, &spy);
        QCOMPARE(r.path(), QStringLiteral("/api/csa/api/v1/teams/users/me"));
        QCOMPARE(r.query("enableMembershipSummary"), QStringLiteral("true"));
        QCOMPARE(r.headers.value("authorization"), QByteArray("Bearer csa-bearer"));
        QCOMPARE(r.headers.value("x-skypetoken"), QByteArray("skype-token"));
        QCOMPARE(spy[0].at(0).toJsonObject().value("teams").toArray().size(), 1);
    }

    void profilesAreRequestedInTheRegionAndReadFromEitherKey()
    {
        TeamsTokens t = bearerTokens(server.base());
        t.region = "emea";
        client.setTokens(t);
        server.answer = R"({"value":[{"mri":"8:orgid:a"},{"mri":"8:orgid:b"}]})";
        QSignalSpy spy(&client, &TeamsClient::profilesFetched);
        const Request &r = send([&] { client.fetchProfiles({"8:orgid:a", "8:orgid:b"}, "spaces"); }, &spy);
        QCOMPARE(r.method, QByteArray("POST"));
        QCOMPARE(r.path(), QStringLiteral("/api/mt/emea/beta/users/fetchShortProfile"));
        QCOMPARE(r.query("isMailAddress"), QStringLiteral("false"));
        QCOMPARE(r.query("skypeTeamsInfo"), QStringLiteral("true"));
        QCOMPARE(QJsonDocument::fromJson(r.body).array(), (QJsonArray{"8:orgid:a", "8:orgid:b"}));
        QCOMPARE(spy[0].at(0).toJsonArray().size(), 2);

        spy.clear();
        server.answer = R"({"resolvedUsers":[{"mri":"8:orgid:c"}]})";
        send([&] { client.fetchProfiles({"8:orgid:c"}, "spaces"); }, &spy);
        QCOMPARE(spy[0].at(0).toJsonArray().size(), 1);
    }

    void withoutARegionTheDefaultOneIsUsed()
    {
        QSignalSpy spy(&client, &TeamsClient::profilesFetched);
        const Request &r = send([&] { client.fetchProfiles({"8:orgid:a"}, "spaces"); }, &spy);
        QVERIFY(r.path().startsWith(QStringLiteral("/api/mt/apac/")));
    }

    void calendarRangeIsSentWithTheUtcOffsetLikeStrftimeZ()
    {
        TeamsTokens t = bearerTokens(server.base());
        t.region = "emea";
        client.setTokens(t);
        server.answer = R"({"value":[{"subject":"Standup"}]})";
        QSignalSpy spy(&client, &TeamsClient::calendarFetched);
        const QTimeZone plusOne = QTimeZone::fromSecondsAheadOfUtc(3600);
        const QTimeZone minusThreeThirty = QTimeZone::fromSecondsAheadOfUtc(-(3 * 3600 + 30 * 60));
        const Request &r = send([&] {
            client.fetchCalendar(QDateTime(QDate(2026, 11, 9), QTime(0, 0), plusOne), QDateTime(QDate(2026, 11, 16), QTime(0, 0), minusThreeThirty), "spaces");
        }, &spy);
        QCOMPARE(r.method, QByteArray("GET"));
        QCOMPARE(r.path(), QStringLiteral("/api/mt/emea/v2.0/me/calendars/default/calendarView"));
        QCOMPARE(r.query("StartDate"), QStringLiteral("2026-11-09T00:00:00+0100"));
        QCOMPARE(r.query("EndDate"), QStringLiteral("2026-11-16T00:00:00-0330"));
        QCOMPARE(spy[0].at(0).toJsonArray().size(), 1);
    }

    void userSearchPostsTheRawTextAndReadsAnyOfThreeKeys_data()
    {
        QTest::addColumn<QByteArray>("answer");
        QTest::newRow("results") << QByteArray(R"({"results":[{"mri":"8:orgid:a"}]})");
        QTest::newRow("value") << QByteArray(R"({"value":[{"mri":"8:orgid:a"}]})");
        QTest::newRow("values") << QByteArray(R"({"values":[{"mri":"8:orgid:a"}]})");
    }
    void userSearchPostsTheRawTextAndReadsAnyOfThreeKeys()
    {
        QFETCH(QByteArray, answer);
        server.answer = answer;
        QSignalSpy spy(&client, &TeamsClient::usersFound);
        const Request &r = send([&] { client.searchUsers("ann", "spaces"); }, &spy);
        QCOMPARE(r.method, QByteArray("POST"));
        QCOMPARE(r.path(), QStringLiteral("/api/mt/apac/beta/users/searchV2"));
        QCOMPARE(r.query("source"), QStringLiteral("newChat"));
        QCOMPARE(r.body, QByteArray("ann"));
        QCOMPARE(spy[0].at(0).toString(), QStringLiteral("ann"));
        QCOMPARE(spy[0].at(1).toJsonArray().size(), 1);
    }

    // --- presence -------------------------------------------------------------------------

    void presenceOfSeveralPeople()
    {
        server.answer = R"([{"mri":"8:orgid:a","presence":{"availability":"Available"}}])";
        QSignalSpy spy(&client, &TeamsClient::presenceFetched);
        const Request &r = send([&] { client.fetchPresence({"8:orgid:a", "8:orgid:b"}, "pres"); }, &spy);
        QCOMPARE(r.method, QByteArray("POST"));
        QCOMPARE(r.path(), QStringLiteral("/v1/presence/getpresence/"));
        QCOMPARE(r.headers.value("authorization"), QByteArray("Bearer pres"));
        QCOMPARE(r.headers.value("x-ms-client-user-agent"), QByteArray("Teams-V2-Desktop"));
        const QJsonArray body = QJsonDocument::fromJson(r.body).array();
        QCOMPARE(body.size(), 2);
        QCOMPARE(body[1].toObject().value("mri").toString(), QStringLiteral("8:orgid:b"));
        QCOMPARE(spy[0].at(0).toJsonArray().size(), 1);
    }

    void registeringTheDeviceAsAnEndpoint()
    {
        QSignalSpy registered(&client, &TeamsClient::presenceEndpointRegistered);
        const Request &r = send([&] { client.registerPresenceEndpoint("endpoint-1", "pres"); }, &registered);
        QCOMPARE(r.method, QByteArray("PUT"));
        QCOMPARE(r.path(), QStringLiteral("/v1/me/endpoints/"));
        QCOMPARE(r.json().value("id").toString(), QStringLiteral("endpoint-1"));
        QCOMPARE(r.json().value("availability").toString(), QStringLiteral("Available"));
        QCOMPARE(r.json().value("activityReporting").toString(), QStringLiteral("Transport"));
        QCOMPARE(registered.count(), 1);
    }

    void activityAvailabilityAndNote()
    {
        const Request &activity = send([&] { client.reportActivity("endpoint-1", false, "pres"); });
        QCOMPARE(activity.method, QByteArray("POST"));
        QCOMPARE(activity.path(), QStringLiteral("/v1/me/reportmyactivity/"));
        QCOMPARE(activity.json().value("endpointId").toString(), QStringLiteral("endpoint-1"));
        QCOMPARE(activity.json().value("isActive").toBool(), false);

        bool accepted = false;
        const Request &availability = send([&] { client.forceAvailability("DoNotDisturb", "pres", [&] { accepted = true; }); });
        QTRY_VERIFY(accepted); // told as soon as the service takes it
        QCOMPARE(availability.method, QByteArray("PUT"));
        QCOMPARE(availability.path(), QStringLiteral("/v1/me/forceavailability/"));
        QCOMPARE(availability.json().value("availability").toString(), QStringLiteral("DoNotDisturb"));
        QVERIFY(!availability.json().contains("activity"));
        // Appear offline: Teams sends the OffWork activity with it, and refuses Offline without (OST src/api/presence.rs).
        const Request &offline = send([&] { client.forceAvailability("Offline", "pres"); });
        QCOMPARE(offline.json().value("availability").toString(), QStringLiteral("Offline"));
        QCOMPARE(offline.json().value("activity").toString(), QStringLiteral("OffWork"));

        const Request &note = send([&] { client.publishNote("in <b>reunione</b> & co", "pres"); });
        QCOMPARE(note.path(), QStringLiteral("/v1/me/publishnote"));
        QCOMPARE(note.json().value("message").toString(), QStringLiteral("in &lt;b&gt;reunione&lt;/b&gt; &amp; co")); // the note is HTML
        QVERIFY(note.json().value("expiry").toString().startsWith(QStringLiteral("9999-")));
    }

    // --- pictures -------------------------------------------------------------------------

    void uploadingAPictureCreatesTheObjectThenPutsTheBytes()
    {
        server.respond = [](const Request &) { return QByteArray(R"({"id":"0-eu-d1-xyz"})"); };
        QSignalSpy busy(&client, &TeamsClient::imageUploading);
        const QByteArray picture("\x89PNG-bytes", 10);
        QString uploaded = "none";
        client.uploadImage("19:a@thread.v2", picture, "pic.png", [&](const QString &id) { uploaded = id; });
        QTRY_COMPARE(uploaded, QStringLiteral("0-eu-d1-xyz"));
        QCOMPARE(server.requests.size(), 2); // no message: the caller sends it

        const Request &create = server.requests[0];
        QCOMPARE(create.method, QByteArray("POST"));
        QCOMPARE(create.path(), QStringLiteral("/v1/objects/"));
        QCOMPARE(create.headers.value("authorization"), QByteArray("skype_token skype-token"));
        QCOMPARE(create.json().value("type").toString(), QStringLiteral("pish/image"));
        QCOMPARE(create.json().value("filename").toString(), QStringLiteral("pic.png"));
        QCOMPARE(create.json().value("permissions").toObject().value("19:a@thread.v2").toArray(), QJsonArray{"read"});

        const Request &upload = server.requests[1];
        QCOMPARE(upload.method, QByteArray("PUT"));
        QCOMPARE(upload.path(), QStringLiteral("/v1/objects/0-eu-d1-xyz/content/imgpsh"));
        QCOMPARE(upload.headers.value("content-type"), QByteArray("application/octet-stream"));
        QCOMPARE(upload.body, picture);
        QCOMPARE(busy.count(), 2);
        QCOMPARE(busy[0].at(0).toBool(), true);
        QCOMPARE(busy[1].at(0).toBool(), false);
    }

    void aFailedPictureCreationStopsThere()
    {
        server.status = 500;
        server.answer = "no";
        QSignalSpy busy(&client, &TeamsClient::imageUploading);
        QSignalSpy errors(&client, &TeamsClient::errorOccurred);
        QString uploaded = "none";
        client.uploadImage("19:a", "x", "pic.png", [&](const QString &id) { uploaded = id; });
        QVERIFY(errors.wait(5000));
        QCOMPARE(errors[0].at(0).toString(), QStringLiteral("image"));
        QCOMPARE(errors[0].at(1).toInt(), 500);
        QCOMPARE(uploaded, QString()); // told it failed
        QCOMPARE(busy.count(), 2);
        QCOMPARE(busy[1].at(0).toBool(), false);
        QTest::qWait(150);
        QCOMPARE(server.requests.size(), 1); // no upload
    }

    void aPictureNeedsTheSkypeToken()
    {
        TeamsTokens t = bearerTokens(server.base());
        t.skypeToken.clear();
        client.setTokens(t);
        QSignalSpy errors(&client, &TeamsClient::errorOccurred);
        QString uploaded = "none";
        client.uploadImage("19:a", "x", "pic.png", [&](const QString &id) { uploaded = id; });
        QCOMPARE(errors.count(), 1);
        QCOMPARE(errors[0].at(2).toString(), QStringLiteral("missing skypetoken"));
        QCOMPARE(uploaded, QString());
        QTest::qWait(100);
        QVERIFY(server.requests.isEmpty());
    }

    void aMessageListsItsPicturesInAmsReferences()
    {
        const Request &plain = send([&] { client.sendMessage("19:a", "<p>hi</p>", "Me"); });
        QVERIFY(!plain.json().contains("amsreferences")); // as before for a message without pictures
        const Request &withPictures = send([&] { client.sendMessage("19:a", "<p>hi</p>", "Me", {}, {}, {"0-a", "0-b"}); });
        QCOMPARE(withPictures.json().value("amsreferences").toArray(), (QJsonArray{"0-a", "0-b"}));
    }

    // --- text with pictures (PictureMessage) ------------------------------------------------

    QString pictureFile(QTemporaryDir &dir, const QString &name, const QSize &size, const char *format)
    {
        QImage image(size, QImage::Format_RGB32);
        image.fill(Qt::red);
        const QString path = dir.filePath(name);
        return image.save(path, format) ? path : QString();
    }

    void textAndPicturesGoAsOneMessageAfterTheUploads()
    {
        QTemporaryDir dir;
        const QString png = pictureFile(dir, "shot.png", QSize(320, 200), "PNG");
        const QString jpg = pictureFile(dir, "photo.jpg", QSize(64, 48), "JPG");
        QVERIFY(!png.isEmpty() && !jpg.isEmpty());
        int objects = 0;
        server.respond = [&](const Request &r) {
            return r.method == "POST" && r.path() == "/v1/objects/" ? "{\"id\":\"0-eu-d1-p" + QByteArray::number(++objects) + "\"}" : QByteArray("{}");
        };
        PictureMessage message(&client, {png, jpg});
        QCOMPARE(message.prepare(), QString());
        message.setMessage({"19:a@thread.v2", "", "Me", "<p>look at these</p>", QJsonObject{{"mentions", "[]"}}});
        QSignalSpy finished(&message, &PictureMessage::finished);
        message.start();
        QVERIFY(server.waitForRequests(5));
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished[0].at(0).toBool(), true);

        // Each picture is uploaded before anything is sent, then one message carries them all.
        QStringList calls;
        for (const Request &r : std::as_const(server.requests)) calls << QString::fromLatin1(r.method) + " " + r.path();
        QCOMPARE(calls, (QStringList{"POST /v1/objects/", "PUT /v1/objects/0-eu-d1-p1/content/imgpsh",
                                     "POST /v1/objects/", "PUT /v1/objects/0-eu-d1-p2/content/imgpsh",
                                     "POST /v1/users/ME/conversations/19%3Aa%40thread.v2/messages"}));
        const QJsonObject body = server.requests[4].json();
        const QString content = body.value("content").toString();
        QVERIFY(content.startsWith("<p>look at these</p><p><img "));
        QVERIFY(content.indexOf("0-eu-d1-p1/views/imgo") < content.indexOf("0-eu-d1-p2/views/imgo")); // in order
        QVERIFY(content.contains("itemscope=\"png\" data-loading-state=\"success\" data-inline-image=\"true\" data-file-size=\""));
        QVERIFY(content.contains(R"(width="320" height="200")"));
        QVERIFY(content.contains(R"(itemscope="jpeg")"));
        QVERIFY(content.contains(R"(width="64" height="48")"));
        QVERIFY(content.contains("itemtype=\"http:/" "/schema.skype.com/AMSImage\"")); // not a raw string: moc
        QCOMPARE(content.count("<img "), 2);
        QCOMPARE(body.value("amsreferences").toArray(), (QJsonArray{"0-eu-d1-p1", "0-eu-d1-p2"}));
        QCOMPARE(body.value("properties").toObject().value("mentions").toString(), QStringLiteral("[]"));
        QCOMPARE(server.requests[1].body.size(), QFileInfo(png).size()); // the file as it is
    }

    void aPictureReplyGoesIntoTheThread()
    {
        QTemporaryDir dir;
        const QString png = pictureFile(dir, "a.png", QSize(8, 8), "PNG");
        server.respond = [](const Request &r) { return r.method == "POST" && r.path() == "/v1/objects/" ? QByteArray(R"({"id":"0-x"})") : QByteArray("{}"); };
        PictureMessage message(&client, {png});
        QCOMPARE(message.prepare(), QString());
        message.setMessage({"19:chan@thread.tacv2", "1700000000000", "Me", "", {}});
        message.start();
        QVERIFY(server.waitForRequests(3));
        QCOMPARE(server.requests[2].path(), QStringLiteral("/v1/users/ME/conversations/19%3Achan%40thread.tacv2%3Bmessageid%3D1700000000000/messages"));
        QVERIFY(server.requests[2].json().value("content").toString().startsWith("<p><img ")); // no text: the picture alone
    }

    void aFailedUploadSendsNothing()
    {
        QTemporaryDir dir;
        const QString first = pictureFile(dir, "1.png", QSize(8, 8), "PNG");
        const QString second = pictureFile(dir, "2.png", QSize(8, 8), "PNG");
        int objects = 0;
        server.respond = [&](const Request &r) { return r.method == "POST" ? "{\"id\":\"0-n" + QByteArray::number(++objects) + "\"}" : QByteArray("{}"); };
        server.statusOf = [](const Request &r) { return r.method == "PUT" && r.path().contains("0-n2") ? 500 : 200; }; // the second picture's bytes
        PictureMessage message(&client, {first, second});
        QCOMPARE(message.prepare(), QString());
        message.setMessage({"19:a", "", "Me", "<p>hello</p>", {}});
        QSignalSpy finished(&message, &PictureMessage::finished);
        message.start();
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(finished[0].at(0).toBool(), false);
        QCOMPARE(finished[0].at(1).toString(), QString()); // the client reported the failed upload
        QTest::qWait(150);
        for (const Request &r : std::as_const(server.requests)) QVERIFY2(!r.path().endsWith("/messages"), "a message was sent");
    }

    void aFileThatIsNotAPictureIsRefusedBeforeAnyUpload()
    {
        QTemporaryDir dir;
        QFile text(dir.filePath("notes.png"));
        QVERIFY(text.open(QIODevice::WriteOnly));
        text.write("not a picture");
        text.close();
        PictureMessage message(&client, {text.fileName()});
        QVERIFY(message.prepare().contains("notes.png"));
        PictureMessage missing(&client, {dir.filePath("gone.png")});
        QVERIFY(!missing.prepare().isEmpty());
        QVERIFY(server.requests.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TeamsClientTest)
#include "tst_teamsclient.moc"
