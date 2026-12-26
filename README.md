# Torrent

A torrent download manager for macOS, Windows and Linux, with a desktop app and a command line.
It is written in C++ with Qt and libtorrent.

This is an early version. The command line can download one torrent at a time. The desktop app
needs the background service, which is still being built. Run `torrent-desktop --demo` to try the
window with made-up torrents. "Torrent" is a placeholder name.

## Download a torrent

```sh
torrent get "magnet:?xt=urn:btih:..." -o ~/Downloads
torrent get ubuntu.torrent --verify
```

Run the same command again to continue a download that was stopped. A file that is already in the
folder under the same name is treated as part of the download, so its contents can be replaced.

The program uploads to other peers while it downloads, and stops when the download finishes.
Other peers can see your IP address. Only download and share what you have the right to.

## Build

You need a C++20 compiler, CMake 3.22 or later, Ninja, Qt 6.4 or later (6.5 or later to make
packages) and [vcpkg](https://vcpkg.io).

```sh
cmake -S . -B build -G Ninja -DTORRENT_BUILD_TESTS=ON \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build
ctest --test-dir build
```

Tests only use peers on your own computer. To make a package, run `cpack` in the build folder.

## Layout

- `src/engine`: the only code that uses libtorrent
- `src/cli`: the `torrent` command
- `src/gui`: the desktop app
- `packaging`: installers and license texts

## License

Copyright (c) 2026 Marc Fors. All rights reserved. You can read the code here, but you may not
use, copy or distribute it without permission. See [LICENSE](LICENSE) and
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
