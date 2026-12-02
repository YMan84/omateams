---
date: 2026-11-30
summary: The whole interface is plain Qt Quick (Kirigami removed), every screen carried over, built on a branch and merged once the daily path worked
status: active
---
# Rewrite the interface in plain Qt Quick

Upstream's interface was 14 QML files on Kirigami, colored through a KDE color scheme that only changed on restart. It was rewritten in plain Qt Quick with the Basic controls style, drawn from the live Omarchy theme (see `live-omarchy-theme`), and Kirigami was removed from the app. The C++ backend did not depend on the interface (QML talks only to context objects such as `backend` and `desktop`), so only QML changed. The KDE Frameworks libraries the C++ uses (notifications, the tray's status notifier item, idle time) stay.

Scope: everything the interface had was carried over, so nothing was lost: the four tabs (chats, teams and channels, calendar, activity), the chat with its threads, the image viewer, the person card, the dialogs (new chat, new meeting, edit, delete), the settings page and the call page.

How it landed: built on the branch `qtquick` and fast-forwarded into `main` once the daily path worked on a dark and a light theme (login, chat list, chat with threads and pictures, presence and status, new chat, person card, viewer). Done meant: the window starts without a QML warning, follows a theme switch live, and its memory was measured (145 MiB against Kirigami's 253 MiB).

Rejected:
- Staying on Kirigami with a generated color scheme: three KDE interface packages, the KDE look, and colors only after a restart.
- A spike next to Kirigami, chosen at start-up: two interfaces to keep working, when the rewrite was wanted anyway.
- Merging only when every screen was done (problems found late), or building straight on `main` (the window cannot be half Kirigami).
- Drawing the window inside the Quickshell desktop shell (the backend would become a separate program with its own protocol), a terminal interface (pictures only in kitty-protocol terminals), GTK4 with libadwaita (rewrite plus a Qt-to-GTK bridge).

The longer reasoning is in `discussions/qt-quick-rewrite.md`.
