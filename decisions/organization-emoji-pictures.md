---
date: 2026-11-30
summary: An organization's own emoji are pictures: a still first frame inside text at text height, animated in reaction chips while the window is in front
status: active
---
# An organization's own emoji as pictures

An organization's own emoji (key `name;documentId`) has a picture in Teams' media service (`customEmojiPicture`: the `imgt2` view, `imgt2_anim` for animated ones, as OST does). Inside a message's text it shows as a still picture of the first frame, a little taller than the text, put in the rich text itself; an earlier version laid an animated picture over the text, which was fragile and cost a redraw per frame. In a reaction chip it animates, with its transparent background, while the window is in front. Until the picture is downloaded, its name shows as `:name:`.

Rejected: animating emoji inside text (an overlay per emoji, redrawing the window continuously, against `no-idle-redraw`).
