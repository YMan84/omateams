#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <memory>

class QIODevice;
class QNetworkReply;
class TokenStore;

// Showcase mode (OMATEAMS_SHOWCASE=<folder>, the repository's showcase/): the app runs on a made-up
// company read from <folder>/showcase.json, for screenshots and promo videos, and never reaches the
// network, the keychain or the operator's own data. Every network request of the app (NetworkAccess)
// is answered by ShowcaseData in the shapes the Teams services use, so the real code paths draw
// it; the sign-in is a session in memory; Trouter does not connect, and the scene's timeline
// (typing, messages arriving, reactions) is handed to it as pushes. main() calls isolate() first:
// the run gets fresh, temporary XDG folders, so the message database, settings and caches are its own.
namespace Showcase {

bool active();
// The dataset folder (OMATEAMS_SHOWCASE), "" when not in showcase mode.
QString folder();
// Before QApplication: fresh temporary XDG_CONFIG/CACHE/DATA/STATE_HOME for this run.
void isolate();
// The folder the Theme reads, for a fixed look (OMATEAMS_SHOWCASE_THEME=<an Omarchy theme's name>,
// its colors.toml copied into the run's folder); "" follows the live Omarchy theme.
QString themeDirectory();
// A session in memory (no keychain), for OAuth.
std::unique_ptr<TokenStore> tokenStore();
// Starts the scene's timeline (OMATEAMS_SHOWCASE_SCENE, else "default") once the app is up.
void startTimeline();

// Pushes from the timeline, as Trouter would deliver them; Trouter forwards these in showcase mode.
class Hub : public QObject
{
    Q_OBJECT
public:
    static Hub *instance();
signals:
    void eventMessage(const QJsonObject &event);
    void presence(const QJsonArray &presences);
    // A conversation to show (the window opens it, as a notification's Open does), and a channel
    // thread to open beside it.
    void openConversation(const QString &id);
    void openThread(const QString &postId);
};

} // namespace Showcase

// The made-up company and its conversations, answering requests in the Teams services' shapes.
// Pure apart from reading media files from its folder: the tests build one from a JSON object.
class ShowcaseData
{
public:
    struct Response {
        int status = 200;
        QByteArray body = "{}";
        QByteArray contentType = "application/json";
    };

    // `nowMs` anchors every relative time of the dataset ("ago" minutes, calendar "day" offsets).
    ShowcaseData(const QJsonObject &dataset, qint64 nowMs, const QString &folder = {});
    static ShowcaseData &shared(); // the one of showcase mode, from Showcase::folder()

    Response respond(const QByteArray &method, const QUrl &url, const QByteArray &body);

    QString selfMri() const { return m_self; }
    QString mriOf(const QString &personKey) const { return m_people.value(personKey).mri; }
    QString conversationId(const QString &chatKey) const { return m_chatIds.value(chatKey); }
    QString messageId(const QString &ref) const { return m_refs.value(ref).second; }
    // The scene's timeline entries, in order.
    QJsonArray timeline(const QString &scene) const;
    // A timeline "message" arrives: added to its conversation; the push event that announces it.
    QJsonObject arrive(const QJsonObject &entry);
    // A timeline "reaction": added; the push event that announces the change.
    QJsonObject react(const QJsonObject &entry);
    // A timeline "typing": the push event.
    QJsonObject typing(const QJsonObject &entry) const;

private:
    struct Person {
        QString key, mri, name, given, email, title, presence, avatar;
    };
    struct Chat {
        QString key, id, topic, kind; // kind: oneToOne, group, channel
        QStringList members;          // person keys, me included
        bool pinned = false, unread = false;
        QJsonArray messages;          // Teams-shaped, oldest first
    };
    void addPerson(const QJsonObject &p, bool self);
    void addMessages(Chat &chat, const QJsonArray &list, const QString &rootId);
    QJsonObject message(const Chat &chat, const QJsonObject &m, qint64 timeMs, const QString &rootId);
    QJsonObject conversationsReply() const;
    QJsonObject chatsAndTeamsReply() const;
    QJsonArray presenceReply(const QByteArray &body) const;
    QJsonObject profilesReply() const;
    QJsonObject calendarReply() const;
    QJsonObject messagesReply(const QString &conversationId) const;
    QJsonObject horizonsReply(const QString &conversationId) const;
    QJsonObject membersReply(const QString &threadId) const;
    Response file(const QString &path) const;
    Chat *chatById(const QString &id);
    const Chat *chatById(const QString &id) const;
    QString contactUrl(const QString &mri) const;
    QString nameOf(const QString &mri) const;
    QJsonObject newMessageEvent(const Chat &chat, const QJsonObject &message) const;

    QJsonObject m_dataset;
    qint64 m_now;
    QString m_folder;
    QString m_self;                              // my MRI
    QString m_selfKey;
    QHash<QString, Person> m_people;             // by key
    QHash<QString, QString> m_keyByMri;
    QVector<Chat> m_chats;
    QHash<QString, QString> m_chatIds;           // chat key -> conversation id
    QHash<QString, QPair<QString, QString>> m_refs; // message ref -> (conversation id, message id)
    QJsonArray m_activity;                       // the Activity feed's messages
    QJsonArray m_teams;                          // [{name, channels: [chat keys]}]
    qint64 m_nextId = 0;
};

// The network manager every client of the app uses: in showcase mode its requests are answered by
// ShowcaseData and never leave the process; otherwise it is QNetworkAccessManager as it is.
class NetworkAccess : public QNetworkAccessManager
{
    Q_OBJECT
public:
    using QNetworkAccessManager::QNetworkAccessManager;

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &request, QIODevice *outgoingData = nullptr) override;
};
