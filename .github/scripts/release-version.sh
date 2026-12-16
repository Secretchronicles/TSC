#!/usr/bin/env bash
# Resolve a package version before passing it to CMake, filenames or job outputs.
set -euo pipefail
version="${1:-}"
if [[ -z "$version" ]]; then
    version="$(bash .github/scripts/changelog-version.sh)" || exit 1
else
    version="${version#v}"
fi
if [[ ! "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.]+)?$ ]]; then
    echo "Invalid TSC release version: $version" >&2
    exit 2
fi
printf '%s\n' "$version"
