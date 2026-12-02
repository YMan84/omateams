# Context — OmaTeams

How each part of OmaTeams works today, one file per subsystem, written for an agent who has never seen the project. Not a changelog: when behavior changes, the matching file is edited in place in the same change.

- Every file starts with a `## Files` section right after its intro, before any other heading: 3–8 bullets of the subsystem's entry-point paths, one line each, saying what each is (`architecture.md` may list more, and ends with a map to the other files).
- The body describes current behavior, naming real files, classes, functions, tables and settings, and cites the decisions that hold the rationale by slug in backticks (`start-from-cache`) instead of re-explaining it. `context/` says what and how; `decisions/` says why.
- Most files end with `## Known gaps`: concrete limitations verified true today, not a wishlist. Remove or rewrite an entry the moment it is fixed; omit the section when there are none.
- Refer to sections by heading name, never by number. American spelling; never hard-wrap a paragraph.
