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
grep -qF 'msystem: MINGW32' <<< "$win32"
grep -qF -- '-DUSE_LIBXMLPP3=ON' "$workflow"
# Check the game build itself, not just the standalone finder probe.
grep -A12 'name: Build TSC' "$workflow" |
    grep -qF -- '-DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON'
grep -qF 'bash testing/libxmlpp-link-test.sh 3.0 -G Ninja' "$workflow"
grep -qF 'install-win32-dependencies.sh' "$workflow"
grep -qF 'libxml++ libxml2 glibmm' "$root/.github/scripts/install-win32-dependencies.sh"
if grep -qF 'MINGW32_MIRROR' "$workflow" "$root/.github/workflows/release-all-missing.yml"; then
    echo "Win32 builds must be selectable without a custom mirror." >&2
    exit 1
fi

if grep -qF 'mingw-w64-ucrt-x86_64-libxml++2.6' "$workflow"; then
    echo "Windows workflow still references the delisted UCRT64 libxml++ 2.6 package." >&2
    exit 1
fi

grep -qF 'libxml++-3.0' "$install"
grep -qF -- '-DUSE_LIBXMLPP3=ON' "$install"
echo "UCRT64 and archived MinGW32 use the libxml++ 3.0 ABI."
