---
date: 2026-11-30
summary: An idle window draws no frame: no endless spinner for a picture that never comes, no list highlight gliding after the current row; tst_window checks it
status: active
---
# An idle window draws nothing

The window was redrawing while idle, about 3% of one core, nearly all of it drawing (measured with `perf`): a spinner left running for a picture that never downloaded, and the lists' built-in highlight gliding after the current row. Both were removed (`highlightFollowsCurrentItem: false` on lists that show no current row; a spinner only while a download is in flight). `tst_window` checks that an idle window draws no frame, so an animation that never stops fails the suite.

Why: the app is open all day on a laptop; a few percent of a core all day is battery for nothing.
