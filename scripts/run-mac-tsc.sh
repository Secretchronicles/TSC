#!/bin/bash
set -euo pipefail

repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$repo_dir/scripts/mac-architecture.sh"
choose_mac_architecture Run "$@"
shift "$arch_args"

game_dir="$repo_dir/tsc/tsc"
case "$TSC_MAC_ARCH" in
    amd64|x86_64)
        target=x86_64
        if [[ "$(/usr/sbin/sysctl -n hw.optional.arm64 2>/dev/null || true)" == 1 ]]; then
            game_dir="$repo_dir/tsc/build/x86_64/install"
        fi
        ;;
    arm64) target=arm64 ;;
    *) echo "Choose amd64 or arm64 to run TSC." >&2; exit 1 ;;
esac

if [[ ! -x "$game_dir/bin/tsc" ]] || ! /usr/bin/lipo "$game_dir/bin/tsc" -verify_arch "$target"; then
    echo "Missing $target game. Build it with ./build.sh build-mac --arch $target first." >&2
    exit 1
fi

cd "$game_dir"
exec /usr/bin/arch "-$target" ./bin/tsc "$@"
