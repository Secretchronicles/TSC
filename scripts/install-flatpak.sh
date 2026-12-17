#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ ! -s tsc/build/TSC.flatpak ]]; then
    echo 'Build the bundle first with ./build.sh build-flatpak.' >&2
    exit 1
fi
exec flatpak install --user --bundle tsc/build/TSC.flatpak
