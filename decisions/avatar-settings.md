---
date: 2026-12-02
summary: Settings choose availability as a ring around the avatar or Teams' corner dot, and whether my picture shows beside my messages; ring and shown are the defaults
status: active
---
# Availability style and my picture are settings

Two looks decided earlier become choices in Settings, each kept in the settings file and applied at once.

- **Availability: Ring around the picture / Dot in the corner.** The ring (`presence-rings`) stays the default. The dot is Teams' look, which `PresenceAvatar` had kept as an option. Every avatar follows the one preference, so no list can show a different style from another. With the dot the picture fills the avatar, since there is no ring to make room for. The tray icon keeps its own dot either way.
- **My picture: Shown beside my messages / Hidden.** Shown stays the default (`own-avatar-on-own-messages`). Hidden, my bubbles move out to where the picture was, so they sit at the right edge as in Teams. The message box keeps its margins, lined up with the bubbles at the left: shrinking its right margin to my bubbles would make it lopsided.

Both are combos, like the rest of the Settings page; there is no themed check box, and a plain Qt one would not follow the theme (`live-omarchy-theme`).

## Amended 2026-12-02

The defaults are now Teams' looks: the dot in the corner, and no picture beside my own messages. The dot comes first in its list. The ring and my picture stay a choice away; a choice already saved is kept.

The dot is Teams' size (the color about 31% of the avatar) and carries Teams' symbol: a check, a clock, a bar, nothing for busy, an outline with an x or an arrow for offline and out of office. The symbols are drawn as strokes around the dot's middle, not taken from the icon font, whose glyphs sit off the middle of their box.
