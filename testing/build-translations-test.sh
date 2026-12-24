#!/usr/bin/env bash
# Run from outside a relocated checkout. Stub only the Mac CPU checks.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d "${TMPDIR:?}/tsc-launch.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
cd "$scratch"
repo="$scratch/TSC local"
mkdir -p "$repo/scripts" "$repo/tsc/build/x86_64" "$repo/tsc/data"
cp "$root/build.sh" "$repo/"
cp "$root"/scripts/{mac-architecture,run-tsc}.sh "$repo/scripts/"
sed -e 's|/usr/bin/lipo|true|' -e 's|exec /usr/bin/arch "-$target"|exec|' \
    "$root/scripts/run-mac-tsc.sh" > "$repo/scripts/run-mac-tsc.sh"
export TSC_DATA_DIR=stale TSC_TRANSLATION_DIR=stale
for build in "$repo/tsc/build" "$repo/tsc/build/x86_64"; do
    cat > "$build/tsc" <<'SH'
#!/bin/bash
set -eu
test "$TSC_DATA_DIR" -ef "$expected_data"
test "$TSC_TRANSLATION_DIR" -ef "$expected_build/translations"
test "$PWD" -ef "$expected_build"
SH
    mkdir "$build/translations"
    chmod +x "$build/tsc"
done
export expected_data="$repo/tsc/data" expected_build="$repo/tsc/build"
bash "$repo/build.sh" run-tsc
bash "$repo/build.sh" run-mac-tsc --arch arm64
expected_build="$repo/tsc/build/x86_64" bash "$repo/build.sh" run-mac-tsc --arch amd64
