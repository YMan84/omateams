#include "chatrows.h"

#include <QSet>
#include <QStandardPaths>
#include <algorithm>

QString chatRowsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/state/chats.tsv");
}

namespace {
QString field(QString text)
{
    for (QChar &c : text)
        if (c == QLatin1Char('\t') || c == QLatin1Char('\n') || c == QLatin1Char('\r')) c = QLatin1Char(' ');
    return text.simplified();
}

QString row(const QString &title, const QString &preview, bool unread, const QString &id)
{
    return field(title) + QLatin1Char('\t') + field(preview) + QLatin1Char('\t') + (unread ? QStringLiteral("●") : QString())
        + QLatin1Char('\t') + field(id) + QLatin1Char('\n');
}
}

QString chatRows(const QVector<ConversationItem> &chats, const QVector<ChannelItem> &channels,
                 const QHash<QString, QString> &channelPreviews)
{
    QString out;
    QSet<QString> listed;
    for (const ConversationItem &c : chats) {
        if (c.notMember || c.id.isEmpty()) continue;
        out += row(c.title, c.preview, c.unread, c.id);
        listed.insert(c.id);
    }
    QVector<ChannelItem> rest;
    for (const ChannelItem &ch : channels)
        if (!listed.contains(ch.id) && !ch.id.isEmpty()) rest.push_back(ch);
    std::stable_sort(rest.begin(), rest.end(), [](const ChannelItem &a, const ChannelItem &b) { return a.lastActivity > b.lastActivity; });
    for (const ChannelItem &ch : std::as_const(rest))
        out += row(ch.teamName + QStringLiteral(" › ") + ch.name, channelPreviews.value(ch.id), ch.unread, ch.id);
    return out;
}
