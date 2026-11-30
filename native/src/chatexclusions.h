#pragma once

#include <QHash>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

#include "models.h"

// What this client knows about chats the Teams service will not let it use. Nothing here asks the
// service: it is built from the answers the service gave.
//
//  - "Not a member": the service answers a chat's messages and read markers with 403 AclCheckFailed
//    ("The initiator ... is not a member of the roster"): the user was removed from it, or the chat
//    was recreated. Its messages can never be read, and neither can it be marked read, so it would
//    stay unread for ever. Such a chat is read for good; it can still be opened to see that it is
//    closed, and removed from the list.
//  - "Hidden here": the service refuses the `hidden` property of some chats (400 "Conversation
//    property is not allowed", 403 for a chat one is not in), so hiding is kept on this computer: the
//    chat stays out of the list until a message newer than the last one seen arrives.
class ChatExclusions
{
public:
    void addNotMember(const QString &id) { m_notMember.insert(id); }
    bool isNotMember(const QString &id) const { return m_notMember.contains(id); }

    // `lastActivity` (ms since epoch) is the chat's last message when it was hidden.
    void hide(const QString &id, qint64 lastActivity) { m_hidden.insert(id, lastActivity); }
    // Hidden, and nothing newer has arrived since.
    bool isHidden(const QString &id, qint64 lastActivity) const;
    void unhide(const QString &id) { m_hidden.remove(id); }
    bool isEmpty() const { return m_notMember.isEmpty() && m_hidden.isEmpty(); }

    // The unread chats worth asking the service about once. Its unread mark of a chat we are no longer in can never clear, and
    // asking is the only way to learn that: not channels, not the open chat, not chats already known or already asked, at most `limit`.
    QStringList chatsToProbe(const QVector<ConversationItem> &items, const QSet<QString> &alreadyAsked, const QSet<QString> &channelIds,
                             const QString &openChat, int limit) const;

    QJsonObject toJson() const;
    static ChatExclusions fromJson(const QJsonObject &o);

    // What an error of the chat service means for a chat.
    struct ErrorAction
    {
        enum Kind {
            None,       // an ordinary error
            NotMember,  // we are not in the chat `id`: it is read for good
            HideRefused, // the service refused to hide the chat `id` (may be empty when unknown): hide it here
            Quiet       // not worth telling: read markers of the chat `id` could not be had (they only feed "Seen by")
        };
        Kind kind = None;
        QString id;
    };
    // `context` is the request's name as the client reports it ("messages", "property hidden", ...).
    static ErrorAction classifyError(const QString &context, int httpStatus, const QString &message);

    // Whether a chat-service answer says the user is not a member of the chat.
    static bool isNotMemberError(int httpStatus, const QString &message);
    // The conversation an error text is about, from the URL it quotes ("/conversations/<id>/..." or
    // "/threads/<id>/..."), percent-decoded; empty when there is none.
    static QString conversationIdIn(const QString &text);

private:
    QSet<QString> m_notMember;
    QHash<QString, qint64> m_hidden;
};
