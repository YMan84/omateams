---
date: 2026-11-30
summary: OmaTeams is a personal fork of Kollega on `main`; upstream `develop` is kept for cherry-picks and nothing is pushed
status: active
---
# OmaTeams is a personal fork of Kollega

OmaTeams is the operator's own fork of Kollega (https://github.com/andreacimino/kollega, GPL-3.0-or-later, by Andrea Cimino), an unofficial native Microsoft Teams client in C++ and Qt 6 that talks to the Teams services directly, with no browser engine in the app. The fork's work is on `main`. `origin` is upstream and its `develop` branch is left as it is, so upstream fixes can still be cherry-picked; upstream's C++ patches apply after the same name substitutions as the rename commit (see `rename-to-omateams`). The fork has no remote of its own and is never pushed.

The point of the fork is to replace Teams for Linux (an Electron wrapper around Teams on the web) as the operator's daily Teams client on Omarchy machines. The reason is memory: Teams for Linux used 1,337 MiB of proportional set size five and a half minutes after launch, Kollega 253 MiB, and OmaTeams on Qt Quick 145 MiB (each measured signed in, about seven minutes after launch, with OST's `scripts/ost-measure-memory.sh`). Day to day it is used for one-to-one and group chats, channels with threads, presence, pictures, notifications and the tray.

Upstream's copyright and license notices stay in the files, as GPL-3.0-or-later requires, and the README says OmaTeams is a fork of Kollega.

Rejected: contributing the changes upstream instead of forking. The changes are personal (the operator's theme, launcher and Hyprland), and upstream's direction (Kirigami, Flatpak, translations) is not this fork's.
