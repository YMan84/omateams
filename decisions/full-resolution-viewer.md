---
date: 2026-12-01
summary: The picture viewer shows the message's copy at once and lays Teams' full-resolution view (imgpsh_fullsize) over it; a picture pixel is a screen pixel on a HiDPI screen
status: active
---
# The picture viewer at full resolution

A message's picture points at Teams' `imgo` view, which serves at most 800 px on the longest side, and the viewer drew each picture pixel as one window unit, so on a 2x screen it was also stretched to twice its pixels. The viewer now shows the message's copy at once, fetches Teams' full-resolution view (`/views/imgpsh_fullsize`, what Teams' own viewer uses, from OST's notes) through the media cache, and lays it over the copy when it is in, without blanking. A picture's size counts screen pixels (its pixels divided by the screen's device pixel ratio), so at "fit" it is never stretched past its own size, and a large picture made small is mipmapped. "Save image" saves the full resolution. `tst_imageviewer` also runs at `QT_SCALE_FACTOR=2`.
