#!/usr/bin/env bash
set -euo pipefail
cd tsc/build
unset TSC_DATA_DIR
cmake -S .. -B . -G Ninja -DUSE_LIBXMLPP3=ON \
    -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON -DCMAKE_BUILD_TYPE="${1:-Release}" \
    -DCMAKE_INSTALL_PREFIX="$PWD/stage"
cmake --build . --parallel "$(nproc)"
cmake --install .
