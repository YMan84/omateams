---
date: 2026-11-30
summary: One Arch PKGBUILD builds the working copy; no Flatpak, AppStream or GitHub workflows; the GStreamer plugins only calls need are optional dependencies
status: active
---
# One PKGBUILD that builds the checkout

`packaging/arch/PKGBUILD` builds the working copy it sits in (`cd packaging/arch && makepkg -fsi`), on x86_64 and aarch64, so the operator's other Omarchy machines install the same way Omabraid does. A new dependency goes into it. Day to day on the development machine the app is installed with `cmake --install native/build` into `~/.local` (see `build-instructions.md`).

The Flatpak manifest, the AppStream metainfo, the PKGBUILD that built upstream from GitHub and all of `.github/` were deleted: the fork has no remote to run workflows on, and the Flatpak layout is not used.

The GStreamer plugins only calls need (gst-plugins-bad, -good, -ugly, gst-plugin-pipewire) are optional dependencies, so `makepkg -fsi` never forces them in: a machine whose configured mirrors lag its installed GStreamer and PipeWire cannot install them without downgrading both (see `calls-need-gstreamer-plugins`). `qt6-webengine` is a dependency for the sign-in helper.

Rejected: no packaging at all (other machines would need a manual install and nothing would track dependencies), and keeping both PKGBUILDs (the GitHub one does not match a fork that is never pushed).
