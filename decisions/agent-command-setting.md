---
date: 2026-12-03
summary: An "Ask agent" button in a chat's header runs a command set in the settings file (agent/command) with the chat named in OMATEAMS_* variables; the agent reads the chat with omateams-read and is never given a way to write to Teams
status: active
---
# Ask agent runs a command from the settings file

A chat's header has an "Ask agent" button (a robot) between the video call and the ⋮ menu. It runs the command in `agent/command` of `~/.config/omateams/omateams.conf`, which the operator writes by hand; with none set, the default, the button is hidden, so nobody else sees it. There is no field in Settings to start with: a command is set once, and every other setting there is a combo.

The command gets the chat, not its messages: `OMATEAMS_CHAT_ID`, `OMATEAMS_CHAT_TITLE`, `OMATEAMS_DB` (the message database, `sqlite-message-store`) and, while a channel thread is open, `OMATEAMS_THREAD_ID`. The agent reads as much history as the work needs itself (the operator asks for "the last five messages" in the session), with `omateams-read` (`read-only-reader-command`); `OMATEAMS_DB` stays for an agent that wants the rows. The operator's own command opens Claude Code in a Herdr tab, as their Obsidian plugin does, but OmaTeams knows nothing of Herdr or of which agent runs: switching agent is a change to the command, not the app.

Agents never send, edit or react to Teams messages. OmaTeams gives them no way to: no command line or socket request writes to Teams, and none is to be added for an agent. The database holds no tokens, so writing to it could not reach Teams either; `omateams-read` opens it read-only all the same.

The command runs detached in the home folder with no shell, split as `QProcess::splitCommand` does (double quotes group words, single quotes are not special) and with a leading `~/` as the home folder. No shell means the chat's title can never become part of a command line, and a program that cannot run is reported under the chat's title instead of failing silently in a shell.

Rejected: a transcript file written for each click (the agent would get a fixed amount of history, chosen before the work is known); running the command through `sh -c` (a missing script could not be reported); the first message to the agent written by the app (it belongs to whichever agent the command starts).
