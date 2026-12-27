#!/bin/bash
# Signs the programs in a folder and everything they load: sign.sh <folder>
# The folder is an app, or the unpacked command line archive.
# TORRENT_SIGN_IDENTITY names the certificate. Without it, the signature only says that the files
# belong together and not who made them, which is enough for a build on your own Mac.
set -euo pipefail

folder=$1
identity=${TORRENT_SIGN_IDENTITY:--}
id=io.github.marcfs31.torrent

sign=(codesign --force --sign "$identity")
program=(--options runtime)
if [ "$identity" = - ]; then
    sign+=(--timestamp=none)
    # Without a certificate, macOS cannot tell that the Qt libraries have the same maker.
    program+=(--entitlements "$(dirname "$0")/unsigned-libraries.entitlements")
else
    sign+=(--timestamp)
fi

# From the inside out: a signature covers the signatures of what is inside.
find "$folder" -name '*.dylib' -type f -exec "${sign[@]}" {} +
find "$folder" -name '*.framework' -type d -prune -exec "${sign[@]}" {} +
for name in torrent torrent-service; do
    for place in Contents/Helpers bin; do
        if [ -f "$folder/$place/$name" ]; then
            "${sign[@]}" "${program[@]}" --identifier "$id.$name" "$folder/$place/$name"
        fi
    done
done
if [ -d "$folder/Contents/MacOS" ]; then
    "${sign[@]}" "${program[@]}" "$folder"
fi
