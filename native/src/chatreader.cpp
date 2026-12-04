#include "chatreader.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace {
const QString kOneToOne = QStringLiteral("one-to-one chat");
const QString kChannel = QStringLiteral("channel");

QString kindOf(const QString &id, const QString &title)
{
    if (id.startsWith(QLatin1String("48:"))) return QStringLiteral("notes");
    if (id.endsWith(QLatin1String("@unq.gbl.spaces"))) return kOneToOne;
    if (id.startsWith(QLatin1String("19:meeting_"))) return QStringLiteral("meeting chat");
    // The chats file names a channel "Team › Channel"; without a title, only a channel's own id form tells.
    if (title.isEmpty() ? id.endsWith(QLatin1String("@thread.tacv2")) : title.contains(QStringLiteral(" › "))) return kChannel;
    return QStringLiteral("group chat");
}

QStringList words(const QString &query) { return query.toLower().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts); }

bool hasWords(const QString &title, const QStringList &words)
{
    const QString lower = title.toLower();
    for (const QString &w : words)
        if (!lower.contains(w)) return false;
    return !words.isEmpty();
}

bool isPost(const MessageItem &m) { return m.rootId.isEmpty() || m.rootId == m.id; }

QString cut(const QString &s, int max) { return s.size() <= max ? s : s.left(max - 1).trimmed() + QStringLiteral("…"); }

QString iso(qint64 ms)
{
    const QDateTime local = QDateTime::fromMSecsSinceEpoch(ms);
    return local.toOffsetFromUtc(local.offsetFromUtc()).toString(Qt::ISODate);
}

QString fileUrl(const QVariantMap &file)
{
    const QString share = file.value(QStringLiteral("shareUrl")).toString();
    return share.isEmpty() ? file.value(QStringLiteral("url")).toString() : share;
}

// A message as printed: `marker` (a channel's #post or ↳ #post) and the time, the author, the text
// with its further lines indented, then the quote and what is attached on lines of their own.
QString messageText(const MessageItem &m, const QString &marker)
{
    QString out = (marker.isEmpty() ? QString() : marker + QStringLiteral("  ")) + ChatReader::when(m.timestamp) + QStringLiteral("  ") + m.from +
                  (m.mine ? QStringLiteral(" (me)") : QString()) + QLatin1Char(':');
    QStringList extras;
    if (!m.quoteFrom.isEmpty() || !m.quoteText.isEmpty())
        extras << QStringLiteral("> %1: %2").arg(m.quoteFrom, cut(m.quoteText.simplified(), 300));
    QStringList attached;
    for (int i = 0; i < m.images.size(); ++i) attached << QStringLiteral("[picture]");
    for (const QVariant &f : m.files) {
        const QVariantMap file = f.toMap();
        attached << QStringLiteral("[file %1 %2]").arg(file.value(QStringLiteral("name")).toString(), fileUrl(file)).simplified();
    }
    QStringList reactions;
    for (const QVariant &r : m.reactions) {
        const QVariantMap reaction = r.toMap();
        const QString names = reaction.value(QStringLiteral("names")).toString();
        reactions << reaction.value(QStringLiteral("emoji")).toString() + QLatin1Char(' ') +
                         (names.isEmpty() ? reaction.value(QStringLiteral("count")).toString() : names);
    }
    if (!reactions.isEmpty()) attached << QStringLiteral("reactions: ") + reactions.join(QStringLiteral("; "));
    if (m.edited) attached << QStringLiteral("(edited)");
    if (m.mentionsMe) attached << QStringLiteral("(mentions me)");
    if (!attached.isEmpty()) extras << attached.join(QStringLiteral("  "));

    QString text = m.content;
    text.remove(QLatin1Char('\r'));
    const QStringList lines = text.trimmed().split(QLatin1Char('\n'));
    if (m.deleted) out += QStringLiteral(" (deleted)");
    else if (!lines.first().isEmpty()) out += QLatin1Char(' ') + lines.first();
    else if (extras.isEmpty()) out += QStringLiteral(" (no text)");
    for (int i = 1; i < lines.size(); ++i) out += QStringLiteral("\n    ") + lines[i];
    for (const QString &e : extras) out += QStringLiteral("\n    ") + e;
    return out;
}

QJsonObject messageJson(const MessageItem &m, bool channel)
{
    QJsonObject o{{QStringLiteral("id"), m.id},
                  {QStringLiteral("time"), iso(m.timestamp)},
                  {QStringLiteral("author"), m.from},
                  {QStringLiteral("mine"), m.mine},
                  {QStringLiteral("text"), m.deleted ? QString() : m.content}};
    if (channel) o.insert(QStringLiteral("rootId"), isPost(m) ? m.id : m.rootId);
    if (!m.quoteFrom.isEmpty() || !m.quoteText.isEmpty())
        o.insert(QStringLiteral("quote"), QJsonObject{{QStringLiteral("from"), m.quoteFrom}, {QStringLiteral("text"), m.quoteText}});
    if (!m.images.isEmpty()) o.insert(QStringLiteral("pictures"), int(m.images.size()));
    QJsonArray files;
    for (const QVariant &f : m.files)
        files.append(QJsonObject{{QStringLiteral("name"), f.toMap().value(QStringLiteral("name")).toString()}, {QStringLiteral("url"), fileUrl(f.toMap())}});
    if (!files.isEmpty()) o.insert(QStringLiteral("files"), files);
    QJsonArray reactions;
    for (const QVariant &r : m.reactions) {
        const QVariantMap reaction = r.toMap();
        reactions.append(QJsonObject{{QStringLiteral("emoji"), reaction.value(QStringLiteral("emoji")).toString()},
                                     {QStringLiteral("count"), reaction.value(QStringLiteral("count")).toInt()},
                                     {QStringLiteral("names"), reaction.value(QStringLiteral("names")).toString()}});
    }
    if (!reactions.isEmpty()) o.insert(QStringLiteral("reactions"), reactions);
    if (m.edited) o.insert(QStringLiteral("edited"), true);
    if (m.deleted) o.insert(QStringLiteral("deleted"), true);
    if (m.mentionsMe) o.insert(QStringLiteral("mentionsMe"), true);
    return o;
}

QJsonObject conversationJson(const ChatReader::Conversation &c)
{
    QJsonObject o{{QStringLiteral("id"), c.id}, {QStringLiteral("title"), c.title}, {QStringLiteral("kind"), c.kind}, {QStringLiteral("kept"), c.kept}};
    if (c.newest > 0) o.insert(QStringLiteral("newest"), iso(c.newest));
    return o;
}

QString json(const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)) + QLatin1Char('\n'); }

QString heading(const ChatReader::Conversation &c)
{
    return QStringLiteral("%1 (%2, %3)").arg(c.title.isEmpty() ? QStringLiteral("(no title)") : c.title, c.kind, c.id);
}

ChatReader::Output error(const QString &text, bool asJson)
{
    return {asJson ? json({{QStringLiteral("error"), text}}) : text + QLatin1Char('\n'), 1};
}

QString postId(QString post) { return post.startsWith(QLatin1Char('#')) ? post.mid(1) : post; }
}

ChatReader::ChatReader(const MessageStore &store, const QString &chatsFile) : m_store(store), m_chatsFile(chatsFile) {}

QString ChatReader::when(qint64 ms) { return QDateTime::fromMSecsSinceEpoch(ms).toString(QStringLiteral("yyyy-MM-dd HH:mm")); }

QVector<ChatReader::Conversation> ChatReader::conversations() const
{
    const QHash<QString, MessageStore::Kept> kept = m_store.keptConversationsStats();
    QVector<Conversation> out;
    QSet<QString> seen;
    QFile file(m_chatsFile);
    if (file.open(QIODevice::ReadOnly)) {
        // title, last message, unread mark, id (chatrows.h)
        for (const QString &line : QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList fields = line.split(QLatin1Char('\t'));
            if (fields.size() < 4 || fields[3].isEmpty() || seen.contains(fields[3])) continue;
            seen.insert(fields[3]);
            const MessageStore::Kept k = kept.value(fields[3]);
            out.push_back({fields[3], fields[0], kindOf(fields[3], fields[0]), k.count, k.newest});
        }
    }
    QVector<Conversation> rest;
    for (auto it = kept.cbegin(); it != kept.cend(); ++it)
        if (!seen.contains(it.key())) rest.push_back({it.key(), QString(), kindOf(it.key(), QString()), it->count, it->newest});
    std::sort(rest.begin(), rest.end(), [](const Conversation &a, const Conversation &b) { return a.newest > b.newest; });
    return out + rest;
}

ChatReader::Found ChatReader::find(const QString &query, Prefer prefer) const
{
    const QVector<Conversation> all = conversations();
    const QString wanted = query.trimmed();
    for (const Conversation &c : all)
        if (c.id == wanted) return {true, c, {}};
    const QStringList w = words(wanted);
    QVector<Conversation> matches;
    for (const Conversation &c : all)
        if (hasWords(c.title, w)) matches.push_back(c);
    if (matches.size() == 1) return {true, matches.first(), {}};
    // One with nothing kept cannot be read: it only decides when none has anything.
    QVector<Conversation> pool;
    for (const Conversation &c : matches)
        if (c.kept > 0) pool.push_back(c);
    if (pool.isEmpty()) pool = matches;
    if (pool.size() == 1) return {true, pool.first(), {}};
    const auto only = [&](auto keep) -> std::optional<Conversation> {
        std::optional<Conversation> one;
        for (const Conversation &c : pool) {
            if (!keep(c)) continue;
            if (one) return std::nullopt;
            one = c;
        }
        return one;
    };
    // "Sean" is the person before a group chat that happens to be called "Sean".
    const QString preferred = prefer == Prefer::Channels ? kChannel : kOneToOne;
    if (auto kind = only([&](const Conversation &c) { return c.kind == preferred; })) return {true, *kind, {}};
    if (auto exact = only([&](const Conversation &c) { return c.title.compare(wanted, Qt::CaseInsensitive) == 0; })) return {true, *exact, {}};
    return {false, {}, pool};
}

QString ChatReader::conversationLine(const Conversation &c) const
{
    const QString kept = c.kept == 0 ? QStringLiteral("nothing kept") : QStringLiteral("%1 kept, newest %2").arg(c.kept).arg(when(c.newest));
    return QStringLiteral("%1  (%2, %3)  %4").arg(c.title.isEmpty() ? QStringLiteral("(no title)") : c.title, c.kind, kept, c.id);
}

ChatReader::Output ChatReader::notFound(const QString &query, const Found &found, bool asJson) const
{
    const QString text = found.candidates.isEmpty()
                             ? QStringLiteral("No conversation matches \"%1\"; `omateams-read chats` lists them.").arg(query.trimmed())
                             : QStringLiteral("\"%1\" matches %2 conversations; name one by its id, or with more of its title:").arg(query.trimmed()).arg(found.candidates.size());
    if (asJson) {
        QJsonArray candidates;
        for (const Conversation &c : found.candidates) candidates.append(conversationJson(c));
        return {json({{QStringLiteral("error"), text}, {QStringLiteral("candidates"), candidates}}), 2};
    }
    QString out = text + QLatin1Char('\n');
    for (const Conversation &c : found.candidates) out += QStringLiteral("  ") + conversationLine(c) + QLatin1Char('\n');
    return {out, 2};
}

ChatReader::Output ChatReader::chats(const QString &query, bool asJson) const
{
    const QStringList w = words(query);
    QString out;
    QJsonArray list;
    for (const Conversation &c : conversations()) {
        if (!w.isEmpty() && !hasWords(c.title, w)) continue;
        out += conversationLine(c) + QLatin1Char('\n');
        list.append(conversationJson(c));
    }
    if (asJson) return {json({{QStringLiteral("conversations"), list}}), 0};
    if (out.isEmpty()) return {QStringLiteral("No conversation matches \"%1\".\n").arg(query.trimmed()), 2};
    return {out, 0};
}

ChatReader::Output ChatReader::last(const QString &chat, int count, bool asJson) const
{
    const Found found = find(chat, Prefer::Chats);
    if (!found.ok) return notFound(chat, found, asJson);
    const Conversation &c = found.conversation;
    const bool channel = c.kind == kChannel;
    QVector<MessageItem> messages;
    for (const MessageItem &m : m_store.newest(c.id, count * 2 + 20))
        if (!m.deleted && messages.size() < count) messages.push_back(m);
    std::reverse(messages.begin(), messages.end());

    if (asJson) {
        QJsonArray list;
        for (const MessageItem &m : messages) list.append(messageJson(m, channel));
        return {json({{QStringLiteral("conversation"), conversationJson(c)}, {QStringLiteral("messages"), list}}), 0};
    }
    QString out = heading(c) + QLatin1Char('\n');
    out += QStringLiteral("The %1 newest messages kept, oldest first").arg(messages.size());
    if (messages.size() < count)
        out += QStringLiteral(" (all that are kept: Keep full history, in the chat's ⋮ menu, fetches the older ones)");
    out += QStringLiteral(".\n");
    if (channel) out += QStringLiteral("#<id> is a post, ↳ #<id> a reply in that post's thread (omateams-read thread <chat> #<id>).\n");
    for (const MessageItem &m : messages)
        out += QLatin1Char('\n') + messageText(m, channel ? (isPost(m) ? QLatin1Char('#') + m.id : QStringLiteral("↳ #") + m.rootId) : QString());
    return {out + QLatin1Char('\n'), 0};
}

ChatReader::Output ChatReader::threads(const QString &chat, int count, bool asJson) const
{
    const Found found = find(chat, Prefer::Channels);
    if (!found.ok) return notFound(chat, found, asJson);
    const Conversation &c = found.conversation;
    if (c.kind != kChannel)
        return error(QStringLiteral("%1 is a %2, not a channel: it has no threads (`omateams-read last` reads it).").arg(heading(c), c.kind), asJson);

    struct Thread { MessageItem post; QVector<MessageItem> replies; qint64 activity = 0; };
    QVector<Thread> list;
    QHash<QString, QVector<MessageItem>> replies; // oldest first
    const QVector<MessageItem> items = m_store.newestPosts(c.id, count); // newest first
    for (auto it = items.crbegin(); it != items.crend(); ++it)
        if (!isPost(*it) && !it->deleted) replies[it->rootId].push_back(*it);
    for (const MessageItem &m : items) {
        if (!isPost(m)) continue;
        Thread t{m, replies.value(m.id), m.timestamp};
        if (!t.replies.isEmpty()) t.activity = std::max(t.activity, t.replies.last().timestamp);
        list.push_back(t);
    }
    std::sort(list.begin(), list.end(), [](const Thread &a, const Thread &b) { return a.activity > b.activity; });

    if (asJson) {
        QJsonArray array;
        for (const Thread &t : list) {
            QJsonObject o = messageJson(t.post, true);
            o.insert(QStringLiteral("replies"), int(t.replies.size()));
            if (!t.replies.isEmpty()) o.insert(QStringLiteral("lastReply"), messageJson(t.replies.last(), true));
            array.append(o);
        }
        return {json({{QStringLiteral("conversation"), conversationJson(c)}, {QStringLiteral("threads"), array}}), 0};
    }
    QString out = heading(c) + QStringLiteral("\nThe %1 threads of the newest activity, newest first; `omateams-read thread <chat> #<id>` reads one.\n").arg(list.size());
    for (const Thread &t : list) {
        MessageItem post = t.post;
        post.content = cut(post.content.simplified(), 200); // the first words; the thread command has it all
        out += QLatin1Char('\n') + messageText(post, QLatin1Char('#') + post.id);
        out += t.replies.isEmpty() ? QStringLiteral("\n    no replies")
                                   : QStringLiteral("\n    %1 replies, the newest %2 by %3").arg(t.replies.size()).arg(when(t.replies.last().timestamp), t.replies.last().from);
    }
    return {out + QLatin1Char('\n'), 0};
}

ChatReader::Output ChatReader::thread(const QString &chat, const QString &post, bool asJson) const
{
    const Found found = find(chat, Prefer::Channels);
    if (!found.ok) return notFound(chat, found, asJson);
    const Conversation &c = found.conversation;
    if (c.kind != kChannel)
        return error(QStringLiteral("%1 is a %2, not a channel: it has no threads (`omateams-read last` reads it).").arg(heading(c), c.kind), asJson);
    QString root = postId(post.trimmed());
    if (root.isEmpty())
        for (const MessageItem &m : m_store.newestPosts(c.id, 1))
            if (isPost(m)) root = m.id;
    QVector<MessageItem> messages;
    for (const MessageItem &m : m_store.thread(c.id, root))
        if (isPost(m) || !m.deleted) messages.push_back(m);
    if (root.isEmpty() || messages.isEmpty())
        return error(QStringLiteral("No thread %1is kept in %2.").arg(root.isEmpty() ? QString() : QLatin1Char('#') + root + QLatin1Char(' '), heading(c)), asJson);

    if (asJson) {
        QJsonArray list;
        for (const MessageItem &m : messages) list.append(messageJson(m, true));
        return {json({{QStringLiteral("conversation"), conversationJson(c)}, {QStringLiteral("messages"), list}}), 0};
    }
    QString out = heading(c) + QStringLiteral("\nThread #%1: the post and its %2 replies, oldest first.\n").arg(root).arg(messages.size() - 1);
    for (const MessageItem &m : messages) out += QLatin1Char('\n') + messageText(m, QString());
    return {out + QLatin1Char('\n'), 0};
}

ChatReader::Output ChatReader::search(const QString &text, const QString &chat, int count, bool asJson) const
{
    if (words(text).isEmpty()) return error(QStringLiteral("Nothing to search for."), asJson);
    if (!chat.trimmed().isEmpty()) {
        const Found found = find(chat, Prefer::Chats);
        if (!found.ok) return notFound(chat, found, asJson);
        const Conversation &c = found.conversation;
        const bool channel = c.kind == kChannel;
        int total = 0;
        QVector<MessageItem> messages = m_store.searchConversation(c.id, text, count, &total);
        std::reverse(messages.begin(), messages.end());
        if (asJson) {
            QJsonArray list;
            for (const MessageItem &m : messages) list.append(messageJson(m, channel));
            return {json({{QStringLiteral("conversation"), conversationJson(c)}, {QStringLiteral("total"), total}, {QStringLiteral("messages"), list}}), 0};
        }
        QString out = heading(c) + QStringLiteral("\nThe %1 newest of %2 messages kept that hold \"%3\", oldest first.\n").arg(messages.size()).arg(total).arg(text.trimmed());
        for (const MessageItem &m : messages)
            out += QLatin1Char('\n') + messageText(m, channel ? (isPost(m) ? QLatin1Char('#') + m.id : QStringLiteral("↳ #") + m.rootId) : QString());
        return {out + QLatin1Char('\n'), 0};
    }

    QHash<QString, Conversation> byId;
    for (const Conversation &c : conversations()) byId.insert(c.id, c);
    QVariantList hits = m_store.search(text, count); // newest first
    std::reverse(hits.begin(), hits.end());
    QJsonArray list;
    QString out = QStringLiteral("The %1 newest messages kept that hold \"%2\", in every conversation, oldest first.\n").arg(hits.size()).arg(text.trimmed());
    for (const QVariant &h : hits) {
        const QVariantMap hit = h.toMap();
        MessageItem m;
        m.id = hit.value(QStringLiteral("messageId")).toString();
        m.rootId = hit.value(QStringLiteral("rootId")).toString();
        m.from = hit.value(QStringLiteral("who")).toString();
        m.content = hit.value(QStringLiteral("text")).toString();
        m.timestamp = hit.value(QStringLiteral("timestamp")).toLongLong();
        const QString id = hit.value(QStringLiteral("conversationId")).toString();
        const Conversation c = byId.value(id, {id, QString(), kindOf(id, QString())});
        const bool channel = c.kind == kChannel;
        if (asJson) {
            QJsonObject o = messageJson(m, channel);
            o.remove(QStringLiteral("mine")); // the search does not say
            o.insert(QStringLiteral("conversation"), conversationJson(c));
            list.append(o);
            continue;
        }
        QString marker = QLatin1Char('[') + (c.title.isEmpty() ? id : c.title) + QLatin1Char(']');
        if (channel) marker += isPost(m) ? QStringLiteral(" #") + m.id : QStringLiteral(" ↳ #") + m.rootId;
        out += QLatin1Char('\n') + messageText(m, marker);
    }
    if (asJson) return {json({{QStringLiteral("messages"), list}}), 0};
    return {out + QLatin1Char('\n'), 0};
}
