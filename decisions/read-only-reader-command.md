---
date: 2026-12-03
summary: omateams-read, a separate read-only program, prints the kept conversations for agents (chats, last, threads, thread, search, --json); it opens the database read-only and there is no writing counterpart
status: active
---
# A read-only reader for agents

Agents (Ask agent, `agent-command-setting`, and the operator's skill) read Teams conversations through `omateams-read` rather than SQL on the message database. It is the kind of API layer herdr-core's `hc` is for terminals: a few commands that say what they mean (`chats`, `last <chat> [N]`, `threads <chat> [N]`, `thread <chat> [#post]`, `search <words> [--in <chat>]`), text by default and `--json` on request.

Why a program instead of raw rows: the output does not depend on the schema, so a schema change is fixed in one place; a conversation is named the way a person names it ("Sean", "devops"), from the chat list's titles, which the database does not hold; a channel's posts and replies come out as threads in Teams' order of activity; quotes, files with their links, reactions and local times are laid out; and read-only is enforced by SQLite rather than asked of the agent.

- **Read-only for real.** `MessageStore::Access::ReadOnly` opens the file with SQLite's read-only flag, never makes a missing database or its folder, never upgrades the schema, and stays closed for a schema it does not know. WAL lets it read while the app writes.
- **Nothing that writes, ever.** There is no `send`, `edit` or `react`, and none is to be added: agents only read Teams (`agent-command-setting`).
- **A separate program**, not `omateams --read`: `omateams` with arguments hands over to the running window (`one-window-per-user`) and loads the whole GUI. `omateams-read` links the same library with `--as-needed`, so it loads no GUI library and answers in tens of milliseconds.
- **Names.** Every word must be in the title. Several matches: those with nothing kept drop out (unless none has anything), then the only one-to-one chat wins ("my messages with Sean" is the person, not a group chat that happens to be called "Sean"; for `threads` and `thread`, the only channel), then the only title equal to the words. Otherwise the candidates are printed with status 2, for the agent to choose by id.
- **Only what is kept.** It reads the database, so a conversation holds what OmaTeams has fetched; `last` says so when fewer messages are kept than asked, and Keep full history fetches the rest. It never reaches Teams itself.

Rejected: SQL on the database with `sqlite3 -readonly` (the first version of Ask agent; schema-bound, read-only only by instruction, no titles); a subcommand of `omateams` (the hand-over and the GUI start); a socket request to the running app (needs the app running, and opens a door into it).
