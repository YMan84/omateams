---
date: 2026-11-30
summary: An ordinary call end (ended, declined, busy, no answer) leaves the call bar after 5 seconds; a failure stays with a close button until dismissed
status: active
---
# How a finished call leaves the call bar

"Call ended" stayed in the call bar for good. An ordinary end (`isOrdinaryCallEnd`: ended, declined, busy, no answer) now clears itself after 5 seconds, and the bar goes with it. A failure ("Call failed (…)", "Call error: …", "Media connection failed") keeps its reason so it can be read, with a close button on the bar once the call is over.
