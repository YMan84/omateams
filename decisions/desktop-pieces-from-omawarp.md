---
date: 2026-12-05
summary: One window per user, raising through Hyprland, the tray icon, start at login and the test helpers are omawarp's (Instance, Hyprland::raise, Tray, Autostart, omawarptest.h); OmaTeams keeps only its own requests, Status submenu, drawn icon, task bar badge and legacy autostart move
status: active
---
# The desktop pieces come from omawarp

omawarp is the master of the operator's apps: where it has a piece, the apps use it and drop their own, with no transition period. OmaTeams therefore uses:

- `Instance` for one window per user, with OmaTeams' requests made and checked in `native/src/startrequest.*` (`one-window-per-user`, amended);
- `Hyprland::raise` to bring the window up, over Hyprland's socket by pid, instead of running `hyprctl dispatch` with the window's class;
- `Tray`, Qt's own tray icon (`QSystemTrayIcon`, which Omarchy's bar shows, submenus included), instead of KDE's `KStatusNotifierItem`. It handles a left click, closing the window to the tray and Quit, so `Main.qml`'s `onClosing` and `main()`'s `quitOnLastWindowClosed` went. It has no "needs attention" state, so unread chats are a red dot drawn into the icon beside the presence dot. The `kstatusnotifieritem` dependency went with it;
- `Autostart` for start at login, its entry named by the desktop file name with the application's display name;
- `omawarp_testing`'s `omawarptest.h` in the tests: the QML warnings collector, `typeInto`, `writeFile` and `saveShot`, and `tst_window` loads the window through `TestWindow`, whose `item()` fails the test on a missing item and gives a stand-in instead of a crash. `tst_window` keeps its own `call()`, which fails the test when the window has no such function (`TestWindow`'s only warns).

OmaTeams keeps what is its own: the Status submenu, drawing the presence and unread chats into the icon, the Unity `LauncherEntry` badge, moving autostart entries of its earlier ids, and, for now and with the operator's agreement, its `OMATEAMS_SCREENSHOT` variables and showcase scripts instead of omawarp's launch options. `context/desktop-integration.md` has the details.

Rejected: keeping OmaTeams' own copies beside omawarp's (two of everything, drifting apart, which is what omawarp was made to end).

## Amended 2026-12-05

The notifications (omawarp's `HelperSender` and the notification sound, `notification-cards`) and the keys every window has (`CommandPalette`, `Help`, `GoTo`, `NumberKeys`, `command-palette-and-go-to`, amended) are omawarp's too.
