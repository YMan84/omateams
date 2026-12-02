---
date: 2026-11-30
summary: Open on the cached chat list and connect in the background; cached messages can be read, the message box waits, and an ended session shows a Sign in again banner over the list
status: active
---
# Start from the cache, connect in the background

Connecting took three to six seconds behind a full-page spinner. Now the window opens on the saved chat list at once, and a chat can be opened to read its stored messages. The message box is disabled, its placeholder saying it is connecting, and becomes active the moment the connection is up; nothing can be sent before then, so nothing can be lost or sent twice. What the app is doing shows in a quiet status line (see `connection-status-overlay` for where it sits).

When connecting fails, the list stays on screen, read-only. A network or service failure says it is offline and retries after 3, 5, 10 and 20 seconds, then every 30. An ended session (the silent renewal of `silent-renewal-before-login` could not sign in) shows a "Sign in again" banner over the list, and the sign-in window opens only when it is clicked. A cache of any age is shown and refreshed within seconds; with no cache and a valid session the list starts empty with the status saying it is loading; with no session the login page shows.

Rejected:
- Queuing what is typed and sending it once connected: a send queue with retry rules, and a message could be lost or duplicated if the session turns out to be over.
- Showing the list but opening nothing until connected: the user still waits in front of a list that cannot be used.
- Any failure going to the login page, or an ended session replacing the list at once: a short network drop would throw the user out of a readable list, and the login would start uninvited.
- A thin progress bar along the top (says nothing when it stalls), nothing unless it fails (a slow connection looks frozen), hiding a cache older than a week (a rule rarely seen, for a few seconds of stale previews).
