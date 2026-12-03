---
date: 2026-12-02
summary: The organization's own emoji are fetched once per session and offered in the picker for reactions only, scored with Teams' list; they count toward the quick reactions, which now have five slots
status: active
---
# The organization's emoji in the reaction picker

The picker searched Teams' bundled list only, so an organization's own emoji could be clicked on a chip someone else added but never picked. The list now comes from the chat service aggregator (`GET {teams}/api/csa/api/v1/customemoji/metadata`, OST `docs/spec/custom-emoji.md` and `src/api/custom_emoji.rs`), once per session, with the bearer the chats-and-teams request already uses. Their keys (`name;documentId`) are what reactions are sent with, so picking one goes through `toggleReaction` like any other.

- **Reactions only.** The message box is plain text turned into HTML on send, and sending a custom emoji needs Teams' `CustomEmoji` HTML (OST documents it): a later step. While the picker is open for the message box, the organization's emoji are left out of the search and the quick row.
- **Scored with the rest.** Names are split on `-` and `_`, and a custom emoji ranks by the same rules as Teams' (an exact name first), not in a section of its own; browsing the grid shows them under "Custom" at the end.
- **Quick reactions.** They count toward the learned row like Teams' emoji (amending `learned-quick-reactions`, where they did not), and one in the row is drawn from its key alone, as Teams does, so it shows before the list arrives. The row has five slots; Teams' fifth default, sad, starts the fifth.
- **Pictures.** The picker draws the still picture (`imgt2`), so an open picker never animates; it downloads only for the cells on screen, through the media cache.
- **Search field.** In the compact row it is just wide enough for "Find", with slim padding.

## Amended 2026-12-02

The search in the compact row has no word in it: an empty box as wide as a quick reaction. Typing shows what it does.
