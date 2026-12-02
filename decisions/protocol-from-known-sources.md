---
date: 2026-11-30
summary: Never invent a Teams endpoint or field: take it from purple-teams, Teams web captures and code, or OST's notes, and log unknown shapes before using them
status: active
---
# The Teams protocol comes from known sources only

Microsoft's Teams protocol is undocumented. Every endpoint, field and value OmaTeams uses comes from one of: purple-teams (EionRobb's Pidgin plugin) for chat, presence and sign-in; captures of Teams on the web (`omateams-capture --capture`, `native/call/`) and its minified code for calling; and OST (`~/Git/ost`), whose `src/api/` and `docs/spec/` hold verified details (custom emoji, presence, the Activity feed's per-entry read flag, picture views, code blocks, reaction keys). The code cites its source in a comment. When a response's shape is not known, it is logged (with secrets masked) before anything relies on it.

OST is a reference only: it is not built, run or fixed (the operator stopped using it).

Why: a guessed field fails silently or, worse, works against one tenant and not another; a cited source can be checked again when Microsoft changes something.
