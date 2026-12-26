# Install Fors Torrent

Download the file for your computer from the
[releases page](https://github.com/marcfs31/torrent/releases).
You may use it for personal use, as the [license](../LICENSE) says.

| System | Needs | File ends in |
| --- | --- | --- |
| Mac with Apple silicon | macOS 14.4 or later | `Darwin-arm64.dmg` |
| Mac with an Intel processor | macOS 14.4 or later | `Darwin-x86_64.dmg` |
| Windows | 64-bit Windows 10 version 1809 or later | `Windows-AMD64.exe` |
| Linux | 64-bit Intel or AMD, and Ubuntu 22.04 or another system with `.deb` packages and glibc 2.34 or later | `Linux-x86_64.deb` |

The installers are not signed yet, so macOS and Windows cannot tell who made them and warn you.
Only continue if the file came from the releases page. You can also
[check the file](#check-the-file) first.

## macOS

1. Open the `.dmg` file and drag Fors Torrent to the Applications folder.
2. Open Fors Torrent. macOS says that it cannot check the app, so close that message.
3. Choose Apple menu > System Settings, then click Privacy & Security in the sidebar.
4. Scroll down to Security and click Open Anyway next to the message about Fors Torrent. The button
   is there for about an hour after you tried to open the app.
5. Confirm with your password.

You only do this once for each version. Apple describes the same steps in
[Open a Mac app from an unknown developer](https://support.apple.com/guide/mac-help/mh40616/mac).

To use the `torrent` command in a terminal, link it once:

```sh
sudo mkdir -p /usr/local/bin
sudo ln -s "/Applications/Fors Torrent.app/Contents/Helpers/torrent" /usr/local/bin/torrent
```

## Windows

1. Open the installer. If a blue window says "Windows protected your PC", click More info, then
   Run anyway.
2. Follow the installer. Fors Torrent is then in the Start menu.

If Smart App Control is on, Windows 11 blocks unsigned apps and has [no exception for a single
app](https://support.microsoft.com/windows/smart-app-control-faq-285ea03d-fa88-4d56-882e-6698afdb7003).
Turning it off lowers the protection of the whole computer, so waiting for a signed version is the
safer choice.

If Windows says that `VCRUNTIME140.dll` or `MSVCP140.dll` is missing, run `vc_redist.x64.exe` in
`C:\Program Files\Fors Torrent\bin`. It is Microsoft's own installer for those files.

The installer does not add the `torrent` command to your path. To use it in the PowerShell window
that is open:

```powershell
$env:Path += ";C:\Program Files\Fors Torrent\bin"
```

To have it in every new window, search for "environment variables" in the Start menu and add
`C:\Program Files\Fors Torrent\bin` to the `Path` of your user.

## Linux

Install the package from the folder that you downloaded it to:

```sh
sudo apt install ./torrent-*-Linux-x86_64.deb
```

This adds Fors Torrent to the app menu, and the `torrent` and `torrent-desktop` commands.

## Check the file

Each release has a `SHA256SUMS.txt` file. Compare its line for your file with what your computer
calculates:

| System | Command |
| --- | --- |
| macOS | `shasum -a 256 torrent-*.dmg` |
| Windows (PowerShell) | `Get-FileHash torrent-*.exe` |
| Linux | `sha256sum torrent-*.deb` |

This shows that the download is complete and matches the release. It does not replace a signature.

## Update

The desktop app [tells you](desktop-app.md#new-versions) when a new version is out. The command line
does not.

Quit Fors Torrent, or run `torrent service stop` if you only use the command line. Then install the
new version over the old one. Your torrents and settings stay.

## Uninstall

First turn off "Start when I log in, without the window" in the settings, if you use it. Then quit
Fors Torrent, or run `torrent service stop`.

| System | How |
| --- | --- |
| macOS | Move Fors Torrent from Applications to the Trash, and run `sudo rm /usr/local/bin/torrent` if you made the link. |
| Windows | Remove Fors Torrent in Settings > Apps. |
| Linux | `sudo apt remove torrent` |

This keeps your downloads, the list of torrents and the settings. To remove the list and the
settings as well, delete [what the app stored](troubleshooting.md#where-things-are).
