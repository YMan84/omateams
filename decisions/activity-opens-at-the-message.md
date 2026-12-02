---
date: 2026-12-02
summary: An Activity entry (or its notification) opens its chat at the message it is about, from the database; a message not saved there opens the chat at the newest with a short note under the title
status: active
---
# An Activity entry opens at its message

Clicking an Activity entry, or its notification's Open, opens the chat and jumps to the message the entry is about, the same jump as a Ctrl+F hit's "Show in chat" (`jump-to-message`): the stretch around it from the database, the message outlined, "Jump to newest" when that stretch is older than the newest. A channel reply opens its thread scrolled to the reply. Opening only the chat left a reaction to an older message at the bottom, with nothing pointing at what was reacted to.

The jump reads only the database. A message it does not have (a chat never opened since the database began, older than what was fetched, without Keep full history) leaves the chat at the newest, and the line under the chat's title says "That message is not saved here yet: showing the newest" for a few seconds, so the missing jump is not mistaken for a broken click. A channel reply the database lacks still opens its thread, from the entry's `sourceReplyChainId`.

Rejected for now: fetching older pages from the service until the message turns up. It is the better result for an old message, but it can take many pages, and reactions and mentions are mostly about recent messages, which the database already has.
