---
date: 2026-11-30
summary: On first start the keychain entry and the sign-in helper's folder move to the new names, so no new sign-in; the cache is rebuilt instead of moved
status: active
---
# Keep the session across the rename, rebuild the cache

On its first start OmaTeams reads the old keychain entry (service name `kollega`, an old name in `MigratingTokenStore` in `native/src/oauth.cpp`, which copies the token to the new entry and removes the old one) and moves the helper's session folder from `~/.local/share/kollega-signin` to `~/.local/share/omateams-signin`. There is no new sign-in and no new Microsoft prompt. The cache and log in `~/.cache/kollega/kollega` are not moved: the chat list is fetched again on the first start, a few seconds slower once. `~/.config/kollega/kollega.conf` held only the push channel's endpoint ID and is not moved either; OmaTeams registers a new endpoint once.

Rejected: starting clean (one more sign-in and Microsoft's "Stay signed in?" prompt, with the old keychain entry and folders left behind), and moving the cache too (more migration code for data rebuilt in seconds).
