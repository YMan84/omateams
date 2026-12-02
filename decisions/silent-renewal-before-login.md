---
date: 2026-11-30
summary: When the browser session has died (a laptop asleep over a weekend), one silent sign-in is tried before the login page shows
status: active
---
# Renew silently once before showing the login page

The browser token Teams on the web uses lasts about 24 hours. After a laptop sleeps over a weekend it has died, and the app would otherwise open on the login page every Monday. Before showing the login page, OmaTeams runs the sign-in helper once without a window; with the helper's Microsoft session still valid, that gets new tokens with no prompt. Only if it fails does the session count as ended (see `start-from-cache` for how an ended session shows).

Rejected: showing the login page at once (a needless prompt most Mondays), and retrying the silent sign-in in a loop (a session that is really over would never be reported).
