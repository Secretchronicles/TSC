#!/bin/bash
# Keep the CMake ABI selection in sync with the libxml++ packages on Windows.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
workflow="$root/.github/workflows/Windows.yml"
install="$root/INSTALL.md"

matrix_entry() {
    awk -v name="$1" '
        /^          - name:/ { selected = ($3 == name) }
        selected { print }
    ' "$workflow"
}

win64="$(matrix_entry win64)"
win32="$(matrix_entry win32)"
grep -qF 'mingw-w64-ucrt-x86_64-libxml++' <<< "$win64"
grep -qF 'use_libxmlpp3: "ON"' <<< "$win64"
grep -qF 'use_libxmlpp3: "OFF"' <<< "$win32"
grep -qF 'mingw-w64-i686-libxml++2.6' "$workflow"
grep -qF 'matrix.use_libxmlpp3' "$workflow"

if grep -qF 'mingw-w64-ucrt-x86_64-libxml++2.6' "$workflow"; then
    echo "Windows workflow still references the delisted UCRT64 libxml++ 2.6 package." >&2
    exit 1
fi

grep -qF 'libxml++-3.0' "$install"
grep -qF -- '-DUSE_LIBXMLPP3=ON' "$install"
echo "UCRT64 libxml++ 3.0, i686 mirror ABI, and developer instructions match."
