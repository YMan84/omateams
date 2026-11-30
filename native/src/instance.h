// Adapted from Omabraid's Instance (MIT, Copyright (c) 2026 Yuriy Zinchuk, the operator's own app).
#pragma once

#include <QLocalServer>
#include <QObject>
#include <QString>

// One window per user, however often omateams is started: a second start hands its request to the
// window that runs and quits. A request is "show" (Super+T, the launcher) or "open-chat <id>"
// (`omateams --open-chat <id>`, the atom launcher's `ot`).
class Instance : public QObject
{
    Q_OBJECT

public:
    explicit Instance(const QString &name = defaultName(), QObject *parent = nullptr);

    // omateams-<user>, so two people on one machine each get their own window.
    static QString defaultName();

    // Sends a request to the window listening under `name`. False when none is listening, and this
    // start should become the window itself.
    static bool handOver(const QString &request, const QString &name = defaultName());

    // Starts listening, replacing a socket a crashed window left behind.
    bool listen();

signals:
    void showRequested();
    void chatRequested(const QString &conversationId);

private:
    QString m_name;
    QLocalServer m_server;
};
