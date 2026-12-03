---
date: 2026-12-01
summary: One emoji picker for reactions and the message box uses Teams' own emoticon list (bundled, refreshed by a script), opens as one small row beside its button, and searches as you type
status: active
---
# One emoji picker on Teams' list

A reaction only shows for other people if it is sent with Teams' own emoticon id; Teams' picker lists its emoticons with ids, names and keywords in a catalog published without sign-in (`personal-expressions/v1/metadata/<version>/en-us.json`, from OST's notes). OmaTeams bundles a trimmed copy (`native/data/emoticons.json`, 1,659 emoji in 9 categories, 161 KB, made by `native/tools/update-emoticons.py`) so the picker works offline and never waits on the network. The script maps Teams' picker ids to the keys reactions go out with (`yes` as `like`, `star` as `starMSER`) and drops the duplicate thumbs-up. Emoji are drawn with the system font, as in messages.

There is one picker for the window (`EmojiPicker.qml`, `app.pickEmoji`), for the React button, the add-reaction chip and the message box's emoji button. It opens as one small row (the quick reactions of `learned-quick-reactions` and a narrow "Find" field, focused), so a reaction is a short hop from the button: to the right of the React button on every message (the mouse always moves right), above the message box's button (to its right is the text being typed). Typing shows the matches in rows of eight, growing away from the button while the row stays put; names and keywords match, an exact name and shorter names first ("fire" gives 🔥, not 🚒); Enter takes the first, arrows move, Esc closes.

Rejected: a fixed set of emoji (the old six reactions and the composer's 32), showing all categories on open (some 30 emoji every time), and fetching the catalog at run time.

## Amended 2026-12-02

The "Find" word is gone: the search in the compact row is an empty box as wide as a quick reaction (`organization-emoji-in-reaction-picker`).
