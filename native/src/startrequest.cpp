#include "startrequest.h"

#include <QRegularExpression>

namespace StartRequest {

QStringList fromArguments(const QStringList &arguments)
{
    const qsizetype at = arguments.indexOf(QStringLiteral("--open-chat"));
    const QString id = at >= 0 ? arguments.value(at + 1).trimmed() : QString();
    if (id.isEmpty()) return {};
    return {QStringLiteral("open-chat"), id};
}

bool isConversationId(const QString &id)
{
    static const QRegularExpression shape(QStringLiteral("^\\d+:[A-Za-z0-9@._:\\-]+$"));
    return id.size() <= 512 && shape.match(id).hasMatch();
}

QString chatToOpen(const QStringList &request)
{
    if (request.size() == 2 && request.first() == QLatin1String("open-chat") && isConversationId(request.last())) return request.last();
    return {};
}

bool isUnderstood(const QStringList &request)
{
    return request.isEmpty() || !chatToOpen(request).isEmpty();
}

}
