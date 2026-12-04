// omateams-read (read-only-reader-command): the conversations OmaTeams keeps, printed for a person
// or an agent. It reads the message database through a read-only MessageStore and the titles from
// the launcher's chats file (launcher-chats-file), and never writes anything: there is no command
// that sends, edits or reacts, and none is to be added.
#pragma once

#include "messagestore.h"

#include <QString>
#include <QVector>

class ChatReader
{
public:
    struct Conversation {
        QString id;
        QString title; // as the chat list shows it, a channel as "Team › Channel"; empty when unknown
        QString kind;  // "one-to-one chat", "group chat", "meeting chat", "channel" or "notes"
        int kept = 0;  // messages in the database, deleted ones not counted
        qint64 newest = 0;
    };
    // Which kind of conversation wins when a name matches several: a one-to-one chat ("my messages
    // with Sean") or a channel ("the thread in DevOps").
    enum class Prefer { Chats, Channels };
    struct Found {
        bool ok = false;
        Conversation conversation;
        QVector<Conversation> candidates; // when not ok: the matches with something kept (empty: none)
    };
    // A command's result: what to print, and the exit status (0 done, 1 error, 2 no single match).
    struct Output {
        QString text;
        int status = 0;
    };

    // `chatsFile` is the launcher's chats file (chatRowsPath()), for the titles.
    ChatReader(const MessageStore &store, const QString &chatsFile);

    // The chat list's conversations in its order, then those only the database has, newest first.
    QVector<Conversation> conversations() const;
    // A conversation by its id, or by words that are all in its title (case ignored). Of several
    // matches, those with nothing kept are left out (unless none has anything); then the only one of
    // the preferred kind wins, else the only one whose title is the query.
    Found find(const QString &query, Prefer prefer) const;

    Output chats(const QString &query, bool json) const;
    // The `count` newest messages, oldest first.
    Output last(const QString &chat, int count, bool json) const;
    // A channel's `count` posts of the newest activity, with their reply counts.
    Output threads(const QString &chat, int count, bool json) const;
    // A channel post (`post` its id; empty for the one of the newest activity) and its replies.
    Output thread(const QString &chat, const QString &post, bool json) const;
    // Messages holding every word, in one conversation or (empty `chat`) in all, oldest first.
    Output search(const QString &words, const QString &chat, int count, bool json) const;

    // A time as printed: local, "2026-12-03 16:25".
    static QString when(qint64 ms);

private:
    Output notFound(const QString &query, const Found &found, bool json) const;
    QString conversationLine(const Conversation &c) const;

    const MessageStore &m_store;
    QString m_chatsFile;
};
