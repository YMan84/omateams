#pragma once

#include "models.h"

#include <QHash>
#include <QString>
#include <QVector>

// The chats for the atom launcher's `ot` (the operator's SUPER+E launcher): one line per chat,
// "title<TAB>last message<TAB>unread mark<TAB>conversation id", the chats in the chat list's
// order (pinned first, then the newest), then the channels not among them as "Team › Channel",
// newest first. Tabs and line breaks inside a field become spaces. Chats we are no longer in are
// left out. `channelPreviews` is the last message of each channel, where known.
// Where the app writes them and the launcher and omateams-read read them:
// ~/.cache/omateams/omateams/state/chats.tsv.
QString chatRowsPath();
QString chatRows(const QVector<ConversationItem> &chats, const QVector<ChannelItem> &channels,
                 const QHash<QString, QString> &channelPreviews);
