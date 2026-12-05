#!/bin/bash
set -euo pipefail

repo_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
game_dir="$repo_dir/tsc/tsc"

if [[ ! -x "$game_dir/bin/tsc" ]]; then
    printf 'TSC is not installed. Build it with %s/build-mac.sh first.\n' "$repo_dir" >&2
    exit 1
fi

cd "$game_dir"
exec ./bin/tsc "$@"
