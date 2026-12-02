---
date: 2026-12-01
summary: The connection status floats as a small framed label over the chat list's bottom-left corner, instead of taking a row under the columns
status: active
---
# The connection status floats over the corner

The status of `start-from-cache` ("Loading profile...", "Offline: trying to connect again...") was a row under the window's columns, so the chat and the list shrank when it appeared and grew back when it went, a few seconds after every start. It now floats over the chat list's bottom-left corner as a small framed label (`statusBar` in `Main.qml`) and takes no room. `tst_window` checks that the chat and the list keep their size when it shows.

Rejected: a full-width overlay along the bottom (it would cover the floating message box of `floating-message-box`).
