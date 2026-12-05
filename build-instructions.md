# Building, testing and running OmaTeams

Paths are relative to the repository root, `~/Git/omateams`.

## Prerequisites

Arch packages, as `packaging/arch/PKGBUILD` lists them (a new dependency goes there in the same change):

- To build: `cmake`, `pkgconf`, `qt6-tools`.
- To run: `qt6-base`, `qt6-declarative`, `qt6-websockets`, `qt6-multimedia`, `qt6-webengine` (the sign-in helper only), `qtkeychain-qt6`, `kidletime`, `gstreamer`, `gst-plugins-base-libs`, `gst-plugins-bad-libs`, `zlib`, `hicolor-icon-theme`.
- For calls (optional): `gst-plugins-base`, `gst-plugins-good`, `gst-plugins-bad`, `gst-plugins-ugly`, `gst-plugin-pipewire`, `libnice`, `pipewire-pulse`, `xdg-desktop-portal-hyprland`. They must match the installed GStreamer and PipeWire exactly; on a machine whose mirrors lag what is installed, installing them would downgrade both. Check them with `gst-inspect-1.0 <name>` for `webrtcbin`, `x264enc`, `pipewiresrc` and `nicesrc`, one name per call.
- For notification sounds and the ringtone (optional): `sound-theme-freedesktop`, or `ocean-sound-theme`, which is used instead when installed. Notifications go through Omarchy's `omarchy-notification-send` and their sounds play with PipeWire's `pw-play`.

Never run `pacman -Sy` followed by an install on the operator's machines; `pacman -S --needed` without `-y`.

## Build

omawarp, the shared base the window is drawn with, is a git submodule in `native/omawarp`: a fresh clone needs `git submodule update --init` (the package build compiles the working tree, submodule included).

```bash
# Configure once (writes native/build)
cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$HOME/.local -DBUILD_TESTING=ON

cmake --build native/build
```

After a Qt upgrade, configure again (`cmake native -B native/build`) before building: the build folder remembers the old library paths and fails to link.

Developer extras: `omateams-offer-test` (`cmake --build native/build --target omateams-offer-test`, see `context/calls.md`); `omateams-capture`, the protocol recorder, with `-DBUILD_CALL_HELPER=ON`.

## Test

```bash
QT_QPA_PLATFORM=offscreen ctest --test-dir native/build -j2 --output-on-failure
```

The whole suite runs in about ten seconds, without a display or the network. One test file: `QT_QPA_PLATFORM=offscreen native/build/tests/tst_<name> [slot]`. Pictures of the window from the tests: `OMATEAMS_TEST_SCREENSHOTS=<folder> QT_QPA_PLATFORM=offscreen native/build/tests/tst_window`. `context/tests.md` has the rest, including coverage.

## Install and run

```bash
# Build the app itself first: the tests read QML from the source folder, the app from its compiled resources
cmake --install native/build
```

This replaces the installed `omateams` and `omateams-signin`; a running OmaTeams keeps the old copy until it is restarted. A machine's own rules for building, installing and restarting go in the gitignored `CLAUDE.local.md` (see `CLAUDE.md`).

On another machine: `cd packaging/arch && makepkg -fsi` (`packaging/README.md` has the detail).

The log is `~/.cache/omateams/omateams/omateams.log` (categories `omateams.*`; `QT_FORCE_STDERR_LOGGING=1` sends it to the terminal too).

## A second instance for trying things

A test instance must not reach the operator's keychain, or it signs in as them. Give it its own folders, an empty runtime folder, no D-Bus and another user name (unsetting the D-Bus address alone is not enough: Qt finds the keychain through the socket in `XDG_RUNTIME_DIR`):

```bash
S=<a scratch folder>; mkdir -p $S/config $S/cache $S/data $S/run; chmod 700 $S/run
env -u DBUS_SESSION_BUS_ADDRESS USER=omateams-sandbox XDG_CONFIG_HOME=$S/config XDG_CACHE_HOME=$S/cache \
    XDG_DATA_HOME=$S/data XDG_RUNTIME_DIR=$S/run QT_QPA_PLATFORM=offscreen QT_FORCE_STDERR_LOGGING=1 \
    timeout 10 native/build/omateams
```

It starts signed out; it is useful for start-up warnings and database upgrades. `OMATEAMS_DEMO=1` replaces every name, title and message with made-up ones, for screenshots.

## Other tasks

- Refresh the emoji list from Teams: `native/tools/update-emoticons.py [version]` (rewrites `native/data/emoticons.json`).
- Measure memory as before: `~/Git/ost/scripts/ost-measure-memory.sh --pid <pid> --delay 420` (PSS over the process tree, seven minutes after launch, signed in).
