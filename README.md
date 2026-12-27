<img src="packaging/icons/fors-torrent.svg" width="96" alt="">

# Fors Torrent

A torrent download manager for macOS, Windows and Linux, with a desktop app and a command line that
manage the same downloads. It is written in C++ with Qt and libtorrent.

This is an early version.

![The Fors Torrent window with a list of torrents and the details of one](docs/images/window.png)

## Guides

- [Install, update or uninstall](docs/install.md)
- [Use the desktop app](docs/desktop-app.md)
- [Use the command line](docs/command-line.md)
- [Fix a problem](docs/troubleshooting.md)

```sh
torrent add "magnet:?xt=urn:btih:..."   # downloads in the background
torrent list
torrent watch                           # keeps the list up to date
```

Fors Torrent uploads to other people while it downloads, and they can see your IP address. Only
download and share what you have the right to.

## Build

You need a C++20 compiler, CMake 3.22 or later, Ninja, Qt 6.4 or later (6.5 or later to make
packages) and [vcpkg](https://vcpkg.io).

```sh
cmake -S . -B build -G Ninja -DTORRENT_BUILD_TESTS=ON \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build
ctest --test-dir build
```

Tests only use peers on your own computer. To make the packages, run `cpack` in the build
folder. They land in `packages` there. On Linux this also needs `patchelf`, `rpmbuild` and
`mksquashfs`, and it downloads the runtime of the AppImage.

## Layout

- `src/engine`: the only code that uses libtorrent
- `src/service`: the background service, `torrent-service`
- `src/protocol`: the messages between the service and its clients
- `src/client`: the connection to the service that the clients share
- `src/web`: downloads the `.torrent` file behind a web link
- `src/cli`: the `torrent` command
- `src/gui`: the desktop app. After changing its texts, build the `update_translations` target and
  fill in the new ones in `translations`. A test finds the missing ones.
- `packaging`: installers, license texts and shell completions
- `docs`: the guides, [the messages](docs/protocol.md) between the service and its clients, and how
  to [sign the macOS downloads](docs/signing.md)

## License

Copyright (c) 2026 Marc Fors. All rights reserved. You may install and use the official
releases for personal use. You can read the code here, but you may not use, copy or distribute it
without permission. See [LICENSE](LICENSE) and
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
