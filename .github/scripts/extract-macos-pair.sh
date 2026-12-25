#!/bin/bash
# Recover the same TSC.app bundles the native jobs normally supply in ZIPs.
set -euo pipefail
version="${1:?version required}"
for arch in arm64 x86_64; do
    dmg="TSC-$version-macos15-$arch.dmg"
    if [[ "$(shasum -a 256 "$dmg")" != "$(cat "$dmg.sha256sum")" ]]; then
        echo "::error::SHA256 verification failed for $dmg." >&2
        exit 1
    fi
done

extract_app() (
    mount="$(mktemp -d "${TMPDIR:-.}/tsc-mount.XXXXXX")"
    hdiutil attach -readonly -nobrowse -mountpoint "$mount" "$1"
    trap 'hdiutil detach "$mount" && rmdir "$mount"' EXIT
    mkdir "$2"
    ditto "$mount/TSC.app" "$2/TSC.app"
)
extract_app "TSC-$version-macos15-arm64.dmg" universal
extract_app "TSC-$version-macos15-x86_64.dmg" intel
