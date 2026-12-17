#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/.."
bash scripts/clean-build.sh
flatpak-builder --install --force-clean tsc/build org.secretchronicles.TSC.json
