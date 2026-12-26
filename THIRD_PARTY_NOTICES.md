# Third-party notices

This software uses the following components, each under its own license.

| Component | License | Source |
| --- | --- | --- |
| Qt 6 (Core, Gui, Network, Widgets and the platform plugins they load) | LGPL-3.0-only | https://download.qt.io/official_releases/qt/ |
| libtorrent (Arvid Norberg) | BSD-3-Clause and others listed in its COPYING file | https://github.com/arvidn/libtorrent |
| Boost | BSL-1.0 | https://www.boost.org |
| OpenSSL | Apache-2.0 | https://www.openssl.org |
| SQLite | Public domain | https://www.sqlite.org |
| CLI11 | BSD-3-Clause | https://github.com/CLIUtils/CLI11 |
| Microsoft Visual C++ runtime (Windows only) | Microsoft Visual Studio license terms, distributable code | https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist |
| Catch2 (tests only, not distributed) | BSL-1.0 | https://github.com/catchorg/Catch2 |

## Qt

Qt is linked dynamically. You may replace the Qt libraries shipped with the
application with your own compatible build, and you may reverse engineer the
application to debug such changes. Packages use unmodified Qt libraries. Their
source code is available from the address above, under the same version number
that the application's About window shows.

The license texts for distributed components are in the `licenses` folder of
each package.
