# Use the command line

The `torrent` command manages the same downloads as the desktop app. On macOS and Windows it needs
[one more step](install.md) after the installation.

```sh
torrent add "magnet:?xt=urn:btih:..."
torrent list
torrent watch
```

You can also [download the command line on its own](install.md#only-the-command-line), for example
for a server.

The first command starts a background service, which keeps downloading and sharing after you close
the terminal. After a restart of the computer, your torrents continue when you next use the
command or open the desktop app.

`torrent <command> --help` lists every option.

## Name a torrent

Commands take the start of a torrent's id, which `torrent list` shows. A few characters are
enough, as long as no other torrent starts with them. `pause`, `resume`, `recheck` and `remove`
accept several ids, or `--all`.

## Commands

| Command | What it does |
| --- | --- |
| `add` | Adds magnet links, web links or `.torrent` files |
| `inspect` | Shows what a torrent holds, without adding it |
| `list` | Shows all torrents |
| `watch` | Shows all torrents and keeps the list up to date |
| `show` | Shows one torrent in detail, and why it failed |
| `files` | Shows the files of a torrent, or chooses which to download |
| `peers` | Shows the computers that a torrent is connected to |
| `pause`, `resume` | Stops or continues torrents. `resume` also tries failed ones again. |
| `recheck` | Compares the files on disk with the torrent |
| `remove` | Takes torrents off the list |
| `queue` | Shows the queue, or moves a download |
| `limits` | Shows or changes the limits of one torrent |
| `schedule` | Shows or changes when other speed limits apply, or everything pauses |
| `settings` | Shows or changes the settings |
| `service` | Starts, stops or checks the background service |
| `get` | Downloads one torrent [without the service](#download-without-the-service) |
| `completion` | Prints a script that [completes commands with the Tab key](#complete-with-the-tab-key) |

## Add and choose files

```sh
torrent add ubuntu.torrent -o ~/Downloads/linux   # save to this folder
torrent add ubuntu.torrent --paused               # do not start yet
torrent inspect ubuntu.torrent                    # numbers the files
torrent add ubuntu.torrent --files 0,2-4          # download only these
torrent files 3f2a --only 0,2-4                   # change it later
torrent files 3f2a --all
```

The numbers of the files can have gaps, so look them up first.

Put links in quotes, because they contain characters that the terminal would interpret.

A web link has to lead to the `.torrent` file itself, not to a page about it:

```sh
torrent add "https://example.com/ubuntu.torrent"
```

If the website wants you to sign in, download the file in your browser and add that.

## Remove

```sh
torrent remove 3f2a                  # keeps the files
torrent remove 3f2a --delete-files   # deletes them too, which cannot be undone
```

Neither command asks for confirmation.

## Settings

`torrent settings` shows the settings, and these options change them:

| Option | Value | At first |
| --- | --- | --- |
| `--folder` | Where new torrents are saved | Your Downloads folder |
| `--download-limit`, `--upload-limit` | A speed for all torrents together, or `none` | `none` |
| `--port` | Port for other peers, or 0 for any | 6881 |
| `--discovery` | `on` or `off`: find peers without a tracker. Many magnet links need this. | `on` |
| `--max-downloads` | Downloads at once, or 0 for no limit | 3 |
| `--max-seeds` | Finished torrents seeding at once, or 0 for no limit | 5 |
| `--seed-ratio` | Stop seeding at this ratio, such as `1.5`, or `none` | `none` |
| `--seed-time` | Stop seeding after `90m`, `12h` or `2d`, or `none` | `none` |
| `--watch-folder` | Folder whose `.torrent` files are added, or `none` | `none` |

Speeds are in bytes per second. `500K` means 500 KiB/s and `1.5M` means 1.5 MiB/s.

The desktop app has the same settings, and its guide explains the
[queue, the seeding limits and the watched folder](desktop-app.md#settings).

## Queue, limits and schedule

```sh
torrent queue                                     # show the queue
torrent queue 3f2a top                            # or up, down, bottom, or a number
torrent limits 3f2a --upload-limit 200K --seed-ratio 2
torrent limits 3f2a --seed-default                # follow the settings again
torrent schedule add --days mon-fri --from 09:00 --to 17:00 --download-limit 500K
torrent schedule add --from 01:00 --to 06:00 --pause
torrent schedule                                  # numbers the entries
torrent schedule remove 1
```

When several schedule entries match, the first one applies. An entry that ends earlier than it
starts runs into the next day.

## The background service

```sh
torrent service status
torrent service stop     # saves everything and stops all downloads
torrent service start
```

Quit in the desktop app also stops the service. It takes orders only from your own user on this
computer.

To keep a second, separate list of torrents, set `TORRENT_DATA_FOLDER` to another folder. Use a
different `--port` there, because both services run at the same time.

## Download without the service

```sh
torrent get ubuntu.torrent -o ~/Downloads --verify
```

`get` downloads one torrent in the terminal and stops when it is finished. Run it again to continue
a download that was stopped. `--verify` reads the finished files back from disk and checks them
again. Without `-o` it saves to the current folder.

A file with the same name that is already in the folder counts as part of the download, so its
contents can be replaced.

## Complete with the Tab key

The shell can complete commands, options, files and the ids of your torrents. The `.deb` and
`.rpm` packages set this up for bash, zsh and fish, so it works in the next terminal that you open.
Otherwise, add a line to the file that your shell reads when it starts:

| Shell | File | Line |
| --- | --- | --- |
| zsh, the usual one on macOS | `~/.zshrc` | `source <(torrent completion zsh)` |
| bash | `~/.bashrc`, or `~/.bash_profile` on macOS | `eval "$(torrent completion bash)"` |
| fish | `~/.config/fish/config.fish` | `torrent completion fish \| source` |
| PowerShell | The file that `$PROFILE` names | `torrent completion powershell \| Out-String \| Invoke-Expression` |

In zsh, the line has to come after `autoload -Uz compinit && compinit`. Add that too if your file
does not have it.

## Scripts

`add`, `pause` and the other commands that change something print one line for each torrent.
`inspect`, `list`, `show`, `files`, `peers`, `queue`, `limits`, `schedule` and `settings` print JSON
with `--json`. This lists the names of all finished torrents with [jq](https://jqlang.org):

```sh
torrent list --json | jq -r '.[] | select(.finished) | .name'
```

Sizes are in bytes, speeds in bytes per second, `progress` goes from 0 to 1, and `added_at` is in
seconds since 1970. The `state` is `fetching_details`, `checking`, `queued`, `downloading`,
`seeding`, `paused` or `failed`.

| Exit code | Meaning |
| --- | --- |
| 0 | It worked |
| 1 | It failed, and the reason is in the error output. `service status` also uses this when the service is not running. |
| 130 | You stopped `torrent get` before it finished |
| Above 100, other than 130 | The command was not written correctly |
