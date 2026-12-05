#pragma once

#include <QAbstractListModel>
#include <QSortFilterProxyModel>
#include <QDateTime>
#include <QJsonObject>
#include <QStringList>
#include <QVariantList>
#include <QVector>
#include <QString>

struct ConversationItem {
    QString id;
    QString title;
    QString type;
    QString preview;        // text of the last message
    qint64 lastActivity = 0; // ms since epoch of the last message
    QString lastMessageId;
    bool unread = false;
    bool hasTopic = false;  // a title chosen by people; otherwise it is made from member names
    QString peerMri;        // one-to-one chats: the other person
    QString lastFromMri;    // who sent the last message
    bool pinned = false;    // Teams "favorite": kept at the top
    bool muted = false;     // Teams "alerts" off: no notifications
    bool notMember = false; // the service says we are no longer in this chat: it cannot be read, it is never unread
};

class ConversationModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles { IdRole = Qt::UserRole + 1, TitleRole, TypeRole, PreviewRole, LastActivityRole, UnreadRole, PeerRole, PinnedRole, MutedRole, NotMemberRole };
    explicit ConversationModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    // Rows are kept sorted by lastActivity, newest first.
    void setItems(const QVector<ConversationItem> &items);
    // Inserts or replaces the conversation with the same id, moving it to its sorted place.
    void upsert(const ConversationItem &item);
    const ConversationItem *find(const QString &id) const;
    void setUnread(const QString &id, bool unread);
    // The chat can no longer be read: marked so, and read for good.
    void setNotMember(const QString &id);
    void setFlags(const QString &id, bool pinned, bool muted);
    void setTitle(const QString &id, const QString &title);
    void setPeer(const QString &id, const QString &peerMri);
    int unreadCount() const;
    void remove(const QString &id);
    // The rows in the list's order.
    const QVector<ConversationItem> &items() const { return m_items; }
private:
    QVector<ConversationItem> m_items;
};

struct CalendarEvent {
    QString id;
    QString subject;
    QDateTime start;
    QDateTime end;
    QString location;
    QString organizer;
    QString chatId;   // the meeting chat, for Teams meetings
    QString showAs;   // Busy, Tentative, Free, Oof...
    QString joinUrl;  // Teams meeting link
    QString iCalUid;  // to find the same event in Microsoft Graph
    QString myResponse; // Accepted, Declined, TentativelyAccepted, NotResponded, Organizer...
    bool online = false;
};

// Events of one week, by start time; the "day" role is the section (a localized date).
class CalendarModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles { IdRole = Qt::UserRole + 1, SubjectRole, StartRole, EndRole, TimeRangeRole, DayRole,
                 LocationRole, OrganizerRole, ChatIdRole, OnlineRole, ShowAsRole, AllDayRole, NowRole, JoinUrlRole,
                 ICalUidRole, MyResponseRole };
    explicit CalendarModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void setItems(const QVector<CalendarEvent> &items);
    const QVector<CalendarEvent> &items() const { return m_items; }
    void setMyResponse(const QString &iCalUid, const QString &response);
private:
    QVector<CalendarEvent> m_items;
};

// Chat list filter: title text and, optionally, unread chats only.
class ConversationFilter : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;
    void setUnreadOnly(bool on)
    {
        if (m_unreadOnly == on) return;
        beginFilterChange();
        m_unreadOnly = on;
        endFilterChange();
    }
protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override
    {
        if (!QSortFilterProxyModel::filterAcceptsRow(row, parent)) return false;
        return !m_unreadOnly || sourceModel()->index(row, 0, parent).data(ConversationModel::UnreadRole).toBool();
    }
private:
    bool m_unreadOnly = false;
};

struct ActivityItem {
    QString id, type, subtype, who, whoMri, text, preview, where, threadId, messageId;
    QString replyChainId; // a channel reply's post (sourceReplyChainId); the message itself for a post
    qint64 timestamp = 0;
    bool read = false;
};

// The activity feed (mentions, replies, reactions), newest first.
class ActivityModel : public QAbstractListModel
{
    Q_OBJECT
public:
    void markAllRead();
    // One entry read, in place (its row stays: a click handler running in it carries on).
    void markRead(const QString &id);
    const QVector<ActivityItem> &items() const { return m_items; }
    enum Roles { IdRole = Qt::UserRole + 1, WhoRole, WhoMriRole, TextRole, PreviewRole, WhereRole, ThreadIdRole, MessageIdRole,
                 TimestampRole, ReadRole };
    explicit ActivityModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void setItems(const QVector<ActivityItem> &items);
    int unreadCount() const;
private:
    QVector<ActivityItem> m_items;
};

struct ChannelItem {
    QString id;       // conversation id of the channel ("19:...@thread.tacv2")
    QString name;
    QString teamId;
    QString teamName;
    QString groupId;  // the team's Microsoft 365 group (for its SharePoint files)
    bool general = false;
    bool unread = false;
    qint64 lastActivity = 0;
};

// Channels of all the user's teams, grouped by team (ListView sections on "team").
class ChannelModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles { IdRole = Qt::UserRole + 1, NameRole, TeamRole, GeneralRole, UnreadRole, LastActivityRole };
    explicit ChannelModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void setItems(const QVector<ChannelItem> &items);
    const ChannelItem *find(const QString &id) const;
    void updateActivity(const QString &id, qint64 lastActivity, bool unread);
    const QVector<ChannelItem> &items() const { return m_items; }
private:
    QVector<ChannelItem> m_items;
};

struct MessageItem {
    QString id;
    QString clientMessageId;
    QString from;
    QString fromId;      // sender MRI
    QString content;     // plain text
    QString richText;    // the same text, escaped, with clickable links
    QStringList images;  // remote URLs of pictures in the message
    QVariantList files;  // [{name, type, url}]
    QVariantList reactions; // [{key, emoji, count, mine, names}]
    bool edited = false;
    bool deleted = false;
    bool mentionsMe = false;
    int seenCount = -1;  // own newest message only: how many others read it (-1: not shown)
    int seenTotal = 0;
    QString time;
    qint64 timestamp = 0;
    bool mine = false;
    // A reply's quoted message (Content::parseContent): who wrote it, its text, its time.
    QString quoteFrom;
    QString quoteText;
    qint64 quoteTime = 0;
    QString rootId;      // channels: id of the post this message belongs to (itself for a post)
    int replyCount = 0;  // channels, posts only: replies loaded so far
    // Channels, posts only: the time of the post's newest reply (its own time without one). Teams
    // orders a channel's posts by it: a post with a new reply moves down to the newest.
    qint64 activity = 0;
};

// Rows are newest first, to match a ListView with verticalLayoutDirection: BottomToTop.
class MessageModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles { IdRole = Qt::UserRole + 1, FromRole, ContentRole, TimeRole, TimestampRole, MineRole, ReplyCountRole, FromIdRole,
                 RichTextRole, ImagesRole, FilesRole, ReactionsRole,
                 EditedRole, DeletedRole, MentionsMeRole, SeenCountRole, SeenTotalRole,
                 QuoteFromRole, QuoteTextRole, QuoteTimeRole, RootIdRole };
    explicit MessageModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void setItems(const QVector<MessageItem> &items);
    // `newestFirst` is a fresh page of the same conversation: adds the messages not shown
    // yet at the top (newest end) and updates the content of the ones already shown.
    void merge(const QVector<MessageItem> &newestFirst);
    // Whether a fresh newest page reaches back to what is shown: it holds a message shown, or its
    // oldest is no newer than the newest shown. Then merge fills it in without a gap; otherwise
    // (more messages came than a page holds, since the rows shown were saved) it must replace them.
    bool reaches(const QVector<MessageItem> &newestFirst) const;
    // An older history page (newest first): appended after the oldest row, skipping known ids.
    void appendOlder(const QVector<MessageItem> &newestFirst);
    void setReplyCount(const QString &id, int count);
    // Channels: a post's activity (a newer reply came), and the rows put back in activity order by
    // moving the ones out of place (no reset: the view keeps its place).
    void setActivity(const QString &id, qint64 activity);
    void keepActivityOrder();
    void setReactions(const QString &id, const QVariantList &reactions);
    // Read position (message id) of every other member: drives the "seen" mark on my newest message.
    void setReadHorizons(const QList<qint64> &horizons);
    // Whether this conversation has read positions (a chat; not a channel or a thread): then my newest
    // message carries its mark from the start, seenCount 0 ("sent") until the positions say more, so
    // the mark's place is there before they arrive.
    void setTracksReads(bool tracks);
    const MessageItem *find(const QString &id) const;
    // The row of a message (for positioning the view on it), or -1.
    Q_INVOKABLE int rowOf(const QString &id) const;
    const QVector<MessageItem> &items() const { return m_items; }
private:
    void updateSeen();
    QVector<MessageItem> m_items;
    QList<qint64> m_horizons;
    bool m_tracksReads = false;
};

// A message picked to be quoted in the next one sent (Teams' "Reply with quote"). Backend keeps one
// for the chat and one for the open thread, each picked from its own list, so a quote chosen in one
// is never sent from the other.
struct PendingQuote
{
    QString id, mri, who, text;
    bool isEmpty() const { return id.isEmpty(); }
    // Picks the message from the list; false, and nothing changed, when it is not in it.
    bool pick(const MessageModel &model, const QString &messageId);
    // The quote to put before the message's text (replyQuoteHtml), leaving nothing pending; "" when none.
    // With `properties`, the message's properties get Teams' qtdMsgs naming the quoted message too.
    QString take(QJsonObject *properties = nullptr);
};

// Where a click on a reply's quote goes (Backend::jumpToQuote): from the thread pane, the quoted
// message in the open thread; a message the chat shows, scrolled to with nothing reloaded; else the
// database (Backend::jumpToMessage), which may not have it.
enum class QuoteTarget { Thread, Chat, Store };

// Every chat and channel for "Go to chat" (Ctrl+G), newest activity first: {id, name, detail, glyph}.
// A channel is "Team › Channel", once even when it is also shown among the chats; a chat we are no
// longer in is left out (it cannot be read).
QVariantList goToTargets(const ConversationModel &chats, const ChannelModel &channels);
QuoteTarget quoteTarget(const MessageModel &chat, const MessageModel &thread, const QString &messageId, bool fromThread);
