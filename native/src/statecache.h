#pragma once

#include "models.h"

#include <QJsonObject>
#include <QString>
#include <QVector>

// The local cache's file format: conversations and messages as JSON, so the chat list and
// the last messages appear before the network answers (see tests/tst_statecache.cpp).
namespace StateCache {

QJsonObject conversationToJson(const ConversationItem &c);
ConversationItem conversationFromJson(const QJsonObject &o);
QJsonObject messageToJson(const MessageItem &m);
MessageItem messageFromJson(const QJsonObject &o);
// What a conversation's cache keeps: the messages just had (`fresh`, newest first), then those the
// cache had (`cached`) that are older than all of them (history scrolled to before, for reading
// offline). A cached message within the fresh messages' time that they lack is gone from the
// service and dropped. At most `keep` messages; for a channel, `keep` posts, each with all its
// replies (a reply's rootId names its post; replies are newer than their post, so a page holding a
// post holds its replies).
QVector<MessageItem> messagesToCache(const QVector<MessageItem> &fresh, const QVector<MessageItem> &cached, bool channel, int keep);
// Name of a conversation's messages file (a hash: conversation ids are not file-name safe).
QString cacheFileName(const QString &conversationId);
// A cache file: {"conversation": id, "messages": [...]} (older files: the bare array).
QVector<MessageItem> readMessagesFile(const QString &path, QString *conversationId = nullptr);

}
