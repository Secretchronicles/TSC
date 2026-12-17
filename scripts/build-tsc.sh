#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
git submodule update --init
bash scripts/clean-build.sh
TSC_TEST_OUT="$PWD/tsc/build/tests" bash tsc/testing/run-tests.sh
cmake -S tsc -B tsc/build -DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX="$PWD/tsc/build/stage"
cmake --build tsc/build --parallel "$(nproc)"
cmake --install tsc/build
echo "You can now run TSC with ./build.sh run-tsc"
