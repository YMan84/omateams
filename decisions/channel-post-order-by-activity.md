---
date: 2026-12-01
summary: A channel's posts are ordered by activity (the newest reply's time, the post's own without one), as Teams orders them, in the database queries, live pages and the list alike
status: active
---
# Channel posts in Teams' order, by activity

Teams orders a channel's posts by activity: a post with a new reply moves down to the newest end. The database used to give a channel's posts by their own time while live pages came in the service's order, so posts swapped places when the live page arrived. Now one order is used everywhere: each post carries its activity (`MessageItem::activity`: its newest reply's time, its own without one), `splitChannelMessages` and the live path sort by it, the database selects and pages posts by it (`newestPosts`, `newerPosts`, a correlated subquery over replies), and when a reply arrives for a post already shown, the post moves to the newest end by one row move (`MessageModel::keepActivityOrder`, no model reset, so the view keeps its place). Paging and jumping in a channel go by activity.

Rejected: ordering posts by their own time everywhere (simpler, but a post with a new reply would stay up in the history, not where Teams shows it), and keeping the service's order (it also counts reactions and edits, which Teams' window does not).
