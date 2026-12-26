# Use the desktop app

![The Fors Torrent window with a list of torrents and the details of one](images/window.png)

To look around first, run `torrent-desktop --demo`. It shows made-up torrents and downloads
nothing. On macOS the command is `"/Applications/Fors Torrent.app/Contents/MacOS/Fors Torrent" --demo`.

## Add a torrent

Do any of these:

- Click Add, then paste a magnet link or a web link, or choose a `.torrent` file. A magnet link that
  you copied is filled in for you, and so is a web link that ends in `.torrent`.
- Drop a `.torrent` file or a link on the window.
- Open a magnet link in your browser, or a `.torrent` file in your file manager. If another app
  opens them, choose Fors Torrent in the settings of your system or browser.

You then choose the folder and the files. For a magnet link, the list of files comes from other
people who have the torrent, which can take a few minutes. You can click Add before that to
download everything. Clear "Start right away" to add the torrent paused.

A web link has to lead to the `.torrent` file itself, not to a page about it. If the website wants you
to sign in, download the file in your browser and open that.

## Manage your torrents

Select one or more torrents and use the toolbar, the Torrent menu or a right click.

| Action | What it does |
| --- | --- |
| Pause, Resume | Stops or continues the transfer. Resume also tries a failed torrent again. |
| Remove | Takes the torrent off the list. Your files stay, unless you tick "Also delete the downloaded files". |
| Open folder | Opens the folder with the files. A double click does the same. |
| Queue | Moves a download ahead of or behind the others. |
| Limits | Sets the speed and the seeding limits of this torrent only. |

The list on the left filters by status, and the search field by name. Click a column to sort by it.

With one torrent selected, the bottom of the window has three tabs:

- **General** shows the progress, the ratio and the folder, and what went wrong if it failed.
- **Files** shows each file. Clear the box of a file that you do not want.
- **Peers** shows the computers that you are connected to.

| Status | Meaning |
| --- | --- |
| Getting details | Asking other people for the name and files of a magnet link. |
| Checking files | Comparing the files on disk with the torrent. |
| Waiting | In the queue until another torrent finishes. |
| Downloading | Downloading, and uploading the parts that you already have. |
| Seeding | Finished, and uploading to others. |
| Finished | Finished, and no longer uploading. |
| Paused | Stopped by you before it finished. |
| Failed | Stopped by a problem. The General tab says which one. |

## Close or quit

- **Closing the window** never stops your downloads. Fors Torrent stays in the system tray, or in
  the menu bar on macOS.
- **Quit** stops all downloads, also those that you added on the command line. They continue when
  you open Fors Torrent again.

Some Linux desktops, such as plain GNOME, have no tray. Closing the window then ends the app and
its notifications, and the downloads continue in the background.

## New versions

Once a day the app asks GitHub whether a new version is out. If there is one, a bar at the top of
the window has a button that opens the download page. Dismiss hides the bar until the version after
that. "Check for updates…" asks right away. It is in the Help menu, or in the Fors Torrent menu on
macOS.

The app never downloads or installs a version by itself. GitHub sees your IP address and the
version that you have, and you can turn the daily check off in the settings.

## Settings

| Tab | Setting | At first |
| --- | --- | --- |
| General | Folder for new torrents | Your Downloads folder |
| General | [Watched folder](#watched-folder) | None |
| General | Port for incoming peers | 6881 |
| General | Find peers without a tracker. Many magnet links need this. | On |
| General | [Language](#language) | Same as the system |
| General | Theme | Same as the system |
| General | Start when you log in, without the window | Off |
| General | Keep running in the system tray when you close the window | On |
| General | Show a notification when a download finishes or fails | On |
| General | Look for new versions once a day | On |
| Speed | Download and upload limit for all torrents together | No limit |
| Speed | [Schedule](#schedule) | Empty |
| Queue and seeding | Downloads at once | 3 |
| Queue and seeding | Finished torrents seeding at once | 5 |
| Queue and seeding | [Seeding limits](#seeding) | None |

### Language

The app speaks English, Spanish and Catalan. It starts in the first of these that your system
prefers, or in English. A change in the settings applies right away. Dates and numbers follow the
language too. The `torrent` command and these guides are only in English.

### Queue

The other torrents wait for their turn. A torrent that has not moved any data for about a minute
does not count, so that it cannot block the queue.

### Schedule

An entry changes the speed limits, or pauses everything, on the days and times that you choose.
When several entries match, the one highest in the list applies, so use Move up and Move down to
order them. An entry that ends earlier than it starts runs into the next day.

### Seeding

After a download finishes, Fors Torrent uploads it to others. This has no limit until you set one.
You can stop at a ratio, after a time, or at whichever comes first. A ratio of 1 means that you
uploaded as much as you downloaded. A torrent that reached its limit is paused, and you can resume
it to keep seeding.

### Watched folder

Fors Torrent adds every `.torrent` file that you put into this folder, and renames the file to end
in `.added`.