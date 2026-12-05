---
date: 2026-11-30
summary: A second start hands show or open-chat <id> to the running window over a local socket and exits; the window is raised through Hyprland
status: active
---
# One window per user, and --open-chat

OmaTeams runs once per user (`native/src/instance.*`, the pattern of omaci and Omabraid): a second start connects to the running instance's local socket (`omateams-<user>`), hands over "show" or "open-chat <id>" (`omateams --open-chat <id>`) and exits; with nothing answering it starts normally and opens the chat once the saved list is up. The running window raises itself through Hyprland (`hyprctl dispatch`, which takes Lua here), since a Wayland app cannot raise itself.

This is how the atom launcher's `ot` opens a chat (`launcher-chats-file`) and how a desktop notification's action reaches the window.

Rejected: a D-Bus single instance (the freedesktop Application interface): standard, but not the pattern of the operator's other apps, and raising the window would still need Hyprland or an activation token.

## Amended 2026-12-05

The socket and the hand-over are omawarp's `Instance` now (omawarp's `decisions/one-window-per-user.md`), and OmaTeams' own `native/src/instance.*` is gone. A request is a list of lines: empty to show the window, `{"open-chat", <id>}` to open a chat; the window checks it where it acts on it (`native/src/startrequest.*`: only a Teams conversation id opens a chat, anything else is ignored). The socket is still `omateams-<USER>`, from the application name. Raising is omawarp's `Hyprland::raise`, which asks Hyprland over its socket to focus this process's window by pid, with no `hyprctl` (`desktop-pieces-from-omawarp`).

## Amended again 2026-12-05

The notification cards' clicks and buttons are requests too (`notification-cards`): `{kind, value}` for `open-chat`, `open-activity`, `answer-call`, `decline-call`, `open-download`, `show-download`, `join-meeting` and `open-meeting-chat`, from `omateams --<kind> <value>`. `StartRequest` checks each value's shape by kind and `Backend::actOn` acts on it, saying whether the window comes up: a declined call and an opened download leave it where it is.
