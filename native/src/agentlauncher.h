// "Ask agent" in a chat's header (agent-command-setting): runs the command the operator set in the
// settings file, with the open conversation named in OMATEAMS_* variables. OmaTeams knows nothing of
// the agent; the command decides what to start. The agent reads the message database, never writes
// to Teams: the app gives it no way to.
#pragma once

#include <QString>

struct AgentContext {
    QString chatId;
    QString title;
    QString threadId; // the channel thread open beside the chat, or empty
    QString database; // the message database (MessageStore), for the agent to read
};

namespace Agent {
// Starts the command detached, in the home folder, with no shell: split into arguments at spaces,
// double quotes grouping words (QProcess::splitCommand; single quotes are not special), and a
// leading ~/ is the home folder. The variables are OMATEAMS_CHAT_ID,
// OMATEAMS_CHAT_TITLE, OMATEAMS_DB and, only when a thread is open, OMATEAMS_THREAD_ID. Returns a
// message for the window when it could not be started, empty when it was.
QString start(const QString &command, const AgentContext &context);
}
