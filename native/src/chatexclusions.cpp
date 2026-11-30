#include "chatexclusions.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QUrl>

bool ChatExclusions::isHidden(const QString &id, qint64 lastActivity) const
{
    const auto it = m_hidden.constFind(id);
    return it != m_hidden.cend() && lastActivity <= it.value();
}

QStringList ChatExclusions::chatsToProbe(const QVector<ConversationItem> &items, const QSet<QString> &alreadyAsked, const QSet<QString> &channelIds,
                                         const QString &openChat, int limit) const
{
    QStringList ids;
    for (const ConversationItem &c : items) {
        if (ids.size() >= limit) break;
        if (!c.unread || c.notMember || c.id == openChat || channelIds.contains(c.id) || alreadyAsked.contains(c.id) || isNotMember(c.id)) continue;
        ids << c.id;
    }
    return ids;
}

QJsonObject ChatExclusions::toJson() const
{
    QJsonArray notMember;
    for (const QString &id : m_notMember) notMember.append(id);
    QJsonObject hidden;
    for (auto it = m_hidden.cbegin(); it != m_hidden.cend(); ++it) hidden.insert(it.key(), QString::number(it.value()));
    return {{QStringLiteral("notMember"), notMember}, {QStringLiteral("hidden"), hidden}};
}

ChatExclusions ChatExclusions::fromJson(const QJsonObject &o)
{
    ChatExclusions e;
    for (const QJsonValue &v : o.value(QLatin1String("notMember")).toArray())
        if (v.isString() && !v.toString().isEmpty()) e.m_notMember.insert(v.toString());
    const QJsonObject hidden = o.value(QLatin1String("hidden")).toObject();
    for (auto it = hidden.constBegin(); it != hidden.constEnd(); ++it) e.m_hidden.insert(it.key(), it.value().toString().toLongLong());
    return e;
}

bool ChatExclusions::isNotMemberError(int httpStatus, const QString &message)
{
    // {"errorCode":209,"message":"{\"subCode\":\"AclCheckFailed\",\"details\":\"The initiator 8:orgid:... is not a member of the roster ...
    return httpStatus == 403 && message.contains(QLatin1String("AclCheckFailed")) && message.contains(QLatin1String("is not a member of the roster"));
}

ChatExclusions::ErrorAction ChatExclusions::classifyError(const QString &context, int httpStatus, const QString &message)
{
    ErrorAction a;
    if (isNotMemberError(httpStatus, message)) {
        a.id = conversationIdIn(message);
        if (!a.id.isEmpty()) a.kind = ErrorAction::NotMember; // without a chat in the text it is an ordinary error
        return a;
    }
    // The service allows the "hidden" property for some chats only (400 "Conversation property is not allowed").
    if (context == QLatin1String("property hidden")) {
        a.kind = ErrorAction::HideRefused;
        a.id = conversationIdIn(message);
    }
    // Read markers (consumption horizons) only feed the "Seen by" line: a chat without them (the
    // personal notes: 404 ThreadNotFound), a throttled or dropped request, is nothing to show.
    if (context == QLatin1String("reads")) {
        a.kind = ErrorAction::Quiet;
        a.id = conversationIdIn(message);
    }
    return a;
}

QString ChatExclusions::conversationIdIn(const QString &text)
{
    static const QRegularExpression re(QStringLiteral("/(?:conversations|threads)/([^/?\\s\"]+)"));
    const QRegularExpressionMatch m = re.match(text);
    if (!m.hasMatch()) return {};
    // "/users/ME/conversations/<id>/..." is the only "conversations" followed by an id: "ME" is not one.
    return QUrl::fromPercentEncoding(m.captured(1).toUtf8());
}
