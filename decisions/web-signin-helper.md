---
date: 2026-11-30
summary: Sign in the way Teams on the web does, through the small QtWebEngine helper omateams-signin, because the device code flow is blocked by policy
status: active
---
# Sign in through a browser helper, as Teams on the web does

Upstream signs in with the OAuth device code flow. The company's sign-in policy blocks that flow, so OmaTeams signs in the way Teams on the web does: a small separate program, `omateams-signin` (`native/signin/`), shows Microsoft's sign-in page in QtWebEngine and hands the tokens back. It runs only while signing in and for the silent renewal (every 12 hours, and see `silent-renewal-before-login`); the app itself has no browser engine, so the memory goal of `fork-of-kollega` holds.

The helper keeps its own Microsoft session in `~/.local/share/omateams-signin`, so a renewal needs no password and no prompt. The refresh token lives in the system keychain (QtKeychain), never in a file.

Rejected: embedding QtWebEngine in the app (hundreds of MiB for something used twice a day), and asking for an exemption from the policy (not the operator's to change).
