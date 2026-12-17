#!/usr/bin/env bash
# Stage the selected build afresh without compiling or changing the playable copy.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
source "$root/scripts/mac-architecture.sh"
choose_mac_architecture Package "$@"
select_mac_build
export TMPDIR="${TSC_MAC_TMPDIR:-${TMPDIR:-$build/tmp}}"
mkdir -p "$TMPDIR"
stage="$(mktemp -d "$TMPDIR/tsc-mac-install.XXXXXX")"
trap 'rm -rf -- "$stage"' EXIT
"${cmake_bin:-cmake}" --install "$build" --prefix "$stage"
bash "$root/.github/scripts/package-macos.sh" "$stage" "$build" "$output"
