---
date: 2026-11-30
summary: The app is renamed OmaTeams with plain names (omateams, omateams-signin, omateams_core, OMATEAMS_*, omateams.*), no reverse-DNS id, in one mechanical commit
status: active
---
# Rename to OmaTeams with plain names

The application is OmaTeams. The names are plain, as Omabraid's are: the application ID is `omateams` (no reverse-DNS ID), the programs `omateams` and `omateams-signin`, the files `omateams.desktop`, `omateams.notifyrc` and the icon `omateams`, the library `omateams_core`, the environment variables `OMATEAMS_*`, the log categories `omateams.*` and the translation files `omateams_<language>.ts`. The old `KOLLEGA_*` variables stopped working with no fallback: the only user is the operator and they are developer switches.

The rename was done first, as one purely mechanical commit (`a041c6e`, its substitutions listed in its message), so upstream's C++ patches can still be applied after the same substitutions: `Kollega` to `OmaTeams`, `kollega` to `omateams`, `KOLLEGA` to `OMATEAMS`, `io.github.andreacimino.kollega` to `omateams`. Upstream's QML patches no longer apply since `qt-quick-rewrite`.

Rejected:
- A reverse-DNS ID such as `io.github.<name>.omateams`: it keeps the Flatpak and AppStream layout, which is not wanted, and needs a name or domain to be chosen and owned.
- Fallbacks for the old variables: they would protect scripts that do not exist and keep old names in the code.
