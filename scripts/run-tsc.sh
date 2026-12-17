#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) game_dir=stage; executable=tsc.exe ;;
    *) game_dir=tsc/tsc; executable=tsc ;;
esac
if [[ ! -x "$game_dir/bin/$executable" ]]; then
    echo 'Build the local game first with ./build.sh build-tsc.' >&2
    exit 1
fi
cd "$game_dir"
exec "./bin/$executable" "$@"
