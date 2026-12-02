---
date: 2026-11-30
summary: Why the interface was rewritten in plain Qt Quick on the live Omarchy theme rather than kept on Kirigami, and what was measured
---
# Rewriting the interface in plain Qt Quick

The decision is `qt-quick-rewrite`, with the look in `live-omarchy-theme`. This is the reasoning behind them.

## What there was

Kollega's interface was 14 QML files, 2,343 lines, on Kirigami. What it used of Kirigami was mostly spacing and colors (`Kirigami.Units` 133 times, `Kirigami.Theme` 75), plus 17 dialogs, 5 prompt dialogs, 14 actions, 5 placeholder messages, a few pages, a search field and an inline message. Its colors came from `~/.config/kdeglobals`, which the operator's dotfiles wrote from the Omarchy theme (a themed template and a theme-set hook), and they changed only when the app restarted. The C++ backend did not depend on the interface at all: QML talked to two context objects, `backend` and `desktop`. That made a rewrite of the interface alone feasible without touching the protocol code.

## Why not stay on Kirigami

Three KDE interface packages for a single app, a KDE look on a Hyprland desktop, and a theme switch that needed a restart. Memory also mattered, the reason for the fork (`fork-of-kollega`): Kollega on Kirigami used 253 MiB PSS; after the rewrite OmaTeams used 145 MiB (101 MiB private heap), measured the same way, seven minutes after launch, signed in.

## The reference apps

omaci and Omabraid already followed the Omarchy theme live through a small `Theme` class (about 280 lines: `colors.toml` watched, the fontconfig monospace font, the text size from `shell.toml`, Hyprland's rounding). Their look is a character grid: one monospace font at one size, panels as thin frames with titles in their edge, plain text only. That suits a git client; it does not suit a chat, which needs bubbles, avatars, pictures inline, and Teams' bold, links and mentions. So the class was copied and the look was not: an ordinary chat layout, every color and size taken from `theme`.

## Options weighed

- A spike next to Kirigami, picked at start-up: two interfaces to keep working, when the rewrite was wanted anyway.
- Building on `main` screen by screen: a window cannot be half Kirigami and half plain Qt Quick, so `main` would be broken in between.
- Merging only when every screen was done: the new interface would be used only at the very end, and problems would show late. The chosen middle way: build on a branch and merge once the daily path worked, the remaining screens following on `main`. In the event every screen was done before the merge.
- A shared theme library for the three apps: one fix for all, but new setup and a build dependency for each, and their needs could pull it apart. Copying (MIT allows it, notice kept) was simpler.
- Quickshell, a terminal interface (about 50 MiB, pictures only in kitty-protocol terminals), GTK4 with libadwaita: each a much bigger change for little gain.

## What done meant

The window starts without a QML warning (`tst_window` enforces it), follows a theme switch live on a dark and a light theme, and its memory was measured. The upstream QML warnings Kollega printed on every start (a required property not initialized in the chat list rows, a binding loop on a height, a shortcut with several key bindings) went away with the files they were in.
