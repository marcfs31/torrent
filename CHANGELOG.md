# Changelog

This project follows [Semantic Versioning](https://semver.org).

## [0.12.1] - 2026-12-27

### Fixed

- Dark mode on macOS. Help texts, text fields, the search field and unavailable buttons are easy to
  read, lists are no longer nearly black, and the selected filter stands out.

## [0.12.0] - 2026-12-27

### Changed

- The macOS downloads are signed and checked by Apple, so macOS opens them without a detour through
  the system settings. The Windows installer is still not signed.

## [0.11.0] - 2026-12-26

### Added

- The desktop app in Spanish and Catalan. It follows the language of your system, and the settings
  have a choice that applies right away. Notifications and the messages of the background service
  are translated too. The `torrent` command stays in English.

## [0.10.0] - 2026-12-26

### Added

- An `.rpm` package for Fedora, openSUSE and similar systems.
- An AppImage, which runs on most Linux desktops without an installation.
- The command line as a download of its own for each system, without the desktop app. It suits
  servers, and needs no administrator rights.

### Fixed

- The background service and `torrent get` did not start on systems whose OpenSSL settings are
  made for another version of OpenSSL, such as openSUSE.

## [0.9.0] - 2026-12-26

### Added

- Web links to `.torrent` files, in the Add window and in `torrent add`, `inspect` and `get`. You
  can also drop them on the window, and a copied link that ends in `.torrent` is filled in for you.
- Completion with the Tab key for the `torrent` command, in bash, zsh, fish and PowerShell. It knows
  the commands, their options and the ids of your torrents. The Linux package sets it up, and
  `torrent completion` prints the script for other systems.

## [0.8.1] - 2026-12-26

### Fixed

- The Windows installer now includes Microsoft's C++ runtime. Without it, the app did not start on
  computers that never had it.

## [0.8.0] - 2026-12-26

### Changed

- The app is now called Fors Torrent and has the Fors logo. Your torrents and settings stay, and so
  do the names of the `torrent` and `torrent-desktop` commands.
- On macOS the app is now Fors Torrent.app. Quit and delete the old Torrent.app, and if you made a
  link to the `torrent` command, make it again as the README shows.
- On Windows the app now installs to a folder called Fors Torrent. The installer removes the older
  version.

## [0.7.0] - 2026-12-26

### Added

- A notice at the top of the window when a new version is out, with a link to its download page. The
  app asks GitHub once a day. You can turn this off in the settings, or ask right away with "Check
  for updates" in the Help menu. Nothing is installed without you.

## [0.6.0] - 2026-12-26

### Added

- An icon in the system tray, or in the menu bar on macOS, with the current speed.
- A notification when a download finishes or fails.
- The app opens magnet links and .torrent files from the browser and the file manager, and
  `torrent-desktop` takes them as arguments. Starting the app a second time shows the window that
  is already open.
- A setting to start at login, without the window.

### Changed

- Closing the window keeps the app in the tray. There is a setting to turn this off, and the
  downloads go on either way.
- Quit now also stops the downloads and the background service. Before, it only closed the window.
- The Windows installer stops the app before it updates or removes it.

## [0.5.0] - 2026-12-26

### Added

- A queue with a limit on active downloads and seeds, and `torrent queue` to change its order.
  Three downloads and five seeds run at once unless you change the settings.
- Seeding limits by ratio or time, for all torrents or for one with `torrent limits`, which also
  limits the speed of one torrent.
- `torrent schedule`, which changes the speed limits or pauses everything at chosen times.
- A watched folder, which adds the .torrent files you put into it.
- The desktop window can change all of these, in its settings and in the Torrent menu.

## [0.3.0] - 2026-12-26

### Added

- The desktop window: a list of torrents, an add dialog where you can choose files, a details view
  and settings. `--demo` opens it with made-up torrents.

## [0.2.0] - 2026-12-26

### Added

- A background service, `torrent-service`, that downloads while no window or terminal is open. The
  other programs start it when they need it.
- Torrents come back after a restart or a crash and continue where they were.
- `torrent add`, `inspect`, `list`, `watch`, `show`, `files`, `peers`, `pause`, `resume`,
  `recheck`, `remove`, `settings` and `service`. Those that show something can print JSON.

### Changed

- On macOS the `torrent` command is now inside Torrent.app, next to the Qt libraries it needs.

## [0.1.0] - 2026-12-26

### Added

- `torrent get`, which downloads a magnet link or .torrent file and checks every piece.
  `--verify` reads the finished files back from disk and checks them again.
- A desktop app that opens an empty window. It cannot download yet.
- Packages for macOS (.dmg), Windows (installer) and Linux (.deb). They are not signed yet.
