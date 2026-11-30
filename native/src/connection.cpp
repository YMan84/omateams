#include "connection.h"

#include <QCoreApplication>

namespace Connection {

bool showLoginPage(bool signedOut, bool sessionEnded, bool showingDeviceCode)
{
    if (showingDeviceCode) return true;
    return signedOut && !sessionEnded;
}

int retryDelaySecs(int attempt)
{
    static const int delays[] = {3, 5, 10, 20};
    if (attempt < 1) return delays[0];
    return attempt <= 4 ? delays[attempt - 1] : 30;
}

bool isNotConnectedYet(const QString &clientMessage)
{
    // TeamsClient's words for a request made before the chat token is there.
    return clientMessage == QLatin1String("missing chat token") || clientMessage == QLatin1String("missing skypetoken");
}

QString statusLine(bool connecting, bool listLoaded, bool offline, bool sessionEnded, const QString &status)
{
    if (sessionEnded) return {};
    if (offline) return QCoreApplication::translate("Connection", "Offline: trying to connect again...");
    if (!connecting || listLoaded) return {};
    return status.isEmpty() ? QCoreApplication::translate("Connection", "Connecting...") : status;
}

}
