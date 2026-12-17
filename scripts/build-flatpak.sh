#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/.."
flatpak-builder --install --force-clean build org.secretchronicles.TSC.json
