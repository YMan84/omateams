# Installing OmaTeams

## Arch Linux (Omarchy), x86_64 and aarch64

`arch/PKGBUILD` builds the working copy it sits in, the way Omabraid's does, and installs the package (the omawarp submodule must be checked out: `git submodule update --init`):

    cd packaging/arch
    makepkg -fsi

`-s` installs the missing build and run dependencies from pacman; `-i` installs the package (it asks for the sudo password once). Without `-i`, `makepkg -f` only builds it, and `sudo pacman -U packaging/arch/omateams-*.pkg.tar.*` installs it afterwards.

The GStreamer plugins that calls need (`gst-plugins-good`, `-bad`, `-ugly`, `gst-plugin-pipewire`, `libnice`) are optional dependencies, so the package installs on a machine where installing them would downgrade GStreamer and PipeWire. Without them everything but calls works.

The window draws its icons with the Nerd Font Omarchy installs (any Nerd Font set as the monospace font works); without one the icons are empty boxes.

"OmaTeams" then shows up in the menu; the first start opens Microsoft's sign-in page in a small window.

## Other distributions

Build from source (see `native/CMakeLists.txt` for the libraries: Qt 6.5+ with QtWebEngine for the sign-in helper, KF6 Notifications/StatusNotifierItem/IdleTime, QtKeychain, GStreamer 1.22+ with webrtcbin, libnice, gst-plugin-pipewire):

    cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=~/.local
    cmake --build native/build
    cmake --install native/build
