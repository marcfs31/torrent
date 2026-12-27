#!/bin/bash
# Has Apple check signed downloads, so that macOS opens them without a warning:
#   notarize.sh <disk image or command line archive>...
# Needs TORRENT_SIGN_IDENTITY, and an App Store Connect team key in APPLE_API_KEY (the text of the
# .p8 file), APPLE_API_KEY_ID and APPLE_API_ISSUER_ID.
set -euo pipefail

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
(umask 077 && printf '%s\n' "$APPLE_API_KEY" > "$work/key.p8")
account=(--key "$work/key.p8" --key-id "$APPLE_API_KEY_ID" --issuer "$APPLE_API_ISSUER_ID")

submit() {
    local answer id status
    # Prints its answer even when Apple turns the file down.
    answer=$(xcrun notarytool submit "$1" "${account[@]}" --wait --timeout 45m --output-format json) || true
    echo "$answer"
    status=$(plutil -extract status raw - <<< "$answer") || status=
    if [ "$status" != Accepted ]; then
        if id=$(plutil -extract id raw - <<< "$answer"); then
            xcrun notarytool log "$id" "${account[@]}" || true
        fi
        echo "Apple did not accept $1" >&2
        return 1
    fi
}

for file in "$@"; do
    case $file in
    *.dmg)
        codesign --force --sign "$TORRENT_SIGN_IDENTITY" --timestamp "$file"
        submit "$file"
        # Lets macOS see Apple's answer without a connection.
        xcrun stapler staple "$file"
        ;;
    *.tar.gz)
        # Apple does not take this kind of archive, and nothing can be attached to it. macOS asks
        # Apple about the programs when they first run.
        mkdir "$work/unpacked"
        tar -xzf "$file" -C "$work/unpacked"
        ditto -c -k "$work/unpacked" "$work/programs.zip"
        submit "$work/programs.zip"
        rm -rf "$work/unpacked" "$work/programs.zip"
        ;;
    *)
        echo "Cannot notarize $file" >&2
        exit 1
        ;;
    esac
done
