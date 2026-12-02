---
date: 2026-11-30
summary: The chat list's search sits behind a search button and finds messages first, then chats; an empty search says No chats found
status: active
---
# Search behind a button, messages first

The search field took a row of the chat list all the time. It now sits behind a search button right of New chat (Ctrl+K opens it too); hidden, it is emptied, so the list is never filtered by words out of sight. Typing searches messages first (the database, see `trigram-search`) and then the chat names. An empty result says "No chats found", not the last error the backend had.

Searching inside one chat is a different search, Ctrl+F (`ctrl-f-searches-database`).
