#!/bin/bash
# Exercise the package smoke-test entry point on a build that supports TSC_DATA_DIR.
set -euo pipefail

tsc="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d "${TMPDIR:?Set TMPDIR to the workspace scratch directory}/tsc-gui-paths.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT

cp -R "$root/tsc/data/gui" "$scratch/gui"
export TSC_DATA_DIR="$scratch"
"$tsc" --print-paths > "$scratch/complete.log" 2>&1 || { cat "$scratch/complete.log"; exit 1; }
grep -q 'The game data is in place.' "$scratch/complete.log"

rm "$scratch/gui/layouts/menu/savegame.layout" "$scratch/gui/fonts/Ubuntu-R.ttf"
: > "$scratch/gui/layouts/menu/tab_audio.layout"
rm "$scratch/gui/layouts/menu/tab_video.layout"
mkdir "$scratch/gui/layouts/menu/tab_video.layout"
if "$tsc" --print-paths > "$scratch/incomplete.log" 2>&1; then
    cat "$scratch/incomplete.log"
    exit 1
fi

for missing in savegame.layout tab_audio.layout tab_video.layout Ubuntu-R.ttf; do
    grep -F 'Error: required GUI resource is missing, empty, or unreadable:' "$scratch/incomplete.log" |
        grep -F "$missing"
done
