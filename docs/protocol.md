# Service protocol

The background service (`torrent-service`) owns every download. The desktop app and the command
line are clients of it. Use `src/client/client.h` rather than writing messages by hand.

## Connection

The service listens on `service.sock` in its data folder on macOS and Linux, and on a named pipe on
Windows. Only the user who runs the service can connect. It opens no network port for control.

| System | Data folder |
| --- | --- |
| Linux | `~/.local/share/torrent` |
| macOS | `~/Library/Application Support/Torrent` |
| Windows | `%LOCALAPPDATA%\Torrent` |

`TORRENT_DATA_FOLDER` replaces the data folder, and gives a separate service with its own torrents.

## Messages

Each message is one JSON object on one line, in UTF-8.

```
request   {"id": 1, "method": "pause", "params": {"ids": ["…"]}}
result    {"id": 1, "result": {}}
error     {"id": 1, "error": {"code": "not_found", "message": "There is no such torrent."}}
event     {"event": "torrents_removed", "data": {"ids": ["…"]}}
```

The client picks the `id`. Results can arrive in another order than the requests. Fields that a
side does not know are skipped. The error codes are in `src/protocol/types.h`, along with every
type named below.

The first request has to be `hello`. If the protocol numbers differ, the client may only send
`shutdown`, so those two never change.

## Requests

A `source` is a magnet link, a web link to a `.torrent` file, or the full path of one.

| Method | Parameters | Result |
| --- | --- | --- |
| `hello` | `protocol`, `version` | ServiceInfo |
| `subscribe` | | `torrents`, then events until the connection closes |
| `list` | | `torrents` |
| `preview` | `source`, `peers` | Preview. For a magnet link this waits for peers, and for a web link for the website. |
| `add` | AddRequest. For a magnet link, `wanted_files` needs a `preview` first. After the preview of a web link, this uses the same file. | Torrent |
| `pause`, `resume`, `recheck` | `ids` | |
| `remove` | `ids`, `delete_files` | |
| `files` | `id` | `files` |
| `set_wanted_files` | `id`, `wanted_files` | |
| `peers` | `id` | `peers` |
| `settings` | | Settings |
| `set_settings` | any fields of Settings | Settings |
| `rules_status` | | RulesStatus |
| `move_in_queue` | `id`, `position` | |
| `torrent_limits` | `id` | TorrentLimits |
| `set_torrent_limits` | `id`, any fields of TorrentLimits | TorrentLimits |
| `cancel` | `id` of an open request | |
| `shutdown` | | Sent once everything is saved, just before the service exits |

## Events

| Event | Data |
| --- | --- |
| `torrents_changed` | `torrents`, only the new and changed ones |
| `torrents_removed` | `ids` |
| `settings_changed` | Settings |
| `rules_status_changed` | RulesStatus, when the schedule or the watched folder changes it |

## Limits that are not set

`null` stands for a seeding limit that is not set, because 0 is a limit that stops at once. In
TorrentLimits, `"seeding": null` means that the torrent follows the settings.
