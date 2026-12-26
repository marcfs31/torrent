# Changelog

This project follows [Semantic Versioning](https://semver.org).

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
