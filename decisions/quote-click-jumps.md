---
date: 2026-12-04
summary: A click on a reply's quote card goes to the quoted message: scrolled to when shown, through jumpToMessage otherwise, in the thread pane when it is in the open thread; a message not saved says so under the chat's title, where Teams does nothing
status: active
---
# A reply's quote leads to the message it quotes

Clicking a reply's quote card goes to the quoted message and outlines it for a moment, as Teams does (OST `docs/spec/message-types.md`, Click / Enter). The quote's id is the message's id, so the click reuses `jump-to-message`: `Backend::jumpToQuote` sends a quote in the thread pane whose message is in the open thread to the thread, and anything else to `jumpToMessage`.

`jumpToMessage` first looks at what the chat shows: a message already loaded is only scrolled to. Before, every jump reloaded a stretch from the database, which for a reply to something a few messages up threw away the pages loaded and showed "Jump to newest" for nothing. Search hits and Activity entries take the same short path.

When the database does not have the message, Teams does nothing. Here the line under the chat's title says the message is older than what is saved and that Keep full history fetches it (or, with Keep full history on, that it is not saved yet): only part of a chat's history is kept until Keep full history fetches the rest, so a missing message is common, and a click that does nothing looks broken.

The card takes the click itself, so a double click on it does not like the message (the bubble's double click).
