---
date: 2026-12-01
summary: A quote draws as Teams' box, darker than the bubble with a thin bar at its left; a code block wraps inside the bubble
status: active
---
# Quotes and code blocks drawn as in Teams

Qt's rich text only indents a `<blockquote>`, and never wraps a `<pre>`, so quotes looked like plain indented text and terminal output ran out of the bubble. The bubble's text is adjusted before display (`MessageBubble.qml`): a quote becomes a small table, a box darker than the bubble with a thin bar in the theme's faint color at its left and the text padded inside, as Teams draws a quote; Teams' faint outline is left off, because Qt draws a table's outline around every cell. A `<pre>` gets `white-space: pre-wrap`, so its line breaks and spacing stay and long lines wrap (a run without spaces anywhere). Both apply to stored messages too, since they change only how messages are drawn.

A reply's quote (Teams' Reply blockquote) is a separate element drawn above the text, with who and when.
