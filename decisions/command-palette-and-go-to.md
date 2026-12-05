---
date: 2026-12-04
summary: Ctrl+P opens a command palette and Ctrl+G "Go to chat", one Picker that works as omawarp's (every word typed narrows, arrows, Enter, Esc); a first version to try; since 2026-12-05 Ctrl+G is omawarp's GoTo and the palette writes its keys in lower case
status: active
---
# A command palette and "Go to chat"

Ctrl+P lists every command the window has at that moment, each with its key, and Ctrl+G every chat and channel, newest first. Both are one `Picker`: a card near the top of the window over a dimmed one, where typing narrows the list to the items holding every word typed, the arrows move, Enter picks and Esc closes. That is how omawarp's `Picker` works in OmaBraids and omaci, so the keys and the feel are the same across the operator's apps.

It is drawn in OmaTeams' look (a rounded card, icons, the theme's panel), not omawarp's character grid: OmaTeams is not built on omawarp (`live-omarchy-theme`), and the grid look would sit oddly in this window. A move of the frameworks toward OmaTeams' look is being discussed; if it happens, this `Picker` is a candidate to move into omawarp.

## Amended 2026-12-04

The `Picker` is omawarp's now (OmaTeams took omawarp as a submodule): drawn in this look there, with omawarp's interface (`open(heading, list, pick)`), the same keys and behavior.

This is a first version to try. The palette's commands are a list in `Main.qml` that calls the same functions as the buttons and menus, not yet one definition per command shared with them, and "Go to chat" lists chats and channels only, not people without a chat yet.

## Amended 2026-12-05

Ctrl+G is omawarp's `GoTo` (omawarp's `decisions/go-to-list.md`), as in the operator's other apps: it owns the key (off before signing in), opens "Go to chat" in the same `Picker`, keeps the open list in step with the chats and channels, and gives the palette its entry. `Main.qml`'s own Ctrl+G `Shortcut`, `goToChat()` and hand-made palette line went. The palette's keys are written in lower case ("ctrl+n"), as GoTo's entry and the other apps' palettes write them.

## Amended again 2026-12-05

The palette, the key list, Ctrl+W, Ctrl+Q and the number keys are omawarp's too (its `decisions/command-palette.md` and `decisions/number-keys.md`). `CommandPalette` lists OmaTeams' commands (`paletteCommands`, without Go to chat, the tabs and Quit) and then every window's; F1 and Ctrl+? show omawarp's `Help`, the first key list OmaTeams has, with the window's group and OmaTeams' groups (Chats; Message box, Pictures); `NumberKeys` shows the tabs on Ctrl+1 to Ctrl+4 and opens the row at that place on screen of the list shown on Alt+1 to Alt+9. All of them, but Ctrl+W and Ctrl+Q, work only once signed in. OmaTeams' own Ctrl+P, Ctrl+Q and Ctrl+1 to Ctrl+4 `Shortcut`s and `commandPalette()` went. The short notice under the chat's title stays as it is rather than omawarp's `StatusLine`: it is a sentence under the title for six seconds, which `StatusLine` beside the header's buttons would cut short.
