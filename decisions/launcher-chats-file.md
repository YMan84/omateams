---
date: 2026-11-30
summary: The atom launcher's ot command reads a TSV rows file the app rewrites whenever its chat list changes (<cache>/state/chats.tsv)
status: active
---
# The chats file for the launcher's ot

The operator's atom launcher (`SUPER + E`) lists chats under its `ot` command and opens the chosen one with `omateams --open-chat` (`one-window-per-user`). The list is a plain read of `~/.cache/omateams/omateams/state/chats.tsv`, which OmaTeams rewrites (`native/src/chatrows.*`) whenever its chat list changes: title, last message, unread mark, chat ID, in the order of the app's list (pinned first, then the latest), channels shown as `Team › Channel`. It costs a few milliseconds, the same as any list command's shell start, and works when OmaTeams is not running (the last known list).

The launcher's speed is its first priority (the launcher's own rules), which ruled out the alternatives.

Rejected: parsing `state.json` on every use (a large file per keystroke), asking the running app over D-Bus or a socket (needs the app running, a round trip per use), unread chats first (the order would differ from the window and move as messages arrive), chats only without channels.
