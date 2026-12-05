---
date: 2026-11-30
summary: omaci's Theme class (MIT, copied with its notice) follows Omarchy's colors, font, text size and rounding live; the window keeps an ordinary chat layout, not omaci's grid
status: active
---
# Follow the Omarchy theme live, with an ordinary chat layout

`native/src/theme.h` and `native/src/theme.cpp` are copied from omaci (`~/Git/omaci`, MIT), as Omabraid did, with omaci's notice at the top of both files and in `LICENSES/omaci-MIT.txt`. The class reads `~/.local/state/omarchy/current/theme/colors.toml` and watches it, so a theme switch recolors the window at once; it takes the monospace font from fontconfig, the text size from Omarchy's `shell.toml` and the corner rounding from Hyprland. OmaTeams changes its copy freely, for example to derive the colors a chat needs (bubbles, people's colors, presence colors). Everything in QML is drawn from `theme`, never a fixed color or size.

What applies from omaci is the `Theme` class only. Its look (one monospace font on a character grid, panels as thin frames with titles in their edge, plain text only) does not: a chat needs rounded bubbles, avatars, pictures inline and rich text (bold, links, mentions), so omaci's `Mono` and `Panel` components were not copied.

Rejected: a shared library or repository for the theme (one fix for three apps, but new setup and a build dependency for each, and their needs pull apart), grid frames around a normal message area (the most design work, for a look not wanted), and the full grid look (Teams' formatting flattened to plain text).

## Amended 2026-12-03

Presence colors are the one exception: available, busy and away are Teams' fixed colors, not the palette's green, red and yellow (`fixed-presence-colors`).

## Amended 2026-12-04

The shared library turned down above now exists: omawarp (`~/Git/omawarp-framework`), the framework OmaBraids and omaci are built on. It is moving to OmaTeams' look (omawarp's `decisions/desktop-look.md`): OmaTeams' theme sizes and general components were copied into it, and its `Picker` is drawn in this look. OmaTeams is to take it as a submodule and drop its own copies, its window unchanged; until then OmaTeams keeps its own `Theme` and components, and the copies in omawarp are the ones that change.

## Amended 2026-12-04, later

OmaTeams is built on omawarp now (`native/omawarp`, a git submodule): its `Theme` is a subclass of omawarp's `WarpTheme` holding only the chat's colors, and its components, `WheelScroll` and the palette's `Picker` are omawarp's; its own copies are gone. The window was checked against its window tests' screenshots before and after: the same, but for the palette (omawarp's card, a little wider).
