#!/usr/bin/env bash
# Stage the selected build afresh without compiling or changing the playable copy.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
source "$root/scripts/mac-architecture.sh"
choose_mac_architecture Package "$@"
arch="$TSC_MAC_ARCH"
[[ "$arch" != amd64 ]] || arch=x86_64
output="$root/tsc/build"
build="$output"
if [[ "$arch" == x86_64 && "$(/usr/sbin/sysctl -n hw.optional.arm64 2>/dev/null || true)" == 1 ]]; then
    build="$output/x86_64"
fi
if [[ ! -x "$build/tsc" || ! -f "$build/cmake_install.cmake" ]]; then
    echo "Build TSC first with ./build.sh build-mac --arch $arch" >&2
    exit 1
fi
lipo "$build/tsc" -verify_arch "$arch"
export TMPDIR="${TSC_MAC_TMPDIR:-${TMPDIR:-$build/tmp}}"
mkdir -p "$TMPDIR"
stage="$(mktemp -d "$TMPDIR/tsc-mac-install.XXXXXX")"
trap 'rm -rf -- "$stage"' EXIT
cmake_bin="$(sed -n 's/^CMAKE_COMMAND:INTERNAL=//p' "$build/CMakeCache.txt")"
"${cmake_bin:-cmake}" --install "$build" --prefix "$stage"
bash "$root/.github/scripts/package-macos.sh" "$stage" "$build" "$output"
