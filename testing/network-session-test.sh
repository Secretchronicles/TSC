#!/usr/bin/env bash
set -euo pipefail

src="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
scratch="$(mktemp -d "${TMPDIR:?Set TMPDIR to the workspace scratch directory}/tsc-network.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
mkdir "$scratch/identities"
cat > "$scratch/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.16)
project(tsc_network_test LANGUAGES CXX)
find_package(OpenSSL 1.1.1 REQUIRED)
find_package(Boost CONFIG REQUIRED)
find_package(Threads REQUIRED)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/config.hpp" "#define ENABLE_NLS 0\n")
add_executable(network-test
  "${TSC_SOURCE}/testing/network-session-test.cpp"
  "${TSC_SOURCE}/tsc/src/network/session.cpp")
target_compile_features(network-test PRIVATE cxx_std_17)
target_include_directories(network-test PRIVATE "${TSC_SOURCE}/tsc/src/network" "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(network-test PRIVATE Boost::boost OpenSSL::SSL OpenSSL::Crypto Threads::Threads)
if(WIN32)
  target_link_libraries(network-test PRIVATE ws2_32 mswsock)
endif()
CMAKE
cmake -S "$scratch" -B "$scratch/build" "-DTSC_SOURCE=$src" "$@"
cmake --build "$scratch/build"
"$scratch/build/network-test" "$scratch/identities"
