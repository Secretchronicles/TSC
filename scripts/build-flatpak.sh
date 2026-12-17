#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/clean-build.sh
flatpak-builder --user --force-clean --disable-rofiles-fuse \
    --repo=tsc/build/repo tsc/build/app org.secretchronicles.TSC.json
echo 'Run ./build.sh run-flatpak or ./build.sh package-flatpak.'
