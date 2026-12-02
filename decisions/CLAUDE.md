# Decisions — OmaTeams

What has been decided and why, one file per decision, named by a short slug that is also its ID. There are no decision numbers and no log table: agents working in parallel on separate branches conflict over both.

- New decision? Add a new `<slug>.md` file here, in the same change as the work it covers. The slug is two to five kebab-case words naming the subject, unique in this folder. Cite decisions elsewhere by slug, in backticks.
- Each file starts with frontmatter: `date:`, `summary:` (one line saying what was decided) and `status:` (`active`, or `superseded by <slug>`). Then the why: constraints, alternatives rejected, trade-offs accepted.
- Never rewrite an old decision silently. Add a dated `## Amended <date>` section at its end, or write a new decision with `supersedes: <slug>` and set the old one's status to `superseded by <new slug>`. That status line is the only edit ever made to another decision's file.
- Long-form explorations that span several decisions live in `discussions/`; decision files link there instead of repeating them.
- No need to narrate relative timing ("same day", "right afterwards"); the date line orders decisions.
- State the decision, not how it came up. Skip "the user asked" / "prompted by" framing. Keep the *why* (constraints, trade-offs, precedent, root cause); drop how the conversation got there.
- American spelling; never hard-wrap a paragraph.

Every decision, oldest first, with its date, slug, status and summary:

```bash
for f in decisions/*.md; do [ "${f##*/}" = CLAUDE.md ] && continue; printf '%s  %-32s %-10s %s\n' "$(sed -n '1,8s/^date: //p' "$f")" "$(basename "$f" .md)" "$(sed -n '1,8s/^status: //p' "$f" | cut -d' ' -f1)" "$(sed -n '1,8s/^summary: //p' "$f")"; done | sort
```
