// Adapted from Omabraid's Instance (MIT, Copyright (c) 2026 Yuriy Zinchuk, the operator's own app).
#include "instance.h"

#include <QLocalSocket>

// A request is one short line; anything longer is not from omateams.
static constexpr qint64 kMaxRequest = 4096;

Instance::Instance(const QString &name, QObject *parent) : QObject(parent), m_name(name)
{
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *client = m_server.nextPendingConnection()) {
            // The sender writes one line and hangs up, so the whole request is here once it has.
            connect(client, &QLocalSocket::disconnected, this, [this, client] {
                const QString request = QString::fromUtf8(client->readAll().left(kMaxRequest)).section(QLatin1Char('\n'), 0, 0).trimmed();
                client->deleteLater();
                if (request == QLatin1String("show")) emit showRequested();
                else if (request.startsWith(QLatin1String("open-chat ")) && request.size() > 10) emit chatRequested(request.mid(10).trimmed());
            });
        }
    });
}

QString Instance::defaultName()
{
    return QStringLiteral("omateams-") + qEnvironmentVariable("USER", QStringLiteral("user"));
}

bool Instance::handOver(const QString &request, const QString &name)
{
    QLocalSocket socket;
    socket.connectToServer(name);
    if (!socket.waitForConnected(300)) return false;
    socket.write((request + QLatin1Char('\n')).toUtf8());
    socket.waitForBytesWritten(300);
    socket.disconnectFromServer();
    return true;
}

bool Instance::listen()
{
    QLocalServer::removeServer(m_name);
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    return m_server.listen(m_name);
}
