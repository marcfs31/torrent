<img src="packaging/icons/fors-torrent.svg" width="96" alt="">

# Fors Torrent

A torrent download manager for macOS, Windows and Linux, with a desktop app and a command line.
It is written in C++ with Qt and libtorrent.

This is an early version. The desktop app and the command line manage the same downloads. Run
`torrent-desktop --demo` to try the desktop app with made-up torrents.

## Use the desktop app

- Closing the window keeps the downloads running, with an icon in the system tray (in the menu bar
  on macOS). Quit stops them until you open the app again.
- Magnet links and `.torrent` files can open in the app. If another app opens them now, choose
  Fors Torrent in the settings of your system or browser.
- In the settings you can start the app at login, turn off the notifications, or make the app end
  when you close the window.
- Some Linux desktops, such as plain GNOME, have no tray. The app then ends when you close the
  window and shows no notifications, but the downloads go on in the background.
- Once a day the app asks GitHub whether a new version is out, and shows a notice if there is one.
  It never installs anything. You can turn this off in the settings.

## Use the command line

```sh
torrent add "magnet:?xt=urn:btih:..." -o ~/Downloads   # downloads in the background
torrent list
torrent watch                                          # keeps the list up to date
torrent inspect ubuntu.torrent                         # what it holds, without adding it
torrent files 3f2a --only 0,2-4                        # download only these files
torrent pause 3f2a
torrent resume --all
torrent remove 3f2a                                    # keeps the files
torrent settings --upload-limit 500K
torrent service stop
```

A torrent goes by the start of its id, as `torrent list` shows it. `torrent <command> --help` lists
every option, and `--json` gives output for scripts.

The first command starts a background service. It keeps downloading and sharing after the command
ends, and brings your torrents back the next time it starts. It only takes orders from your own
user on this computer. See [docs/protocol.md](docs/protocol.md).

On macOS the command is inside the app. To use it from a terminal:

```sh
sudo ln -s "/Applications/Fors Torrent.app/Contents/Helpers/torrent" /usr/local/bin/torrent
```

### Queue, schedule and seeding

```sh
torrent settings --max-downloads 3 --max-seeds 5       # the others wait in the queue
torrent queue 3f2a top                                 # or up, down, bottom, or a number
torrent settings --seed-ratio 1.5 --seed-time 2d       # stop at whichever comes first
torrent limits 3f2a --upload-limit 200K --seed-ratio none
torrent schedule add --days mon-fri --from 09:00 --to 17:00 --download-limit 500K
torrent schedule add --from 01:00 --to 06:00 --pause
torrent settings --watch-folder ~/Torrents
```

The desktop app has the same options in its settings and in the Torrent menu.

- Downloads and seeds that have not moved any data for about a minute do not count towards the
  limit, so they cannot block the queue.
- Seeding has no limit until you set one. A torrent that reached its limit is paused, and you can
  resume it to keep seeding.
- When several schedule entries match, the first one applies.
- The watched folder adds every `.torrent` file you put into it, and renames the file to end in
  `.added`.

### One download without the service

```sh
torrent get ubuntu.torrent -o ~/Downloads --verify
```

This stops when the download finishes. Run it again to continue a download that was stopped.

A file that is already in the folder under the same name is treated as part of the download, so its
contents can be replaced. The program uploads to other peers, and they can see your IP address. Only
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

Tests only use peers on your own computer. To make a package, run `cpack` in the build
folder. It lands in `packages` there.

## Layout

- `src/engine`: the only code that uses libtorrent
- `src/service`: the background service, `torrent-service`
- `src/protocol`: the messages between the service and its clients
- `src/client`: the connection to the service that the clients share
- `src/cli`: the `torrent` command
- `src/gui`: the desktop app
- `packaging`: installers and license texts

## License

Copyright (c) 2026 Marc Fors. All rights reserved. You can read the code here, but you may not
use, copy or distribute it without permission. See [LICENSE](LICENSE) and
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
