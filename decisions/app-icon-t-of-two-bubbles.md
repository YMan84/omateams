---
date: 2026-12-02
summary: The app icon is a T made of two speech bubbles, gold over amber on a Matte Black tile, drawn by hand as SVG after image-model concepts
status: active
---
# The app icon: a T of two speech bubbles

The old icon, a glossy blue tile with chat bubbles, looked like a phone app and nothing like Omarchy. The new one is a capital T built from two speech bubbles: a wide gold bubble (#ffc107) as the crossbar, its tail at the bottom left, and a tall amber bubble (#e68e0d) as the stem, its tail at the bottom right, on a near-black rounded tile (#121212) with a faint #2e2e2e edge so it does not vanish on a black bar. The colors are Omarchy's Matte Black theme. The T says Teams and the bubbles say chat, and the shapes stay readable at tray size.

It is `native/data/omateams.svg`, the one file behind the installed theme icon, the window and tray icon compiled into the app (`:/OmaTeams/icon.svg`), and the README's logo. It was drawn by hand from the chosen concept, so it is vector and crisp at every size like Omarchy's own icons.

How it was found: concepts from `openai/gpt-image-2.6-flare` on OpenRouter, in rounds: Omarchy's pastel app-icon style (too purple), then Omarchy's brand language (blocky, flat, its theme palettes), then variations on a green tile, then concepts around a T. The two-bubble T was then recolored locally in sixteen Omarchy theme palettes, and Matte Black's gold and amber were picked. The working files are outside the repository.

Rejected: chat-only and people-only motifs (none read as this app), the pastel lavender palette of Omarchy's app icons, and Microsoft's own Teams logo (a purple tile with a T and a person), which this avoids in color and form.

After installing a new icon, the Omarchy shell keeps the old one in memory until `omarchy restart shell`.

## Amended 2026-12-02

The tile is gone and the T is blue: a sky crossbar (#7dcfff) over a strong-blue stem (#3b82f6), enlarged to fill the canvas, so it stands free like Omarchy's own app icons. Of eight blue pairs tried, this one keeps the two bubbles apart at every size and on navy, black and light backgrounds. The other versions, the gold tile among them, are kept in `docs/branding/icon-variants/` with a comparison sheet.
