---
date: 2026-11-30
summary: A failing camera or screen share stops only itself and says why; only errors in the audio or the connection end a call; the share comes off the call before the portal closes its stream
status: active
---
# A failing camera or share does not end the call

Every GStreamer error ended the call, labeled "Audio error". Stopping a screen share closed the desktop portal's session first, so its PipeWire stream ended ("target not found") while the share was still in the call, and a test call dropped. Now `CallEngine::handleError` judges an error by its source: from a camera or share bin already taken off, it is ignored; from the camera or share in use, only that stops, and the reason shows in the error line ("Screen sharing stopped: …"); anything else ends the call as "Call error". `Backend::stopScreenShare` takes the share off the call before it closes the portal session. `omateams-offer-test share-error` checks it with a share source that always fails.
