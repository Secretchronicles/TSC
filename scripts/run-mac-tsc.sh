#!/bin/bash
set -euo pipefail

repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$repo_dir/scripts/mac-architecture.sh"
choose_mac_architecture Run "$@"
shift "$arch_args"

game_dir="$repo_dir/tsc/build"
case "$TSC_MAC_ARCH" in
    amd64|x86_64)
        target=x86_64
        if [[ -d "$repo_dir/tsc/build/x86_64" ]]; then
            game_dir="$repo_dir/tsc/build/x86_64"
        fi
        ;;
    arm64) target=arm64 ;;
    *) echo "Choose amd64 or arm64 to run TSC." >&2; exit 1 ;;
esac

if [[ ! -x "$game_dir/tsc" ]] || ! /usr/bin/lipo "$game_dir/tsc" -verify_arch "$target"; then
    echo "Missing $target game. Build it with ./build.sh build-mac --arch $target first." >&2
    exit 1
fi

export TSC_DATA_DIR="$repo_dir/tsc/data"
export TSC_TRANSLATION_DIR="$game_dir/translations"
cd "$game_dir"
exec /usr/bin/arch "-$target" ./tsc "$@"
