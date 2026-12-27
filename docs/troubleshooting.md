# Fix a problem

## Installing and opening

| Problem | What to do |
| --- | --- |
| Windows does not let you open Fors Torrent | The Windows installer is not signed. Follow the steps in [Install Fors Torrent](install.md#windows). |
| macOS does not let you open Fors Torrent | Versions before 0.12.0 are not signed. Install the [latest one](https://github.com/marcfs31/torrent/releases). |
| `torrent` is not found in a terminal | On macOS and Windows the command needs [one more step](install.md). |
| "Could not start the background service" | Install Fors Torrent again. |
| "The background service did not respond" | Read the [log](#where-things-are), then restart your computer. |
| "The background service is version …, which does not match this program" | Run `torrent service stop`, then open Fors Torrent again. |

## A download does not start or is slow

1. **Look at the status.** Waiting means that the queue is full. You can move the torrent up, or
   allow more downloads at once in the settings.
2. **Look at the bottom of the window**, or at the end of `torrent list`. It says when the schedule
   has paused everything.
3. **Look at the Peers tab**, or run `torrent peers`. Without peers, nobody who has the files is
   online or reachable now. Older torrents may have nobody left.
4. **Check that peers can be found.** "Find peers without a tracker" has to be on for magnet links
   that name no tracker.
5. **Check your network.** A firewall has to let Fors Torrent through. Peers connect to port 6881,
   over both TCP and UDP. Fors Torrent asks your router to open the port, but not every router does.
   Some work, school and public networks block torrents.
6. **Check the speed limits** in the settings, in the schedule and of the torrent itself.

## A torrent failed

The General tab and `torrent show` say why. Common reasons are a full disk, a folder that Fors
Torrent may not write to, and a drive that is not connected. Fix that, then resume the torrent.

If you moved, changed or deleted some files, check them again with `torrent recheck`. Fors Torrent
downloads the missing and damaged parts again. It cannot follow files to another folder.

## A file in the watched folder is not added

The bottom of the window and `torrent list` say why. The file has to end in `.torrent`. Once you
fix or replace the file, Fors Torrent tries again.

## Privacy

Everyone who downloads or shares the same torrent can see your IP address, and Fors Torrent uploads
while it downloads. Only download and share what you have the right to.

Other computers cannot control Fors Torrent. The background service takes orders only from your own
user on this computer.

## Where things are

| System | Data folder | Choices of the window, such as the theme |
| --- | --- | --- |
| macOS | `~/Library/Application Support/Torrent` | `~/Library/Preferences/io.github.marcfs31.Torrent.plist` |
| Windows | `%LOCALAPPDATA%\Torrent` | `HKEY_CURRENT_USER\Software\Torrent` in the registry |
| Linux | `~/.local/share/torrent` | `~/.config/Torrent/Torrent.conf` |

The data folder holds `torrents.db`, with your torrents and settings, and `service.log`, with the
messages of the background service since it last started. Quit Fors Torrent before you copy or
delete the folder.

## Report a problem

Open an [issue on GitHub](https://github.com/marcfs31/torrent/issues). Say which system you use,
what `torrent --version` prints, and what you did. Issues are public, and the log can hold the
names of your files, so read it before you share it.
