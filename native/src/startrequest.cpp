#include "startrequest.h"

#include <QRegularExpression>

namespace StartRequest {

namespace {
bool matches(const QString &value, const char *pattern, qsizetype longest)
{
    const QRegularExpression shape(QString::fromLatin1(pattern));
    return value.size() <= longest && shape.match(value).hasMatch();
}

// Each kind and the shape of its value.
bool fits(const QString &kind, const QString &value)
{
    if (kind == QLatin1String("open-chat")) return isConversationId(value);
    // An Activity entry's id, as the feed gives it (a message id, digits, or the like).
    if (kind == QLatin1String("open-activity")) return matches(value, "^[A-Za-z0-9@._:\\-]+$", 512);
    // The call's id: NativeCall's own (a UUID), never the caller's.
    if (kind == QLatin1String("answer-call") || kind == QLatin1String("decline-call"))
        return matches(value, "^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$", 36);
    // A file's absolute path; that it is a download, in the Downloads folder, is checked where it opens.
    if (kind == QLatin1String("open-download") || kind == QLatin1String("show-download"))
        return matches(value, "^/[^\\x00-\\x1f]*$", 4096);
    // A calendar event's id, as Microsoft Graph gives it (base64).
    if (kind == QLatin1String("join-meeting") || kind == QLatin1String("open-meeting-chat"))
        return matches(value, "^[A-Za-z0-9+/=_\\-]+$", 1024);
    return false;
}

const QStringList kKinds{QStringLiteral("open-chat"), QStringLiteral("open-activity"), QStringLiteral("answer-call"), QStringLiteral("decline-call"),
                         QStringLiteral("open-download"), QStringLiteral("show-download"), QStringLiteral("join-meeting"),
                         QStringLiteral("open-meeting-chat")};
}

QStringList fromArguments(const QStringList &arguments)
{
    for (qsizetype i = 1; i < arguments.size(); ++i) {
        const QString &word = arguments.at(i);
        if (!word.startsWith(QLatin1String("--")) || !kKinds.contains(word.mid(2))) continue;
        const QString value = arguments.value(i + 1).trimmed();
        if (value.isEmpty()) return {};
        return {word.mid(2), value};
    }
    return {};
}

bool isConversationId(const QString &id)
{
    return matches(id, "^\\d+:[A-Za-z0-9@._:\\-]+$", 512);
}

QString valueOf(const QStringList &request, const QString &kind)
{
    if (request.size() == 2 && request.first() == kind && fits(kind, request.last())) return request.last();
    return {};
}

QString chatToOpen(const QStringList &request)
{
    return valueOf(request, QStringLiteral("open-chat"));
}

bool isUnderstood(const QStringList &request)
{
    return request.isEmpty() || !valueOf(request, request.first()).isEmpty();
}

}
