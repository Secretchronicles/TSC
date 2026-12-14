#!/usr/bin/env bash
# Verify the bundled CEGUI configure command and the MSVC static link list.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d "${TMPDIR:?Set TMPDIR to the workspace scratch directory}/tsc-cegui-toolchain.XXXXXX")"
scratch="$(cd "$scratch" && pwd -P)"
trap 'rm -rf "$scratch"' EXIT

mkdir -p "$scratch/modules" "$scratch/include/GL" "$scratch/tool chain"
touch "$scratch/include/GL/glew.h" "$scratch/tool chain/example.cmake"
cat > "$scratch/modules/FindGLEW.cmake" <<'CMAKE'
add_library(GLEW::GLEW STATIC IMPORTED)
set_target_properties(GLEW::GLEW PROPERTIES
  IMPORTED_LOCATION "${CMAKE_SOURCE_DIR}/glew.lib"
  INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/include")
CMAKE
printf '%s\n' 'add_library(Freetype::Freetype INTERFACE IMPORTED)' > "$scratch/modules/FindFreetype.cmake"
printf '%s\n' 'set(EXPAT_LIBRARIES "expat")' > "$scratch/modules/FindEXPAT.cmake"
printf '%s\n' 'set(GLM_HEADER "${CMAKE_SOURCE_DIR}/include")' > "$scratch/modules/FindGLM.cmake"
cat > "$scratch/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.15)
project(CEGUIToolchainProbe LANGUAGES C CXX)
include(ExternalProject)
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/modules")
set(TSC_SOURCE_DIR "${CMAKE_SOURCE_DIR}")
set(TSC_BINARY_DIR "${CMAKE_BINARY_DIR}")
set(MSVC TRUE)
include("${TSC_MODULE_DIR}/ProvideCEGUI.cmake")
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/links-$<CONFIG>.txt"
  CONTENT "${CEGUI_LIBRARIES}")
CMAKE

for config in Debug Release; do
    cmake -S "$scratch" -B "$scratch/$config" \
        "-DTSC_MODULE_DIR=$root/tsc/cmake/modules" \
        "-DCMAKE_TOOLCHAIN_FILE=tool chain/example.cmake" \
        "-DCMAKE_BUILD_TYPE=$config" \
        -DVCPKG_TARGET_TRIPLET=x64-windows -DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON \
        > "$scratch/$config.log" 2>&1 || { cat "$scratch/$config.log"; exit 1; }
    command_file="$scratch/$config/cegui-prefix/tmp/cegui-cfgcmd.txt"
    grep -Fq -- "-DCMAKE_TOOLCHAIN_FILE:FILEPATH=$scratch/tool chain/example.cmake" "$command_file"
    grep -Fq -- '-DVCPKG_TARGET_TRIPLET=x64-windows' "$command_file"
    grep -Fq -- '-DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig:BOOL=ON' "$command_file"
    grep -Fq 'winmm' "$scratch/$config/links-$config.txt"
done
grep -Fq 'DbgHelp' "$scratch/Debug/links-Debug.txt"
if grep -Fq 'DbgHelp' "$scratch/Release/links-Release.txt"; then
    echo "Release unexpectedly links DbgHelp." >&2
    exit 1
fi
echo "Bundled CEGUI inherits the toolchain and selects the MSVC SDK libraries by configuration."
