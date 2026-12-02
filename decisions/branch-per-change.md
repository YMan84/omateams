---
date: 2026-12-02
summary: Each change gets its own branch off main, fast-forward merged into main once the suite passes and the app is rebuilt; never pushed
status: active
---
# A branch per change, fast-forward merged

Work happens on a short kebab-case branch off `main` (`git switch -c <name>`), one per change. Commit there once the whole suite passes, then fast-forward merge into `main` (`git merge --ff-only`) and delete the branch (`git branch -d`). Stage only the files of the change, whole files rather than hunks. Commit messages say what and why, name the decisions by slug where relevant, are never hard-wrapped, and carry no AI-attribution trailer. Nothing is pushed: `origin` is upstream and the fork has no remote of its own.

This replaces committing finished features straight to `main`. It is the same rule Omabraid follows, and it keeps agents working in parallel off each other's changes, which the layout in `docs-layout` is built for.
