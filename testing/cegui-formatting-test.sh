#!/usr/bin/env bash
# Run after configuring CEGUI, with its generated headers on the include path.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
include="${1:-$root/tsc/build/cegui-install/include/cegui-0}"
scratch="$(mktemp -d "${TMPDIR:?Set TMPDIR}/tsc-formatting.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
headers=cegui/include/CEGUI/falagard
mkdir -p "$scratch/$headers"
cp "$root/cegui/$headers/FormattingSetting.h" "$scratch/$headers/"
patch -d "$scratch" -f -p1 < "$root/cegui-formatting.patch"
"${CXX:-c++}" -std=c++17 -O2 -DCEGUI_STATIC -I"$scratch/cegui/include" -I"$include" \
    -c "$root/cegui/cegui/src/falagard/FormattingSetting.cpp" -o "$scratch/writers.o"
nm -g "$scratch/writers.o" | c++filt > "$scratch/symbols"
for direction in Vertical Horizontal VerticalText HorizontalText; do
    for part in Tag Attributes; do
        grep -F " T CEGUI::FormattingSetting<CEGUI::${direction}Formatting>::writeXML${part}ToStream(" "$scratch/symbols"
    done
done
