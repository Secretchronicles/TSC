#!/bin/bash
# Attach each package with its two checksum manifests to an existing release.
set -euo pipefail

tag="${RELEASE_TAG:?release tag is required}"
uploaded=0
for package in "$@"; do
    [ -f "$package" ] || continue
    md5_file="$package.md5sum"
    sha256_file="$package.sha256sum"
    test -s "$md5_file"
    test -s "$sha256_file"

    if [[ "$package" == *.dmg ]]; then
        (
            cd "${package%/*}"
            name="${package##*/}"
            if [[ "$(md5 -q "$name")  $name" != "$(cat "$name.md5sum")" ]]; then
                echo "::error::MD5 verification failed for $name."
                exit 1
            fi
            shasum -a 256 -c "$name.sha256sum"
        )
    fi

    gh release upload --clobber -- "$tag" "$package" "$md5_file" "$sha256_file"
    uploaded=1
done

if [ "$uploaded" -eq 0 ]; then
    echo "::error::No release packages were found."
    exit 1
fi
