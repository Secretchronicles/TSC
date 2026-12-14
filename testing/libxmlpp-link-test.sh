#!/bin/bash
# Test native CMake discovery with real headers and a deliberately invalid library.
# Pass the libxml++ ABI (2.6 or 3.0) followed by any CMake toolchain or prefix options.
set -euo pipefail

abi="${1:?Usage: libxmlpp-link-test.sh ABI [CMake options]}"
shift
abi_key="${abi//./_}"
root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d "${TMPDIR:?Set TMPDIR to the workspace scratch directory}/tsc-xmlpp.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT

module_path="$root/tsc/cmake/modules"
source_path="$scratch"
if command -v cygpath >/dev/null 2>&1; then
    module_path="$(cygpath -am "$module_path")"
    source_path="$(cygpath -am "$source_path")"
fi

cat > "$scratch/CMakeLists.txt" <<CMAKE
cmake_minimum_required(VERSION 3.10)
project(TestLibXmlPP LANGUAGES CXX)
find_package(LibXmlPP $abi REQUIRED)
file(WRITE "\${CMAKE_BINARY_DIR}/includes.txt" "")
foreach(directory IN LISTS LibXmlPP_INCLUDE_DIRS)
  file(APPEND "\${CMAKE_BINARY_DIR}/includes.txt" " -I\"\${directory}\"")
endforeach()
CMAKE

configure() {
    cmake -S "$source_path" -B "$source_path/build" \
        "-DCMAKE_MODULE_PATH=$module_path" -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON "$@"
}

configure "$@" > "$scratch/good.log" 2>&1 || { cat "$scratch/good.log"; exit 1; }
grep -q 'LibXmlPP_LINKS - Success' "$scratch/good.log"

# Reuse the same configuration to ensure the previous link result is invalidated.
printf 'not a library\n' > "$scratch/invalid.a"
if configure "$@" "-DLibXmlPP_${abi_key}_LIBRARY=$source_path/invalid.a" > "$scratch/bad.log" 2>&1; then
    cat "$scratch/bad.log"
    exit 1
fi
grep -q 'LibXmlPP_LINKS - Failed' "$scratch/bad.log" || { cat "$scratch/bad.log"; exit 1; }
echo "libxml++ $abi discovery links a valid library and rejects an invalid archive."

if command -v pkg-config >/dev/null 2>&1 || command -v pkgconf >/dev/null 2>&1; then
    # Supply the known-good headers but point the metadata at an invalid archive.
    mkdir "$scratch/metadata"
    cp "$scratch/invalid.a" "$scratch/libtsc_invalid_xmlpp.a"
    cat > "$scratch/metadata/libxml++-$abi.pc" <<PC
Name: libxml++ test
Description: Fixture with invalid linked library
Version: $abi.1
Libs: -L"$source_path" -ltsc_invalid_xmlpp
Cflags: $(cat "$scratch/build/includes.txt")
PC
    PKG_CONFIG_PATH="$source_path/metadata" cmake -S "$source_path" -B "$source_path/pkg-build" \
        "-DCMAKE_MODULE_PATH=$module_path" -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=OFF "$@" \
        > "$scratch/pkg.log" 2>&1 || { cat "$scratch/pkg.log"; exit 1; }
    grep -q 'LibXmlPP_PKG_LINKS - Failed' "$scratch/pkg.log" || { cat "$scratch/pkg.log"; exit 1; }
    grep -q 'LibXmlPP_LINKS - Success' "$scratch/pkg.log" || { cat "$scratch/pkg.log"; exit 1; }
    echo "libxml++ $abi discovery falls back after rejecting invalid pkg-config metadata."
fi
