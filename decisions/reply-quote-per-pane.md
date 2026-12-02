---
date: 2026-12-02
summary: Reply (quote) works in a thread as in the chat, the chat and the open thread each keep their own pending quote, and another chat or thread drops it
status: active
---
# A pending quote per pane

Teams offers "Reply with quote" in a channel thread's pane as well as in a chat (OST's spec, `docs/spec/messages-and-composer.md`, the hover bar's action list), and the quote is the same `schema.skype.com/Reply` blockquote sent to the thread's `<channel>;messageid=<post id>` target, so nothing new goes over the wire.

The chat and the thread can be on screen side by side, each with its own message box, so a single pending quote would show its banner above both boxes and go out with whichever sent first. Backend therefore keeps two `PendingQuote`s: the chat's, picked from the chat's list, and the open thread's, picked from the thread's list. A message's Reply raises `quoteRequested` and the page it is drawn in decides which one it fills, so the bubble does not need to know where it is. Sending from a box uses that box's quote, with or without mentions.

A quote waits only in the chat or thread it was picked in: opening another chat drops the chat's, and opening another thread or closing it drops the thread's, as the message box already drops its staged files. Before this a quote picked in one chat could be sent into the next one.
