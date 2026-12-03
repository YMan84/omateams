#include "showcase.h"

#include "content.h"
#include "oauth.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QTimer>
#include <QUrlQuery>
#include <QUuid>

namespace {

// Every id of the made-up company comes from its key, so a run gives the same ids every time.
QString uuidFor(const QString &key)
{
    static const QUuid ns = QUuid(QStringLiteral("{4b1e5c1a-7d3e-4c1a-9b2f-0a6c1d5e8f21}"));
    return QUuid::createUuidV5(ns, key).toString(QUuid::WithoutBraces);
}

QString iso(qint64 ms)
{
    return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC).toString(Qt::ISODateWithMs);
}

QString json(const QJsonArray &a) { return QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact)); }
QString json(const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }
QByteArray bytes(const QJsonObject &o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }
QByteArray bytes(const QJsonArray &a) { return QJsonDocument(a).toJson(QJsonDocument::Compact); }

// The conversation id in a path ".../conversations/<id>/..." or ".../threads/<id>/...", decoded.
QString idAfter(const QString &path, const QString &segment)
{
    const QStringList parts = path.split(QLatin1Char('/'));
    const qsizetype at = parts.indexOf(segment);
    return at >= 0 && at + 1 < parts.size() ? QUrl::fromPercentEncoding(parts.at(at + 1).toUtf8()) : QString();
}

class MemoryTokenStore : public TokenStore
{
public:
    void read(std::function<void(const QString &)> done) override { done(m_token); }
    void write(const QString &token, std::function<void(const QString &)> done) override { m_token = token; done({}); }
    void remove() override { m_token.clear(); }

private:
    QString m_token = QStringLiteral("showcase-session");
};

// A reply whose answer is already known: it reports it on the next turn of the event loop, as a
// network reply would, so callers connect to finished() after get() and before it fires.
class ShowcaseReply : public QNetworkReply
{
public:
    ShowcaseReply(QObject *parent, QNetworkAccessManager::Operation op, const QNetworkRequest &request, const ShowcaseData::Response &r)
        : QNetworkReply(parent), m_data(r.body)
    {
        setRequest(request);
        setUrl(request.url());
        setOperation(op);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, r.status);
        setHeader(QNetworkRequest::ContentTypeHeader, QString::fromLatin1(r.contentType));
        setHeader(QNetworkRequest::ContentLengthHeader, m_data.size());
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        if (r.status >= 400) setError(r.status == 404 ? ContentNotFoundError : ProtocolInvalidOperationError, QStringLiteral("HTTP %1").arg(r.status));
        QTimer::singleShot(0, this, [this] {
            emit metaDataChanged();
            if (error() != NoError) emit errorOccurred(error());
            emit downloadProgress(m_data.size(), m_data.size());
            emit readyRead();
            setFinished(true);
            emit finished();
        });
    }
    qint64 bytesAvailable() const override { return m_data.size() - m_pos + QIODevice::bytesAvailable(); }
    bool isSequential() const override { return true; }
    void abort() override {}

protected:
    qint64 readData(char *data, qint64 maxSize) override
    {
        const qint64 n = qMin(maxSize, qint64(m_data.size()) - m_pos);
        if (n <= 0) return -1;
        memcpy(data, m_data.constData() + m_pos, size_t(n));
        m_pos += n;
        return n;
    }

private:
    QByteArray m_data;
    qint64 m_pos = 0;
};

} // namespace

// --- Showcase -----------------------------------------------------------------------------------

namespace Showcase {

QString folder()
{
    static const QString f = qEnvironmentVariable("OMATEAMS_SHOWCASE");
    return f;
}

bool active() { return !folder().isEmpty(); }

namespace {
QString &runFolder()
{
    static QString folder;
    return folder;
}
} // namespace

void isolate()
{
    if (!active()) return;
    // Lives until the process ends, then removed with everything this run wrote.
    static QTemporaryDir home(QDir::tempPath() + QStringLiteral("/omateams-showcase-XXXXXX"));
    runFolder() = home.path();
    for (const char *name : {"XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_DATA_HOME", "XDG_STATE_HOME"}) {
        const QString dir = home.filePath(QString::fromLatin1(name).toLower());
        QDir().mkpath(dir);
        qputenv(name, dir.toUtf8());
    }
}

QString themeDirectory()
{
    const QString name = qEnvironmentVariable("OMATEAMS_SHOWCASE_THEME");
    if (!active() || name.isEmpty() || runFolder().isEmpty()) return {};
    for (const QString &base : {QDir::homePath() + QStringLiteral("/.config/omarchy/themes/"), QStringLiteral("/usr/share/omarchy/themes/")}) {
        const QString colors = base + name + QStringLiteral("/colors.toml");
        if (!QFile::exists(colors)) continue;
        const QString dir = runFolder() + QStringLiteral("/omarchy-theme");
        QDir().mkpath(dir + QStringLiteral("/theme"));
        QFile::copy(colors, dir + QStringLiteral("/theme/colors.toml"));
        return dir;
    }
    qWarning().noquote() << "showcase: no Omarchy theme named" << name;
    return {};
}

std::unique_ptr<TokenStore> tokenStore() { return std::make_unique<MemoryTokenStore>(); }

Hub *Hub::instance()
{
    static Hub hub;
    return &hub;
}

void startTimeline()
{
    if (!active()) return;
    const QString scene = qEnvironmentVariableIsSet("OMATEAMS_SHOWCASE_SCENE") ? qEnvironmentVariable("OMATEAMS_SHOWCASE_SCENE")
                                                                               : QStringLiteral("default");
    const QJsonArray entries = ShowcaseData::shared().timeline(scene);
    qInfo().noquote() << "showcase: scene" << scene << "with" << entries.size() << "steps";
    for (const auto &v : entries) {
        const QJsonObject entry = v.toObject();
        const int at = int(entry.value(QLatin1String("at")).toDouble() * 1000);
        QTimer::singleShot(at, Hub::instance(), [entry] {
            ShowcaseData &data = ShowcaseData::shared();
            Hub *hub = Hub::instance();
            if (entry.contains(QLatin1String("open")))
                emit hub->openConversation(data.conversationId(entry.value(QLatin1String("open")).toString()));
            if (entry.contains(QLatin1String("thread")))
                emit hub->openThread(data.messageId(entry.value(QLatin1String("thread")).toString()));
            if (entry.contains(QLatin1String("typing"))) emit hub->eventMessage(data.typing(entry.value(QLatin1String("typing")).toObject()));
            if (entry.contains(QLatin1String("message"))) emit hub->eventMessage(data.arrive(entry.value(QLatin1String("message")).toObject()));
            if (entry.contains(QLatin1String("reaction"))) emit hub->eventMessage(data.react(entry.value(QLatin1String("reaction")).toObject()));
            if (entry.contains(QLatin1String("presence"))) {
                const QJsonObject p = entry.value(QLatin1String("presence")).toObject();
                const QString availability = p.value(QLatin1String("availability")).toString();
                emit hub->presence(QJsonArray{QJsonObject{
                    {QStringLiteral("mri"), data.mriOf(p.value(QLatin1String("who")).toString())},
                    {QStringLiteral("presence"), QJsonObject{{QStringLiteral("availability"), availability}, {QStringLiteral("activity"), availability}}}}});
            }
        });
    }
}

} // namespace Showcase

// --- NetworkAccess --------------------------------------------------------------------------------

QNetworkReply *NetworkAccess::createRequest(Operation op, const QNetworkRequest &request, QIODevice *outgoingData)
{
    if (!Showcase::active()) return QNetworkAccessManager::createRequest(op, request, outgoingData);
    QByteArray method;
    switch (op) {
    case GetOperation: method = "GET"; break;
    case PostOperation: method = "POST"; break;
    case PutOperation: method = "PUT"; break;
    case DeleteOperation: method = "DELETE"; break;
    case HeadOperation: method = "HEAD"; break;
    default: method = request.attribute(QNetworkRequest::CustomVerbAttribute).toByteArray(); break;
    }
    const QByteArray body = outgoingData ? outgoingData->readAll() : QByteArray();
    return new ShowcaseReply(this, op, request, ShowcaseData::shared().respond(method, request.url(), body));
}

// --- ShowcaseData ---------------------------------------------------------------------------------

ShowcaseData &ShowcaseData::shared()
{
    static ShowcaseData data = [] {
        QFile f(Showcase::folder() + QStringLiteral("/showcase.json"));
        if (!f.open(QIODevice::ReadOnly)) qWarning().noquote() << "showcase: cannot read" << f.fileName();
        QJsonParseError error;
        const QJsonObject dataset = QJsonDocument::fromJson(f.readAll(), &error).object();
        if (error.error != QJsonParseError::NoError) qWarning().noquote() << "showcase: showcase.json:" << error.errorString() << "at" << error.offset;
        return ShowcaseData(dataset, QDateTime::currentMSecsSinceEpoch(), Showcase::folder());
    }();
    return data;
}

ShowcaseData::ShowcaseData(const QJsonObject &dataset, qint64 nowMs, const QString &folder)
    : m_dataset(dataset), m_now(nowMs), m_folder(folder)
{
    addPerson(dataset.value(QLatin1String("self")).toObject(), true);
    for (const auto &p : dataset.value(QLatin1String("people")).toArray()) addPerson(p.toObject(), false);

    // The conversations first (their ids), then their messages (which may quote one another).
    for (const auto &v : dataset.value(QLatin1String("chats")).toArray()) {
        const QJsonObject c = v.toObject();
        Chat chat;
        chat.key = c.value(QLatin1String("key")).toString();
        chat.kind = c.value(QLatin1String("kind")).toString(QStringLiteral("group"));
        chat.topic = c.value(QLatin1String("topic")).toString();
        chat.pinned = c.value(QLatin1String("pinned")).toBool();
        chat.unread = c.value(QLatin1String("unread")).toBool();
        for (const auto &m : c.value(QLatin1String("members")).toArray()) chat.members << m.toString();
        if (chat.kind == QLatin1String("oneToOne")) {
            chat.members = QStringList{m_selfKey, c.value(QLatin1String("with")).toString()};
            chat.id = QStringLiteral("19:%1_%2@unq.gbl.spaces").arg(m_self.section(QLatin1Char(':'), -1), mriOf(chat.members.at(1)).section(QLatin1Char(':'), -1));
        } else {
            if (!chat.members.contains(m_selfKey)) chat.members.prepend(m_selfKey);
            chat.id = QStringLiteral("19:%1@%2").arg(uuidFor(chat.key).remove(QLatin1Char('-')),
                                                     chat.kind == QLatin1String("channel") ? QStringLiteral("thread.tacv2") : QStringLiteral("thread.v2"));
        }
        m_chatIds.insert(chat.key, chat.id);
        m_chats << chat;
    }
    for (const auto &v : dataset.value(QLatin1String("chats")).toArray()) {
        const QJsonObject c = v.toObject();
        Chat *chat = chatById(m_chatIds.value(c.value(QLatin1String("key")).toString()));
        if (chat) addMessages(*chat, c.value(QLatin1String("messages")).toArray(), {});
    }
    m_teams = dataset.value(QLatin1String("teams")).toArray();

    // The Activity feed: entries about messages above.
    for (const auto &v : dataset.value(QLatin1String("activity")).toArray()) {
        const QJsonObject a = v.toObject();
        const auto ref = m_refs.value(a.value(QLatin1String("ref")).toString());
        const Chat *chat = chatById(ref.first);
        QString preview, root = ref.second;
        if (chat)
            for (const auto &m : chat->messages)
                if (m.toObject().value(QLatin1String("id")).toString() == ref.second) {
                    preview = m.toObject().value(QLatin1String("content")).toString();
                    root = m.toObject().value(QLatin1String("rootMessageId")).toString(ref.second);
                }
        const QString who = mriOf(a.value(QLatin1String("who")).toString());
        const qint64 t = m_now - qint64(a.value(QLatin1String("ago")).toDouble() * 60000);
        const QString type = a.value(QLatin1String("type")).toString();
        const QJsonObject activity{
            {QStringLiteral("activityType"), type == QLatin1String("reaction") ? QStringLiteral("reactionInChat") : type},
            {QStringLiteral("activitySubtype"), a.value(QLatin1String("subtype")).toString()},
            {QStringLiteral("sourceUserImDisplayName"), nameOf(who)},
            {QStringLiteral("sourceUserId"), who},
            {QStringLiteral("messagePreview"), preview},
            {QStringLiteral("sourceThreadId"), ref.first},
            {QStringLiteral("sourceMessageId"), ref.second},
            {QStringLiteral("sourceReplyChainId"), root},
            {QStringLiteral("activityTimestamp"), iso(t)}};
        m_activity.append(QJsonObject{
            {QStringLiteral("id"), QString::number(t)},
            {QStringLiteral("composetime"), iso(t)},
            {QStringLiteral("messagetype"), QStringLiteral("Text")},
            {QStringLiteral("properties"), QJsonObject{{QStringLiteral("activity"), json(activity)},
                                                       {QStringLiteral("isread"), a.value(QLatin1String("read")).toBool() ? QStringLiteral("true") : QStringLiteral("false")}}}});
    }
}

void ShowcaseData::addPerson(const QJsonObject &p, bool self)
{
    Person person;
    person.key = p.value(QLatin1String("key")).toString();
    person.mri = QStringLiteral("8:orgid:") + uuidFor(person.key);
    person.name = p.value(QLatin1String("name")).toString();
    person.given = p.value(QLatin1String("given")).toString(person.name.section(QLatin1Char(' '), 0, 0));
    person.email = p.value(QLatin1String("email")).toString(person.given.toLower() + QStringLiteral("@quarrylabs.dev"));
    person.title = p.value(QLatin1String("title")).toString();
    person.presence = p.value(QLatin1String("presence")).toString(QStringLiteral("Available"));
    person.avatar = p.value(QLatin1String("avatar")).toString(QStringLiteral("avatars/") + person.key + QStringLiteral(".jpg"));
    m_people.insert(person.key, person);
    m_keyByMri.insert(person.mri, person.key);
    if (self) {
        m_self = person.mri;
        m_selfKey = person.key;
    }
}

QString ShowcaseData::contactUrl(const QString &mri) const
{
    return QStringLiteral("https://notifications.skype.net/v1/users/ME/contacts/") + mri;
}

QString ShowcaseData::nameOf(const QString &mri) const { return m_people.value(m_keyByMri.value(mri)).name; }

void ShowcaseData::addMessages(Chat &chat, const QJsonArray &list, const QString &rootId)
{
    for (const auto &v : list) {
        const QJsonObject m = v.toObject();
        const qint64 t = m_now - qint64(m.value(QLatin1String("ago")).toDouble() * 60000);
        const QJsonObject msg = message(chat, m, t, rootId);
        chat.messages.append(msg);
        // A channel post's replies, in the same thread.
        if (chat.kind == QLatin1String("channel") && rootId.isEmpty())
            addMessages(chat, m.value(QLatin1String("replies")).toArray(), msg.value(QLatin1String("id")).toString());
    }
}

QJsonObject ShowcaseData::message(const Chat &chat, const QJsonObject &m, qint64 timeMs, const QString &rootId)
{
    // Message ids are their times in milliseconds, as Teams' are (read horizons compare them).
    qint64 idNumber = qMax(timeMs, m_nextId + 1);
    m_nextId = idNumber;
    const QString id = QString::number(idNumber);
    const QString fromKey = m.value(QLatin1String("from")).toString(m_selfKey);
    const Person from = m_people.value(fromKey);

    // The text is Markdown, as typed in the message box; "@{key}" mentions a person.
    QString text = m.value(QLatin1String("text")).toString();
    QJsonArray mentions;
    static const QRegularExpression mention(QStringLiteral("@\\{([a-z0-9-]+)\\}"));
    QStringList mentionNames;
    for (auto it = mention.globalMatch(text); it.hasNext();) {
        const QString key = it.next().captured(1);
        mentionNames << m_people.value(key).name;
        mentions.append(QJsonObject{{QStringLiteral("@type"), QStringLiteral("http://schema.skype.com/Mention")},
                                    {QStringLiteral("itemid"), int(mentions.size())},
                                    {QStringLiteral("mri"), mriOf(key)},
                                    {QStringLiteral("mentionType"), QStringLiteral("person")},
                                    {QStringLiteral("displayName"), m_people.value(key).name}});
    }
    int n = 0;
    text.replace(mention, QStringLiteral("\u0001M\u0002"));
    QString html = Content::textToHtml(text);
    while (html.contains(QStringLiteral("\u0001M\u0002")) && n < mentionNames.size()) {
        html.replace(html.indexOf(QStringLiteral("\u0001M\u0002")), 3,
                     QStringLiteral("<span itemtype=\"http://schema.skype.com/Mention\" itemscope=\"\" itemid=\"%1\">%2</span>")
                         .arg(n).arg(mentionNames.at(n).toHtmlEscaped()));
        ++n;
    }
    // A reply quote of an earlier message ("quote": its ref).
    const QString quoteRef = m.value(QLatin1String("quote")).toString();
    if (!quoteRef.isEmpty() && m_refs.contains(quoteRef)) {
        const auto ref = m_refs.value(quoteRef);
        for (const auto &q : chat.messages) {
            const QJsonObject quoted = q.toObject();
            if (quoted.value(QLatin1String("id")).toString() != ref.second) continue;
            const QString author = quoted.value(QLatin1String("from")).toString().section(QLatin1Char('/'), -1);
            html.prepend(Content::replyQuoteHtml(ref.second, author, nameOf(author), quoted.value(QLatin1String("preview")).toString()));
        }
    }
    // A picture or a GIF from the dataset's folder, served through the media cache.
    for (const char *kind : {"image", "gif"}) {
        const QString file = m.value(QLatin1String(kind)).toString();
        if (!file.isEmpty()) html += QStringLiteral("<p><img src=\"https://showcase.invalid/showcase/%1\" itemtype=\"http://schema.skype.com/AMSImage\"></p>").arg(file);
    }

    QJsonObject props;
    if (!mentions.isEmpty()) props.insert(QStringLiteral("mentions"), json(mentions));
    // Reactions: {"like": ["claire", "tomas"]}.
    const QJsonObject reactions = m.value(QLatin1String("reactions")).toObject();
    if (!reactions.isEmpty()) {
        QJsonArray emotions;
        for (auto it = reactions.begin(); it != reactions.end(); ++it) {
            QJsonArray users;
            for (const auto &u : it.value().toArray())
                users.append(QJsonObject{{QStringLiteral("mri"), mriOf(u.toString())}, {QStringLiteral("time"), timeMs + 60000},
                                         {QStringLiteral("value"), timeMs + 60000}});
            emotions.append(QJsonObject{{QStringLiteral("key"), it.key()}, {QStringLiteral("users"), users}});
        }
        props.insert(QStringLiteral("emotions"), emotions);
    }
    const QJsonObject file = m.value(QLatin1String("file")).toObject();
    if (!file.isEmpty()) {
        const QString name = file.value(QLatin1String("name")).toString();
        const QString url = QStringLiteral("https://quarrylabs.sharepoint.com/sites/team/Shared%20Documents/") + QString::fromLatin1(QUrl::toPercentEncoding(name));
        props.insert(QStringLiteral("files"), json(QJsonArray{QJsonObject{
                                                  {QStringLiteral("fileName"), name},
                                                  {QStringLiteral("fileType"), QFileInfo(name).suffix()},
                                                  {QStringLiteral("objectUrl"), url},
                                                  {QStringLiteral("fileInfo"), QJsonObject{{QStringLiteral("shareUrl"), url}}}}}));
    }
    if (m.value(QLatin1String("edited")).toBool()) props.insert(QStringLiteral("edittime"), QString::number(timeMs + 120000));

    const QString link = QStringLiteral("https://amer.ng.msg.teams.microsoft.com/v1/users/ME/conversations/") + chat.id
        + (rootId.isEmpty() ? QString() : QStringLiteral(";messageid=") + rootId);
    QJsonObject out{{QStringLiteral("id"), id},
                    {QStringLiteral("clientmessageid"), id},
                    {QStringLiteral("composetime"), iso(timeMs)},
                    {QStringLiteral("originalarrivaltime"), iso(timeMs)},
                    {QStringLiteral("messagetype"), QStringLiteral("RichText/Html")},
                    {QStringLiteral("contenttype"), QStringLiteral("text")},
                    {QStringLiteral("from"), contactUrl(from.mri)},
                    {QStringLiteral("imdisplayname"), from.name},
                    {QStringLiteral("content"), html},
                    {QStringLiteral("conversationLink"), link},
                    {QStringLiteral("conversationid"), chat.id},
                    {QStringLiteral("properties"), props},
                    // Not a Teams field: the plain text, for quotes and the Activity feed's preview.
                    {QStringLiteral("preview"), m.value(QLatin1String("text")).toString().replace(mention, QStringLiteral("@")).left(120)}};
    if (chat.kind == QLatin1String("channel")) out.insert(QStringLiteral("rootMessageId"), rootId.isEmpty() ? id : rootId);
    const QString ref = m.value(QLatin1String("ref")).toString();
    if (!ref.isEmpty()) m_refs.insert(ref, {chat.id, id});
    return out;
}

ShowcaseData::Chat *ShowcaseData::chatById(const QString &id)
{
    for (Chat &c : m_chats)
        if (c.id == id) return &c;
    return nullptr;
}

const ShowcaseData::Chat *ShowcaseData::chatById(const QString &id) const
{
    for (const Chat &c : m_chats)
        if (c.id == id) return &c;
    return nullptr;
}

QJsonObject ShowcaseData::conversationsReply() const
{
    QJsonArray list;
    for (const Chat &chat : m_chats) {
        if (chat.messages.isEmpty()) continue;
        // The newest message of the conversation, its replies included.
        QJsonObject last;
        for (const auto &m : chat.messages)
            if (last.isEmpty() || m.toObject().value(QLatin1String("id")).toString().toLongLong() > last.value(QLatin1String("id")).toString().toLongLong())
                last = m.toObject();
        const qint64 lastId = last.value(QLatin1String("id")).toString().toLongLong();
        const bool oneToOne = chat.kind == QLatin1String("oneToOne");
        QJsonObject thread{{QStringLiteral("threadType"), chat.kind == QLatin1String("channel") ? QStringLiteral("space") : QStringLiteral("chat")},
                           {QStringLiteral("productThreadType"), oneToOne ? QStringLiteral("OneToOneChat") : QStringLiteral("Chat")}};
        if (oneToOne) thread.insert(QStringLiteral("uniquerosterthread"), QStringLiteral("true"));
        if (!chat.topic.isEmpty()) thread.insert(QStringLiteral("topic"), chat.topic);
        QJsonObject props{{QStringLiteral("consumptionhorizon"), QStringLiteral("%1;0;0").arg(chat.unread ? lastId - 1 : lastId)}};
        if (chat.pinned) props.insert(QStringLiteral("favorite"), QStringLiteral("true"));
        list.append(QJsonObject{{QStringLiteral("id"), chat.id}, {QStringLiteral("threadProperties"), thread},
                                {QStringLiteral("lastMessage"), last}, {QStringLiteral("properties"), props}});
    }
    return {{QStringLiteral("conversations"), list}};
}

QJsonObject ShowcaseData::chatsAndTeamsReply() const
{
    QJsonArray chats;
    for (const Chat &chat : m_chats) {
        if (chat.kind == QLatin1String("channel")) continue;
        QJsonArray members;
        for (const QString &k : chat.members) members.append(QJsonObject{{QStringLiteral("mri"), mriOf(k)}});
        chats.append(QJsonObject{{QStringLiteral("id"), chat.id}, {QStringLiteral("members"), members}});
    }
    QJsonArray teams;
    for (const auto &tv : m_teams) {
        const QJsonObject t = tv.toObject();
        const QJsonArray keys = t.value(QLatin1String("channels")).toArray();
        const QString teamId = m_chatIds.value(keys.at(0).toString()); // a team's thread is its first channel's
        QJsonArray channels;
        for (const auto &k : keys) {
            const Chat *chat = chatById(m_chatIds.value(k.toString()));
            if (!chat) continue;
            QJsonObject ch{{QStringLiteral("id"), chat->id}, {QStringLiteral("displayName"), chat->topic},
                           {QStringLiteral("isGeneral"), chat->id == teamId}, {QStringLiteral("groupId"), uuidFor(t.value(QLatin1String("name")).toString())},
                           {QStringLiteral("isMessageRead"), !chat->unread}};
            if (!chat->messages.isEmpty())
                ch.insert(QStringLiteral("lastMessage"), QJsonObject{{QStringLiteral("composetime"), chat->messages.last().toObject().value(QLatin1String("composetime"))}});
            channels.append(ch);
        }
        teams.append(QJsonObject{{QStringLiteral("id"), teamId}, {QStringLiteral("displayName"), t.value(QLatin1String("name"))}, {QStringLiteral("channels"), channels}});
    }
    return {{QStringLiteral("chats"), chats}, {QStringLiteral("teams"), teams}};
}

QJsonArray ShowcaseData::presenceReply(const QByteArray &body) const
{
    QJsonArray out;
    for (const auto &v : QJsonDocument::fromJson(body).array()) {
        const QString mri = v.toObject().value(QLatin1String("mri")).toString();
        const auto it = m_keyByMri.constFind(mri);
        if (it == m_keyByMri.cend()) continue;
        const QString availability = m_people.value(*it).presence;
        out.append(QJsonObject{{QStringLiteral("mri"), mri},
                               {QStringLiteral("presence"), QJsonObject{{QStringLiteral("availability"), availability}, {QStringLiteral("activity"), availability}}}});
    }
    return out;
}

QJsonObject ShowcaseData::profilesReply() const
{
    QJsonArray value;
    for (const Person &p : m_people)
        value.append(QJsonObject{{QStringLiteral("mri"), p.mri}, {QStringLiteral("displayName"), p.name}, {QStringLiteral("givenName"), p.given},
                                 {QStringLiteral("email"), p.email}, {QStringLiteral("jobTitle"), p.title}, {QStringLiteral("department"), QStringLiteral("Engineering")}});
    return {{QStringLiteral("value"), value}};
}

QJsonObject ShowcaseData::calendarReply() const
{
    QJsonArray value;
    const QDate today = QDateTime::fromMSecsSinceEpoch(m_now).date();
    for (const auto &v : m_dataset.value(QLatin1String("calendar")).toArray()) {
        const QJsonObject e = v.toObject();
        const QDate day = today.addDays(e.value(QLatin1String("day")).toInt());
        const auto at = [&](const char *key) {
            return QDateTime(day, QTime::fromString(e.value(QLatin1String(key)).toString(), QStringLiteral("HH:mm"))).toString(Qt::ISODate);
        };
        const QString subject = e.value(QLatin1String("subject")).toString();
        value.append(QJsonObject{{QStringLiteral("objectId"), uuidFor(subject)},
                                 {QStringLiteral("iCalUID"), uuidFor(QStringLiteral("ical ") + subject)},
                                 {QStringLiteral("subject"), subject},
                                 {QStringLiteral("startTime"), at("start")},
                                 {QStringLiteral("endTime"), at("end")},
                                 {QStringLiteral("location"), e.value(QLatin1String("location")).toString(QStringLiteral("Microsoft Teams Meeting"))},
                                 {QStringLiteral("organizerName"), m_people.value(e.value(QLatin1String("organizer")).toString()).name},
                                 {QStringLiteral("isOnlineMeeting"), true},
                                 {QStringLiteral("skypeTeamsDataObject"), QJsonObject{{QStringLiteral("cid"), m_chatIds.value(e.value(QLatin1String("chat")).toString())}}},
                                 {QStringLiteral("showAs"), QStringLiteral("Busy")},
                                 {QStringLiteral("myResponseType"), e.value(QLatin1String("response")).toString(QStringLiteral("Accepted"))}});
    }
    return {{QStringLiteral("value"), value}};
}

QJsonObject ShowcaseData::messagesReply(const QString &conversationId) const
{
    if (conversationId == QLatin1String("48:notifications")) return {{QStringLiteral("messages"), m_activity}};
    const Chat *chat = chatById(conversationId);
    QJsonArray list;
    if (chat)
        for (qsizetype i = chat->messages.size() - 1; i >= 0; --i) list.append(chat->messages.at(i)); // newest first
    return {{QStringLiteral("messages"), list}};
}

QJsonObject ShowcaseData::horizonsReply(const QString &conversationId) const
{
    // Everyone else has read the conversation: "Seen" under my newest message.
    const Chat *chat = chatById(conversationId);
    QJsonArray horizons;
    if (chat && !chat->messages.isEmpty()) {
        const QString last = chat->messages.last().toObject().value(QLatin1String("id")).toString();
        for (const QString &k : chat->members)
            horizons.append(QJsonObject{{QStringLiteral("id"), mriOf(k)}, {QStringLiteral("consumptionhorizon"), last + QStringLiteral(";0;0")}});
    }
    return {{QStringLiteral("id"), conversationId}, {QStringLiteral("consumptionhorizons"), horizons}};
}

QJsonObject ShowcaseData::membersReply(const QString &) const
{
    // A team's roster: everyone at the company.
    QJsonArray members;
    for (const Person &p : m_people) members.append(QJsonObject{{QStringLiteral("id"), p.mri}});
    return {{QStringLiteral("members"), members}};
}

ShowcaseData::Response ShowcaseData::file(const QString &path) const
{
    const QString clean = QDir::cleanPath(path);
    if (m_folder.isEmpty() || clean.startsWith(QLatin1String("..")) || clean.startsWith(QLatin1Char('/'))) return {404, {}, "text/plain"};
    QFile f(m_folder + QLatin1Char('/') + clean);
    if (!f.open(QIODevice::ReadOnly)) return {404, {}, "text/plain"};
    const QString suffix = QFileInfo(clean).suffix().toLower();
    const QByteArray type = suffix == QLatin1String("gif") ? "image/gif" : suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg") ? "image/jpeg" : "image/png";
    return {200, f.readAll(), type};
}

QJsonObject ShowcaseData::newMessageEvent(const Chat &, const QJsonObject &message) const
{
    QJsonObject resource = message;
    resource.remove(QStringLiteral("preview"));
    return {{QStringLiteral("type"), QStringLiteral("EventMessage")}, {QStringLiteral("resourceType"), QStringLiteral("NewMessage")},
            {QStringLiteral("resource"), resource}};
}

QJsonArray ShowcaseData::timeline(const QString &scene) const
{
    return m_dataset.value(QLatin1String("scenes")).toObject().value(scene).toArray();
}

QJsonObject ShowcaseData::arrive(const QJsonObject &entry)
{
    Chat *chat = chatById(m_chatIds.value(entry.value(QLatin1String("chat")).toString()));
    if (!chat) return {};
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const QString root = m_refs.value(entry.value(QLatin1String("thread")).toString()).second;
    const QJsonObject msg = message(*chat, entry, now, root);
    chat->messages.append(msg);
    return newMessageEvent(*chat, msg);
}

QJsonObject ShowcaseData::react(const QJsonObject &entry)
{
    const auto ref = m_refs.value(entry.value(QLatin1String("ref")).toString());
    Chat *chat = chatById(ref.first);
    if (!chat) return {};
    const QString key = entry.value(QLatin1String("key")).toString();
    const QString who = mriOf(entry.value(QLatin1String("who")).toString());
    for (qsizetype i = 0; i < chat->messages.size(); ++i) {
        QJsonObject m = chat->messages.at(i).toObject();
        if (m.value(QLatin1String("id")).toString() != ref.second) continue;
        QJsonObject props = m.value(QLatin1String("properties")).toObject();
        QJsonArray emotions = props.value(QLatin1String("emotions")).toArray();
        const QJsonObject user{{QStringLiteral("mri"), who}, {QStringLiteral("time"), QDateTime::currentMSecsSinceEpoch()},
                               {QStringLiteral("value"), QDateTime::currentMSecsSinceEpoch()}};
        bool found = false;
        for (qsizetype e = 0; e < emotions.size(); ++e) {
            QJsonObject emotion = emotions.at(e).toObject();
            if (emotion.value(QLatin1String("key")).toString() != key) continue;
            QJsonArray users = emotion.value(QLatin1String("users")).toArray();
            users.append(user);
            emotion.insert(QStringLiteral("users"), users);
            emotions.replace(e, emotion);
            found = true;
        }
        if (!found) emotions.append(QJsonObject{{QStringLiteral("key"), key}, {QStringLiteral("users"), QJsonArray{user}}});
        props.insert(QStringLiteral("emotions"), emotions);
        m.insert(QStringLiteral("properties"), props);
        chat->messages.replace(i, m);
        QJsonObject resource = m;
        resource.remove(QStringLiteral("preview"));
        return {{QStringLiteral("type"), QStringLiteral("EventMessage")}, {QStringLiteral("resourceType"), QStringLiteral("MessageUpdate")},
                {QStringLiteral("resource"), resource}};
    }
    return {};
}

QJsonObject ShowcaseData::typing(const QJsonObject &entry) const
{
    const QString id = m_chatIds.value(entry.value(QLatin1String("chat")).toString());
    const QString who = mriOf(entry.value(QLatin1String("who")).toString());
    return {{QStringLiteral("type"), QStringLiteral("EventMessage")}, {QStringLiteral("resourceType"), QStringLiteral("NewMessage")},
            {QStringLiteral("resource"), QJsonObject{{QStringLiteral("messagetype"), QStringLiteral("Control/Typing")},
                                                     {QStringLiteral("conversationLink"), QStringLiteral("https://amer.ng.msg.teams.microsoft.com/v1/users/ME/conversations/") + id},
                                                     {QStringLiteral("from"), contactUrl(who)},
                                                     {QStringLiteral("imdisplayname"), QString()}}}};
}

ShowcaseData::Response ShowcaseData::respond(const QByteArray &method, const QUrl &url, const QByteArray &body)
{
    const QString path = url.path();
    const QUrlQuery query(url);
    // Sign-in: a token for anything asked; the Skype token with its region and media gateway.
    if (path.endsWith(QLatin1String("/oauth2/v2.0/token")) || path.endsWith(QLatin1String("/oauth2/token")))
        return {200, bytes(QJsonObject{{QStringLiteral("access_token"), QStringLiteral("showcase")},
                                       {QStringLiteral("refresh_token"), QStringLiteral("showcase-session")},
                                       {QStringLiteral("expires_in"), 86400}})};
    if (path.endsWith(QLatin1String("/authsvc/v1.0/authz")))
        return {200, bytes(QJsonObject{{QStringLiteral("tokens"), QJsonObject{{QStringLiteral("skypeToken"), QStringLiteral("showcase")}, {QStringLiteral("expiresIn"), 86400}}},
                                       {QStringLiteral("region"), QStringLiteral("amer")},
                                       {QStringLiteral("regionGtms"), QJsonObject{{QStringLiteral("amsV2"), QStringLiteral("https://showcase.invalid/")}}}})};
    if (path.endsWith(QLatin1String("/users/ME/properties")) && method == "GET") {
        const Person self = m_people.value(m_selfKey);
        return {200, bytes(QJsonObject{{QStringLiteral("skypeName"), m_self.mid(2)},
                                       {QStringLiteral("userDetails"), json(QJsonObject{{QStringLiteral("name"), self.name}, {QStringLiteral("upn"), self.email}})}})};
    }
    // Pictures: the dataset's files (messages), the people's avatars.
    if (path.startsWith(QLatin1String("/showcase/"))) return file(path.mid(10));
    if (path.contains(QLatin1String("/profilepicturev2/"))) {
        const QString mri = QUrl::fromPercentEncoding(path.section(QLatin1Char('/'), -1).toUtf8());
        return file(m_people.value(m_keyByMri.value(mri)).avatar);
    }
    if (path.endsWith(QLatin1String("/api/v1/teams/users/me"))) return {200, bytes(chatsAndTeamsReply())};
    if (path.endsWith(QLatin1String("/customemoji/metadata"))) return {200, bytes(QJsonObject{{QStringLiteral("categories"), QJsonArray{}}})};
    if (path.endsWith(QLatin1String("/beta/users/fetchShortProfile"))) return {200, bytes(profilesReply())};
    if (path.endsWith(QLatin1String("/presence/getpresence/"))) return {200, bytes(presenceReply(body))};
    if (path.endsWith(QLatin1String("/calendarView"))) return {200, bytes(calendarReply())};
    if (path.endsWith(QLatin1String("/consumptionhorizons"))) return {200, bytes(horizonsReply(idAfter(path, QStringLiteral("threads"))))};
    if (path.contains(QLatin1String("/v1/threads/")) && path.endsWith(QLatin1String("/members")) && method == "GET")
        return {200, bytes(membersReply(idAfter(path, QStringLiteral("threads"))))};
    if (path.endsWith(QLatin1String("/users/ME/conversations")) && method == "GET") return {200, bytes(conversationsReply())};

    const QString conversation = idAfter(path, QStringLiteral("conversations")).section(QLatin1Char(';'), 0, 0);
    if (path.endsWith(QLatin1String("/messages")) && method == "GET") return {200, bytes(messagesReply(conversation))};
    // Sending: my message joins the conversation (a channel reply its thread).
    if (path.endsWith(QLatin1String("/messages")) && method == "POST") {
        Chat *chat = chatById(conversation);
        const QJsonObject sent = QJsonDocument::fromJson(body).object();
        const QString type = sent.value(QLatin1String("messagetype")).toString();
        if (!chat || type.startsWith(QLatin1String("Control/"))) return {201, "{}"};
        const QString target = idAfter(path, QStringLiteral("conversations"));
        const QString root = target.contains(QLatin1String(";messageid=")) ? target.section(QLatin1String(";messageid="), 1) : QString();
        QJsonObject msg = message(*chat, QJsonObject{{QStringLiteral("from"), m_selfKey}}, QDateTime::currentMSecsSinceEpoch(), root);
        msg.insert(QStringLiteral("content"), sent.value(QLatin1String("content")));
        if (sent.contains(QLatin1String("properties"))) msg.insert(QStringLiteral("properties"), sent.value(QLatin1String("properties")));
        chat->messages.append(msg);
        return {201, bytes(QJsonObject{{QStringLiteral("OriginalArrivalTime"), msg.value(QLatin1String("id")).toString().toLongLong()}})};
    }
    // My reaction added or taken back.
    if (path.endsWith(QLatin1String("/properties")) && query.queryItemValue(QStringLiteral("name")) == QLatin1String("emotions")) {
        Chat *chat = chatById(conversation);
        const QString messageId = idAfter(path, QStringLiteral("messages"));
        const QString key = QJsonDocument::fromJson(body).object().value(QLatin1String("emotions")).toObject().value(QLatin1String("key")).toString();
        if (chat)
            for (qsizetype i = 0; i < chat->messages.size(); ++i) {
                QJsonObject m = chat->messages.at(i).toObject();
                if (m.value(QLatin1String("id")).toString() != messageId) continue;
                QJsonObject props = m.value(QLatin1String("properties")).toObject();
                QJsonArray emotions = props.value(QLatin1String("emotions")).toArray();
                QJsonArray kept;
                bool had = false;
                for (const auto &ev : emotions) {
                    QJsonObject e = ev.toObject();
                    if (e.value(QLatin1String("key")).toString() == key) {
                        had = true;
                        QJsonArray users;
                        for (const auto &u : e.value(QLatin1String("users")).toArray())
                            if (u.toObject().value(QLatin1String("mri")).toString() != m_self) users.append(u);
                        if (method == "PUT")
                            users.append(QJsonObject{{QStringLiteral("mri"), m_self}, {QStringLiteral("time"), QDateTime::currentMSecsSinceEpoch()}});
                        e.insert(QStringLiteral("users"), users);
                    }
                    kept.append(e);
                }
                if (!had && method == "PUT")
                    kept.append(QJsonObject{{QStringLiteral("key"), key},
                                            {QStringLiteral("users"), QJsonArray{QJsonObject{{QStringLiteral("mri"), m_self}, {QStringLiteral("time"), QDateTime::currentMSecsSinceEpoch()}}}}});
                props.insert(QStringLiteral("emotions"), kept);
                m.insert(QStringLiteral("properties"), props);
                chat->messages.replace(i, m);
            }
        return {200, "{}"};
    }
    // Read markers: the conversation is read now.
    if (path.endsWith(QLatin1String("/properties")) && query.queryItemValue(QStringLiteral("name")) == QLatin1String("consumptionhorizon")) {
        if (Chat *chat = chatById(conversation)) chat->unread = false;
        return {200, "{}"};
    }
    // Everything else (presence reports, endpoints, notes, a search): taken, with nothing to say.
    return {200, "{}"};
}
