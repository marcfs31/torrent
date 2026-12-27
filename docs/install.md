# Install Fors Torrent

Download the file for your computer from the
[releases page](https://github.com/marcfs31/torrent/releases).
The [license](../LICENSE) allows personal use.

| System | Needs | File ends in |
| --- | --- | --- |
| Mac with Apple silicon | macOS 14.4 or later | `Darwin-arm64.dmg` |
| Mac with an Intel processor | macOS 14.4 or later | `Darwin-x86_64.dmg` |
| Windows | 64-bit Windows 10 version 1809 or later | `Windows-AMD64.exe` |
| Ubuntu, Debian and similar | Ubuntu 22.04, Debian 12 or later | `Linux-x86_64.deb` |
| Fedora, openSUSE and similar | A version from 2023 or later | `Linux-x86_64.rpm` |
| Other Linux desktops | A version from 2023 or later | `Linux-x86_64.AppImage` |

On Linux you need a 64-bit Intel or AMD processor.

To use only the command line, for example on a server, there is a [smaller
download](#only-the-command-line).

The installers are not signed, so macOS and Windows cannot tell who made them and warn you.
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
sudo ln -sf "/Applications/Fors Torrent.app/Contents/Helpers/torrent" /usr/local/bin/torrent
```

## Windows

1. Open the installer. If a blue window says "Windows protected your PC", click More info, then
   Run anyway.
2. Follow the installer. Fors Torrent is then in the Start menu.

If Smart App Control is on, Windows 11 blocks unsigned apps and has [no exception for a single
app](https://support.microsoft.com/windows/smart-app-control-faq-285ea03d-fa88-4d56-882e-6698afdb7003).
Turning it off lowers the protection of the whole computer. The safer choice is to leave it on and
use Fors Torrent on another computer.

The installer does not add the `torrent` command to your path. To use it in the PowerShell window
that is open:

```powershell
$env:Path += ";C:\Program Files\Fors Torrent\bin"
```

To have it in every new window, search for "environment variables" in the Start menu and add
`C:\Program Files\Fors Torrent\bin` to the `Path` of your user.

## Linux

Install the package from the folder that you downloaded it to:

| System | Command |
| --- | --- |
| Ubuntu, Debian | `sudo apt install ./torrent-*-Linux-x86_64.deb` |
| Fedora | `sudo dnf install ./torrent-*-Linux-x86_64.rpm` |
| openSUSE | `sudo zypper install --allow-unsigned-rpm ./torrent-*-Linux-x86_64.rpm` |

This adds Fors Torrent to the app menu, and the `torrent` and `torrent-desktop` commands.

### AppImage

The AppImage is one file that you run without installing it:

```sh
chmod +x torrent-*-Linux-x86_64.AppImage
./torrent-*-Linux-x86_64.AppImage
```

If it says that it found no `fusermount`, install the package `fuse3` of your system.

It does not add itself to the app menu, and the browser does not open magnet links with it. It has no
`torrent` command either, but [the command line on its own](#only-the-command-line) manages the same
downloads. Use the same version of both.

## Only the command line

This has the `torrent` command and the background service, without the desktop app. It works on
computers without a screen, and you do not need administrator rights.

| System | File |
| --- | --- |
| Linux, 64-bit Intel or AMD, glibc 2.34 or later | `torrent-cli-*-Linux-x86_64.tar.gz` |
| Mac with Apple silicon | `torrent-cli-*-Darwin-arm64.tar.gz` |
| Mac with an Intel processor | `torrent-cli-*-Darwin-x86_64.tar.gz` |
| Windows | `torrent-cli-*-Windows-AMD64.zip` |

On Linux and macOS, unpack it and put it on your path. This keeps it in a folder called
`.fors-torrent` in your home folder:

```sh
mkdir -p ~/.fors-torrent
tar -xzf torrent-cli-*.tar.gz -C ~/.fors-torrent --strip-components 1
export PATH="$HOME/.fors-torrent/bin:$PATH"
torrent --version
```

Add the `export` line to `~/.bashrc`, or to `~/.zshrc` on macOS, to have the command in every new
terminal. Keep the unpacked files together, because `torrent` needs the others.

On Linux, web links to `.torrent` files need OpenSSL 3 and the package `ca-certificates`. Most systems
have both.

On macOS, download the file with `curl -LO` and its address on the releases page. Files from a
browser get a mark that makes macOS block programs that are not signed.

On Windows, unpack the `.zip` file and add its `bin` folder to your path, as [above](#windows).

After a restart of the computer, your torrents continue when you next run a `torrent` command.

## Check the file

Each release has a `SHA256SUMS.txt` file. Compare its line for your file with what your computer
calculates:

| System | Command |
| --- | --- |
| macOS | `shasum -a 256 torrent-*.dmg` |
| Windows (PowerShell) | `Get-FileHash torrent-*.exe` |
| Linux | `sha256sum torrent-*` |

This shows that the download is complete and matches the release. It does not replace a signature.

## Update

The desktop app [tells you](desktop-app.md#new-versions) when a new version is out. The command line
does not.

Quit Fors Torrent, or run `torrent service stop` if you only use the command line. Then install the
new version over the old one. Replace an AppImage with the new file. For the command line on its own,
delete its folder and unpack the new version. Your torrents and settings stay.

## Uninstall

First turn off "Start when I log in, without the window" in the settings, if you use it. Then quit
Fors Torrent, or run `torrent service stop`.

| System | How |
| --- | --- |
| macOS | Move Fors Torrent from Applications to the Trash, and run `sudo rm /usr/local/bin/torrent` if you made the link. |
| Windows | Remove Fors Torrent in Settings > Apps. |
| Ubuntu, Debian | `sudo apt remove torrent` |
| Fedora | `sudo dnf remove torrent` |
| openSUSE | `sudo zypper remove torrent` |
| AppImage, or only the command line | Delete the file or folder. |

This keeps your downloads, the list of torrents and the settings. To remove the list and the
settings as well, delete [what the app stored](troubleshooting.md#where-things-are).
