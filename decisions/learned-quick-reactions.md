---
date: 2026-12-01
summary: The quick reactions follow use: each use adds a point, points fade by half in 30 days, and the four most used lead; Teams' like, heart, laugh and surprised start with a head start
status: active
---
# Quick reactions learned from use

The picker's row (`emoji-picker-teams-list`) shows four quick reactions, chosen by use (`EmojiUsage` in `native/src/emojicatalog.*`): every reaction added (from the picker, by clicking someone's chip, or a double-click like) and every emoji put in a message adds a point, points fade by half every 30 days, and the four with the most points lead, most first. Teams' defaults (like, heart, laugh, surprised) start with a small lasting head start (2.0 down to 1.7 points), so the row holds still until a habit shows. Sad and angry are not in the default row; they are found by search. The points are kept in the app's settings (QSettings group `emojiUsage`) on this computer. Only emoji of Teams' list count; an organization's own emoji have no place in the row.

Rejected: a "Recent" row (the last used rather than the most used), and syncing with Teams' `recentReactions` account property (one more request per reaction for little gain).

## Amended 2026-12-02

The row has five slots, Teams' sad joins the defaults, and an organization's emoji counts too; it shows only when the picker is for a reaction (`organization-emoji-in-reaction-picker`).
