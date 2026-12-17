#!/bin/bash

set -e
cd "$(dirname "$0")/.."

# Get latest git submodules
git submodule init
git submodule update

# Change to tsc directory
cd tsc

# The standalone tests (a C++ compiler is all they need, no SFML and no display)
./testing/run-tests.sh

# Delete old build files
rm -rf build
mkdir build
cd build

# Delete old game directory at that is at repos/Secretchronicles/TSC/tsc/tsc
rm -rf ../tsc

# Build TSC
cmake -DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX=../tsc ..
make -j$(nproc)

# Install TSC to $HOME/tsc
make install

# Changing back to TSC repo directory
cd ../..

echo "You can now run TSC with ./build.sh run-tsc"
