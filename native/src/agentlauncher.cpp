#include "agentlauncher.h"

#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QProcessEnvironment>

QString Agent::start(const QString &command, const AgentContext &context)
{
    QStringList arguments = QProcess::splitCommand(command.trimmed());
    if (arguments.isEmpty()) return QCoreApplication::translate("Agent", "No agent command is set");
    QString program = arguments.takeFirst();
    if (program.startsWith(QLatin1String("~/"))) program = QDir::homePath() + program.mid(1);

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("OMATEAMS_CHAT_ID"), context.chatId);
    environment.insert(QStringLiteral("OMATEAMS_CHAT_TITLE"), context.title);
    environment.insert(QStringLiteral("OMATEAMS_DB"), context.database);
    // Set only for an open thread; never one inherited from whatever started the app.
    if (context.threadId.isEmpty()) environment.remove(QStringLiteral("OMATEAMS_THREAD_ID"));
    else environment.insert(QStringLiteral("OMATEAMS_THREAD_ID"), context.threadId);

    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    process.setProcessEnvironment(environment);
    process.setWorkingDirectory(QDir::homePath());
    // Fails when the program cannot be run (missing, not executable); what it does afterwards is its own.
    if (!process.startDetached())
        return QCoreApplication::translate("Agent", "The agent command could not be started: %1").arg(program);
    return {};
}
