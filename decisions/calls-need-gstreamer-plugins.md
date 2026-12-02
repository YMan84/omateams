---
date: 2026-11-30
summary: Native calls need GStreamer's bad, good and ugly plugins and the PipeWire plugin; they are optional dependencies and must match the installed GStreamer and PipeWire exactly
status: active
---
# Calls need the GStreamer plugins

Calls run on GStreamer's webrtcbin (`native/src/callengine.*`). OmaTeams builds against the GStreamer libraries alone (`gst-plugins-bad-libs` brings the headers), but at run time a call needs four plugin packages: `gst-plugins-bad` (WebRTC, DTLS, SRTP), `gst-plugins-good` (RTP), `gst-plugins-ugly` (H.264 through x264) and `gst-plugin-pipewire` (microphone, speakers, camera, the screen-share stream). They pin each other's and PipeWire's exact versions. They are optional dependencies (`arch-pkgbuild-from-checkout`).

Calls and screen sharing stay off where the plugins cannot be installed: on a machine whose installed GStreamer and PipeWire are newer than its configured mirrors, installing the plugins would downgrade both.

## Amended 2026-12-01

Once the plugins were installed, the two-engine test (`omateams-offer-test loop`) passed, and Teams' Echo test call worked with audio both ways and screen sharing.
