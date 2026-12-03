---
date: 2026-12-03
summary: Available, busy and away are Teams' fixed green, red and amber in every theme, in the window and the tray; offline stays the theme's faint gray
status: active
---
# Presence in Teams' colors, not the theme's

Availability was drawn in the palette's `green`, `red` and `yellow` (`live-omarchy-theme`). An Omarchy theme picks those for its own look, not for meaning: one theme's `green` is `#ff9f0a`, so available showed as orange, which reads as away. Presence is a signal shared with everyone in the organization, so its colors have to mean the same as in Teams.

`Theme::presenceColor` now returns Teams' colors (Fluent's presence tokens): green `#6BB700` for available, red `#C4314B` for busy, do not disturb and the like, amber `#FFAA44` for away and be right back. They are defined once in `PresenceInfo` (`availableColor`, `busyColor`, `awayColor`, `offlineColor`), and the tray's dot uses the same ones, so the tray and the window agree (the tray had its own brighter set before). Offline, out of office and unknown keep the theme's `faint`, a gray in every theme, so the outlined dot still sits with the theme. The symbol inside the dot stays in the theme's background color. All three colors read on light and dark backgrounds.

Rejected: fixing only green (a theme's `yellow` can be close to an orange green, so away and available could still be confused), and the tray's earlier colors (`#2EB85C`, `#D92D2D`, `#F5B800`), close but not what others see in Teams.
