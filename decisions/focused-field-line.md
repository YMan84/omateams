---
date: 2026-11-30
summary: A focused field's border goes three quarters of the way from the line color to the accent; never the full accent, never an extra frame
status: active
---
# The focused field's line

The full accent around the focused message box looked loud, and no change at all hid where the focus was. A focused field's border is `theme.mix(theme.line, theme.accent, 0.75)`: on the message box card, on one-line fields (`InputField`) and on `TextBox`. Tried and dropped along the way: no accent (focus invisible), 25% and 55% (too faint).
