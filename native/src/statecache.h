#pragma once

#include "models.h"

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QVector>

// The local cache's file format: conversations and messages as JSON, so the chat list and
// the last messages appear before the network answers (see tests/tst_statecache.cpp).
namespace StateCache {

QJsonObject conversationToJson(const ConversationItem &c);
// Everyone's last known availability (MRI -> "Available", "Busy" …), kept so the availability
// rings show at start-up instead of appearing a few seconds later; the live presence replaces it.
QJsonObject presenceToJson(const QHash<QString, QString> &presence);
QHash<QString, QString> presenceFromJson(const QJsonObject &o);
ConversationItem conversationFromJson(const QJsonObject &o);
// A channel as state.json keeps it; its team's id too (the roster of its @mentions is asked by it).
QJsonObject channelToJson(const ChannelItem &c);
ChannelItem channelFromJson(const QJsonObject &o);
QJsonObject messageToJson(const MessageItem &m);
MessageItem messageFromJson(const QJsonObject &o);
// Name of a conversation's messages file (a hash: conversation ids are not file-name safe).
QString cacheFileName(const QString &conversationId);
// A cache file: {"conversation": id, "messages": [...]} (older files: the bare array).
QVector<MessageItem> readMessagesFile(const QString &path, QString *conversationId = nullptr);

}
