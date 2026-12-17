#!/usr/bin/env bash
# Only local build actions call this. Resolve the checkout from this script.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ ! -f tsc/CMakeLists.txt || -L tsc || -L tsc/build ]]; then
    echo 'Refusing to clean a missing source tree or linked build directory.' >&2
    exit 1
fi
echo "Creating a clean build in $PWD/tsc/build"
rm -rf -- tsc/build
mkdir tsc/build
