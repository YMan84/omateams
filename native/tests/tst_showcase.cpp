// Showcase mode's made-up company (src/showcase.cpp): the repository's dataset (showcase/) read whole,
// answered in the Teams services' shapes that the app's own parsers read, sending and reactions kept,
// the timeline's pushes, and nothing outside the dataset's folder served. Runs without the network:
// ShowcaseData answers in memory, and Showcase mode itself is not switched on here.
#include "chatparser.h"
#include "showcase.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QtTest>

using namespace ChatParser;

namespace {
const QString kFolder = QStringLiteral(OMATEAMS_SHOWCASE_DIR);
constexpr qint64 kNow = 1'796'000'000'000; // a fixed "now": every relative time hangs on it

QJsonObject dataset()
{
    QFile f(kFolder + QStringLiteral("/showcase.json"));
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}
QJsonDocument get(ShowcaseData &d, const QString &url, const QByteArray &method = "GET", const QByteArray &body = {})
{
    const ShowcaseData::Response r = d.respond(method, QUrl(url), body);
    return QJsonDocument::fromJson(r.body);
}
const QString kChat = QStringLiteral("https://amer.ng.msg.teams.microsoft.com/v1/users/ME/");
QString enc(const QString &id) { return QString::fromLatin1(QUrl::toPercentEncoding(id)); }
} // namespace

class ShowcaseTest : public QObject
{
    Q_OBJECT

    // Who we are and the people around, as the backend learns them from the replies.
    QHash<QString, Person> people;
    QHash<QString, QStringList> members;
    SelfContext context(ShowcaseData &d)
    {
        people.clear();
        members.clear();
        for (const auto &v : get(d, QStringLiteral("https://teams.microsoft.com/api/mt/amer/beta/users/fetchShortProfile"), "POST").object().value("value").toArray()) {
            const QJsonObject p = v.toObject();
            people.insert(p.value("mri").toString(), {p.value("displayName").toString(), p.value("givenName").toString(), {}, {}, {}});
        }
        for (const auto &v : get(d, QStringLiteral("https://teams.microsoft.com/api/csa/api/v1/teams/users/me")).object().value("chats").toArray()) {
            QStringList others;
            for (const auto &m : v.toObject().value("members").toArray())
                if (m.toObject().value("mri").toString() != d.selfMri()) others << m.toObject().value("mri").toString();
            members.insert(v.toObject().value("id").toString(), others);
        }
        return {d.selfMri().mid(2), people, members};
    }

private slots:
    void theDatasetIsWholeAndEveryFileItNamesIsThere()
    {
        const QJsonObject data = dataset();
        QVERIFY2(!data.isEmpty(), "showcase/showcase.json is missing or not JSON");
        QStringList keys{data.value("self").toObject().value("key").toString()};
        for (const auto &p : data.value("people").toArray()) keys << p.toObject().value("key").toString();
        for (const QString &k : keys) QVERIFY2(QFile::exists(kFolder + "/avatars/" + k + ".jpg"), qPrintable("no avatar for " + k));
        // Every person, chat and picture a message names exists.
        QSet<QString> chats;
        for (const auto &c : data.value("chats").toArray()) chats.insert(c.toObject().value("key").toString());
        std::function<void(const QJsonArray &)> check = [&](const QJsonArray &messages) {
            for (const auto &mv : messages) {
                const QJsonObject m = mv.toObject();
                if (m.contains("from")) QVERIFY2(keys.contains(m.value("from").toString()), qPrintable("unknown sender " + m.value("from").toString()));
                for (const char *kind : {"image", "gif"})
                    if (m.contains(kind)) QVERIFY2(QFile::exists(kFolder + "/" + m.value(kind).toString()), qPrintable("missing " + m.value(kind).toString()));
                for (const QString &who : m.value("reactions").toObject().keys())
                    for (const auto &u : m.value("reactions").toObject().value(who).toArray()) QVERIFY(keys.contains(u.toString()));
                check(m.value("replies").toArray());
            }
        };
        for (const auto &c : data.value("chats").toArray()) check(c.toObject().value("messages").toArray());
        for (const auto &t : data.value("teams").toArray())
            for (const auto &k : t.toObject().value("channels").toArray()) QVERIFY(chats.contains(k.toString()));
        for (const auto &s : data.value("scenes").toObject())
            for (const auto &e : s.toArray())
                if (e.toObject().contains("open")) QVERIFY(chats.contains(e.toObject().value("open").toString()));
    }

    void theConversationsReadAsTheAppReadsTeams()
    {
        ShowcaseData d(dataset(), kNow, kFolder);
        const SelfContext ctx = context(d);
        const QJsonArray list = get(d, kChat + "conversations?startTime=0").object().value("conversations").toArray();
        QVERIFY(list.size() >= 8);
        int oneToOne = 0, unread = 0, pinned = 0;
        bool claire = false;
        for (const auto &v : list) {
            ConversationItem it;
            bool lastFromOther = false;
            QVERIFY(parseConversation(ctx, v.toObject(), it, lastFromOther));
            oneToOne += it.type == QLatin1String("oneToOne");
            unread += it.unread;
            pinned += it.pinned;
            if (it.title == QLatin1String("Claire Dubois")) claire = true; // a one-to-one chat's title is the other person
        }
        QVERIFY(claire);
        QVERIFY(oneToOne >= 4);
        QVERIFY(unread >= 1);
        QVERIFY(pinned >= 2);
        // The teams and their channels: General first, by name after.
        const QVector<ChannelItem> channels = parseChannels(get(d, QStringLiteral("https://teams.microsoft.com/api/csa/api/v1/teams/users/me")).object().value("teams").toArray());
        QVERIFY(channels.size() >= 5);
        QCOMPARE(channels.first().teamName, QStringLiteral("Quarry Labs"));
        QVERIFY(channels.first().general);
    }

    void messagesCarryMentionsReactionsFilesPicturesAndThreads()
    {
        ShowcaseData d(dataset(), kNow, kFolder);
        const SelfContext ctx = context(d);
        const QString group = d.conversationId("onboarding");
        const QVector<MessageItem> messages = parseMessages(ctx, get(d, kChat + "conversations/" + enc(group) + "/messages").object().value("messages").toArray(), nullptr);
        QVERIFY(messages.size() >= 8);
        QVERIFY(messages.first().timestamp > messages.last().timestamp); // newest first
        QVERIFY(std::any_of(messages.cbegin(), messages.cend(), [](const MessageItem &m) { return m.mentionsMe; }));
        QVERIFY(std::any_of(messages.cbegin(), messages.cend(), [](const MessageItem &m) { return !m.files.isEmpty(); }));
        QVERIFY(std::any_of(messages.cbegin(), messages.cend(), [](const MessageItem &m) { return m.edited; }));
        QVERIFY(std::any_of(messages.cbegin(), messages.cend(), [](const MessageItem &m) {
            return !m.images.isEmpty() && m.images.first().startsWith("https://showcase.invalid/showcase/");
        }));
        QVERIFY(std::any_of(messages.cbegin(), messages.cend(), [](const MessageItem &m) {
            return std::any_of(m.reactions.cbegin(), m.reactions.cend(), [](const QVariant &r) { return r.toMap().value("mine").toBool(); });
        }));
        // A one-to-one chat with a reply quote.
        const QVector<MessageItem> claire = parseMessages(ctx, get(d, kChat + "conversations/" + enc(d.conversationId("claire")) + "/messages").object().value("messages").toArray(), nullptr);
        QVERIFY(std::any_of(claire.cbegin(), claire.cend(), [](const MessageItem &m) { return !m.quoteText.isEmpty(); }));
        // A channel: posts with their replies.
        const ChannelMessages incidents = splitChannelMessages(
            parseMessages(ctx, get(d, kChat + "conversations/" + enc(d.conversationId("ql-incidents")) + "/messages").object().value("messages").toArray(), nullptr));
        QCOMPARE(incidents.posts.size(), 1);
        QCOMPARE(incidents.posts.first().replyCount, 3);
    }

    void theActivityFeedAndTheCalendarPointAtRealThings()
    {
        ShowcaseData d(dataset(), kNow, kFolder);
        const QVector<ActivityItem> activity = parseActivity(get(d, kChat + "conversations/48%3Anotifications/messages").object().value("messages").toArray(),
                                                             [](const QString &) { return QString(); });
        QVERIFY(activity.size() >= 4);
        for (const ActivityItem &a : activity) {
            QVERIFY2(!a.threadId.isEmpty() && !a.messageId.isEmpty(), qPrintable(a.type));
            QVERIFY(!a.preview.isEmpty());
        }
        QVERIFY(std::any_of(activity.cbegin(), activity.cend(), [](const ActivityItem &a) { return !a.read; }));
        const QVector<CalendarEvent> events = parseCalendar(get(d, QStringLiteral("https://teams.microsoft.com/api/mt/amer/v2.0/me/calendars/default/calendarView")).object().value("value").toArray());
        QVERIFY(events.size() >= 5);
        QVERIFY(!events.first().chatId.isEmpty());
    }

    void signInPresenceAndPicturesAreAnswered()
    {
        ShowcaseData d(dataset(), kNow, kFolder);
        QCOMPARE(get(d, "https://login.microsoftonline.com/organizations/oauth2/v2.0/token", "POST").object().value("access_token").toString(), QStringLiteral("showcase"));
        const QJsonObject authz = get(d, "https://teams.microsoft.com/api/authsvc/v1.0/authz", "POST").object();
        QCOMPARE(authz.value("region").toString(), QStringLiteral("amer"));
        QVERIFY(!authz.value("tokens").toObject().value("skypeToken").toString().isEmpty());
        const QJsonObject self = get(d, kChat + "properties").object();
        QCOMPARE("8:" + self.value("skypeName").toString(), d.selfMri());
        // Presence for the people asked about.
        const QByteArray ask = QJsonDocument(QJsonArray{QJsonObject{{"mri", d.mriOf("jonas")}}}).toJson();
        const QJsonArray presence = get(d, "https://presence.teams.microsoft.com/v1/presence/getpresence/", "POST", ask).array();
        QCOMPARE(presence.size(), 1);
        QCOMPARE(presence.first().toObject().value("presence").toObject().value("availability").toString(), QStringLiteral("DoNotDisturb"));
        // An avatar and a message's picture are files of the dataset, with an image type.
        const ShowcaseData::Response avatar = d.respond("GET", QUrl("https://teams.microsoft.com/api/mt/amer/beta/users/x/profilepicturev2/" + enc(d.mriOf("claire"))), {});
        QCOMPARE(avatar.status, 200);
        QVERIFY(avatar.contentType.startsWith("image/"));
        QCOMPARE(d.respond("GET", QUrl("https://showcase.invalid/showcase/media/duck.gif"), {}).contentType, QByteArray("image/gif"));
        // Nothing outside the folder, and anything unknown is a harmless empty answer.
        QCOMPARE(d.respond("GET", QUrl("https://showcase.invalid/showcase/../../etc/passwd"), {}).status, 404);
        QCOMPARE(d.respond("GET", QUrl("https://showcase.invalid/showcase/%2E%2E/showcase.json"), {}).status, 404);
        QCOMPARE(d.respond("POST", QUrl("https://presence.teams.microsoft.com/v1/me/reportmyactivity/"), {}).body, QByteArray("{}"));
    }

    void whatISendAndMyReactionsAreKept()
    {
        ShowcaseData d(dataset(), kNow, kFolder);
        const QString id = d.conversationId("luka");
        const QString messages = kChat + "conversations/" + enc(id) + "/messages";
        const int before = get(d, messages).object().value("messages").toArray().size();
        const QJsonObject sent{{"content", "<p>See you at 2!</p>"}, {"messagetype", "RichText/Html"}};
        QCOMPARE(d.respond("POST", QUrl(messages), QJsonDocument(sent).toJson()).status, 201);
        const QJsonArray after = get(d, messages).object().value("messages").toArray();
        QCOMPARE(after.size(), before + 1);
        QCOMPARE(after.first().toObject().value("content").toString(), QStringLiteral("<p>See you at 2!</p>"));
        QVERIFY(after.first().toObject().value("from").toString().endsWith(d.selfMri()));
        // Typing is not a message.
        d.respond("POST", QUrl(messages), QJsonDocument(QJsonObject{{"messagetype", "Control/Typing"}}).toJson());
        QCOMPARE(get(d, messages).object().value("messages").toArray().size(), before + 1);
        // My reaction on, then off.
        const QString first = after.last().toObject().value("id").toString();
        const QUrl reaction(kChat + "conversations/" + enc(id) + "/messages/" + first + "/properties?name=emotions");
        const QByteArray body = QJsonDocument(QJsonObject{{"emotions", QJsonObject{{"key", "heart"}}}}).toJson();
        d.respond("PUT", reaction, body);
        const auto mine = [&] {
            const SelfContext ctx = context(d);
            const QVector<MessageItem> list = parseMessages(ctx, get(d, messages).object().value("messages").toArray(), nullptr);
            const MessageItem &m = *std::find_if(list.cbegin(), list.cend(), [&](const MessageItem &x) { return x.id == first; });
            return std::any_of(m.reactions.cbegin(), m.reactions.cend(), [](const QVariant &r) { return r.toMap().value("mine").toBool(); });
        };
        QVERIFY(mine());
        d.respond("DELETE", reaction, body);
        QVERIFY(!mine());
    }

    void theTimelineTypesSendsAndReacts()
    {
        ShowcaseData d(dataset(), kNow, kFolder);
        QVERIFY(d.timeline("live").size() >= 3);
        QVERIFY(d.timeline("no such scene").isEmpty());
        const QString claire = d.conversationId("claire");
        const QJsonObject typing = d.typing(QJsonObject{{"chat", "claire"}, {"who", "claire"}});
        QCOMPARE(typing.value("resource").toObject().value("messagetype").toString(), QStringLiteral("Control/Typing"));
        QVERIFY(typing.value("resource").toObject().value("conversationLink").toString().endsWith(claire));
        // A message arrives: in the conversation's page, and announced with its link.
        const QJsonObject arrived = d.arrive(QJsonObject{{"chat", "claire"}, {"from", "claire"}, {"text", "Coffee's fixed!"}});
        QCOMPARE(arrived.value("resourceType").toString(), QStringLiteral("NewMessage"));
        QVERIFY(arrived.value("resource").toObject().value("conversationLink").toString().endsWith(claire));
        const QJsonArray page = get(d, kChat + "conversations/" + enc(claire) + "/messages").object().value("messages").toArray();
        QVERIFY(page.first().toObject().value("content").toString().contains("Coffee's fixed!"));
        // A reaction: one more person on it.
        const QJsonObject reacted = d.react(QJsonObject{{"ref", "deal"}, {"key", "laugh"}, {"who", "claire"}});
        QCOMPARE(reacted.value("resourceType").toString(), QStringLiteral("MessageUpdate"));
        bool found = false;
        for (const auto &e : reacted.value("resource").toObject().value("properties").toObject().value("emotions").toArray())
            found |= e.toObject().value("key").toString() == QLatin1String("laugh");
        QVERIFY(found);
    }
};

QTEST_GUILESS_MAIN(ShowcaseTest)
#include "tst_showcase.moc"
