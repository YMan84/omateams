---
date: 2026-12-02
summary: The repository follows the Agent Driven Projects layout (CLAUDE.md, plan.md, decisions/, context/, discussions/); the operator's own notes keep only tasks and background
status: active
---
# Docs in the Agent Driven Projects layout

The project's documentation follows the operator's Agent Driven Projects layout spec (kept outside the repository), as Omabraid does: a short `CLAUDE.md` overlay, `plan.md` for goals, open questions, non-goals and the roadmap, `build-instructions.md`, one file per decision in `decisions/`, current state per subsystem in `context/`, and longer reasoning in `discussions/`. `README.md` stays for people using the app, and `native/tests/README.md` keeps the table of what each test covers.

The decisions used to live in the operator's own notes, outside the repository, and the long `CLAUDE.md` mixed orientation with subsystem detail; decisions made since lived only in commit messages. Moving them into the repository puts them next to the code they explain, versioned with it, where every agent finds them. The notes keep the operator's task list and background, with a pointer here.

Rejected: keeping the decisions in the note (outside the repository, invisible to agents that start in it), and keeping the single long `CLAUDE.md` (every session paid for all of it, and it went stale in places).
