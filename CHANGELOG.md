# Changelog

This project follows [Semantic Versioning](https://semver.org).

## [Unreleased]

### Added

- `torrent get`, which downloads a magnet link or .torrent file and checks every piece.
  `--verify` reads the finished files back from disk and checks them again.
- A desktop app with a list of torrents, an add dialog where you can choose files, a details view
  and settings. `--demo` opens it with made-up torrents.
- Packages for macOS (.dmg), Windows (installer) and Linux (.deb). They are not signed yet.
