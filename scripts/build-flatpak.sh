#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
bash scripts/clean-build.sh
flatpak-builder --user --force-clean --disable-rofiles-fuse \
    --repo=tsc/build/repo tsc/build/app org.secretchronicles.TSC.json
flatpak build-bundle tsc/build/repo tsc/build/TSC.flatpak org.secretchronicles.TSC
echo 'Built tsc/build/TSC.flatpak. Run ./build.sh install-flatpak to install it.'
