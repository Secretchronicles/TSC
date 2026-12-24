#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
game_dir="$PWD/tsc/build"
export TSC_TRANSLATION_DIR="$game_dir/translations"
export TSC_DATA_DIR="$PWD/tsc/data"
case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) executable=tsc.exe ;;
    *) executable=tsc ;;
esac
if [[ ! -x "$game_dir/$executable" ]]; then
    echo 'Build the local game first with ./build.sh build-tsc.' >&2
    exit 1
fi
cd "$game_dir"
exec "./$executable" "$@"
