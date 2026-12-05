---
date: 2026-12-04
summary: The left column is darker than the chat, as Herdr's and omawarp's sidebars (theme.chrome: the background 32% toward black on a dark theme, 5% on a light one); what is drawn on it takes its shades from it through palette.window
status: active
---
# A darker sidebar

The left column (me and my status, the tabs and their lists) is filled with `theme.chrome`, the background 32% of the way to black on a dark theme and 5% on a light one. It is the color Herdr fills its sidebar with (measured on Nord: `#2e3440` gives `#1f232c`) and the one omawarp's `WarpTheme.chrome` gives OmaBraids' sidebar, so the operator's apps share one sidebar shade. The chat and the thread keep the background.

What is drawn on the sidebar takes its shades from it rather than from the background, through `palette.window`, which Qt Quick passes down the item tree: the left column sets it to `chrome`, and `ListRow`, `IconButton`, `Tab`, `InputField` and `PresenceAvatar` work their hover, pressed and open tints, the field's fill and the ring around an avatar's presence dot out from it (`Theme::over`). Two reasons, both met by omawarp first: a cut-out in the background's color (the avatar's ring) shows as a lighter circle on a darker surface, and tints worked out from the background lose their contrast on a surface of another shade, more on some themes than others. Everywhere else `palette.window` is the background, so nothing else changes.

The divider between the sidebar and the chat stays. Compared without it, the change of shade alone separated them on dark themes, but only faintly on a light one such as Catppuccin Latte, where the sidebar is 5% darker.

Rejected: a sidebar color passed to each part by hand (every new part on the sidebar would have to remember it); darkening on dark themes only (a light theme's sidebar would not read as one).
