---
date: 2026-12-01
summary: The message box stays plain text with Markdown: code blocks go out in Teams' own format, web addresses as links, and MarkdownHighlighter colors the text as it will be sent; no rich-text editor
status: active
---
# A plain-text message box with Markdown

What is typed is plain text, turned into Teams HTML when sent (`textToHtml` in `native/src/content.*`): `**bold**`, `*italic*`, `~~strike~~`, `` `code` ``, lists, `>` quotes, and ``` blocks. A code block goes out in Teams' own format (`codeBlockHtml`: an empty CodeBlockEditor paragraph, then `<pre class="language-…" itemid><code>`, from OST's notes), so Teams users see a real code block; a language after the fence is kept when Teams knows it (aliases such as `py` and `sh` too), plain text otherwise. Received, that marker paragraph is not drawn. The code-block button and Ctrl+Shift+C wrap the selected lines in fences or start an empty block; inside a block Enter adds a line, and Ctrl+Enter always sends. Any `http(s)://` address typed or pasted goes out as a link (`<a href rel="noreferrer noopener" target="_blank">`), with its underscores and `&` intact and without the punctuation, quote or bracket after it.

`MarkdownHighlighter` (`native/src/markdownhighlighter.*`) colors the box's text as it will be sent: fences dimmed, code on the code background, addresses underlined; the text itself stays plain.

Rejected: a rich-text editor like Teams' (formatting shown as typed, no markers): a much bigger rewrite of the composer, for little gain to someone who writes Markdown anyway. A link button with an Insert link popup was offered and not wanted: pasted addresses becoming links is enough.
