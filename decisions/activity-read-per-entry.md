---
date: 2026-12-01
summary: Each Activity entry's own isread is set in Teams: on Mark all as read, when the entry or its notification is opened, and when its chat is in front
status: active
---
# Activity entries read one by one, as Teams does

Teams keeps a read flag on every Activity entry, which the feed's own read marker (its consumption horizon) does not change. Marking the horizon only made entries come back unread at the next refresh, and opening a chat never cleared them. OmaTeams now sets the entry's flag as Teams does when an entry is opened (PUT `…/48:notifications/messages/<id>/properties?name=isread`, from OST's `mark_item_read`): for every unread entry on "Mark all as read" (with the horizon too), for an entry clicked in the Activity tab or opened from its desktop notification, and for the entries of the chat in front once the window is active, including one that arrives while that chat is open.

The last rule is a choice: in Teams a mention may stay unread in the feed until clicked there; here, having the chat in front counts as having seen it. A clicked entry is marked read in its row in place, after its chat opens: rebuilding the list destroyed the row in the middle of its click handler, and the chat never opened.
