#!/bin/bash
# Check the Windows executable and its data using only the archive and Windows.
set -euo pipefail

archive_dir="$(cd "$(dirname "$1")" && pwd)"
archive="$archive_dir/$(basename "$1")"
scratch="$(mktemp -d "$archive_dir/tsc-windows-smoke.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT

cd "$scratch"
cmake -E tar xf "$archive"

executables=()
while IFS= read -r -d '' executable; do
    executables+=("$executable")
done < <(find . -type f -name 'tsc.exe' -print0)

if [[ "${#executables[@]}" -ne 1 ]]; then
    echo "Expected exactly one tsc.exe in $archive" >&2
    exit 1
fi

if [[ "${TSC_WINDOWS_PACKAGE_ARCH:-}" == win32 ]]; then
    if ! objdump -f "${executables[0]}" | grep -q 'file format pei-i386$'; then
        echo "Expected a 32-bit Windows executable in $archive" >&2
        exit 1
    fi
fi

windows_dir="$(cygpath -u "${SYSTEMROOT:-${WINDIR:-C:/Windows}}")"
unset TSC_DATA_DIR
# DLLs beside tsc.exe remain discoverable. Keep MSYS2 and the build tree out
# of the DLL search path, and run from outside the unpacked application.
PATH="$windows_dir/System32:$windows_dir" "${executables[0]}" --print-paths
