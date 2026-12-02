---
date: 2026-12-02
summary: GIFs in messages play on their own while the window is in front, known by their file's first bytes; every other picture stays a still Image
status: active
---
# GIFs play while the window is in front

A GIF in a message (Giphy's, or one uploaded to Teams) plays in the chat and in the viewer, as Teams plays them. A downloaded picture is a GIF when its file starts with `GIF87a` or `GIF89a`; the address cannot tell, because a GIF uploaded to Teams is served from `.../views/imgo` with no extension. Only those get an `AnimatedImage`, created by a `Loader`; every other picture stays a plain `Image`, decoded off the interface thread at display size, so screenshots pay nothing for it.

It plays only while the window is in front and visible (`animate`), the rule animated emoji already follow (`organization-emoji-pictures`), so a window in the background draws nothing (`no-idle-redraw`). In the viewer a GIF plays while it is open and the application is active, at the message's copy: no full-resolution view is laid over it, since whether Teams' `imgpsh_fullsize` keeps the animation is not known.

Rejected: playing only while the pointer is over the GIF. Quieter, but not what Teams does.
