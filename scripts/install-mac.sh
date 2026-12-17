#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
source "$root/scripts/mac-architecture.sh"
choose_mac_architecture Install "$@"
select_mac_build
exec "${cmake_bin:-cmake}" --install "$build" --prefix "$build/stage"
