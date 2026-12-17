#!/usr/bin/env bash
# Verify the bundled CEGUI configure command and the MSVC static link list.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d "${TMPDIR:?Set TMPDIR to the workspace scratch directory}/tsc-cegui-toolchain.XXXXXX")"
scratch="$(cd "$scratch" && pwd -P)"
trap 'rm -rf "$scratch"' EXIT

# Apply the same patch as the bundled build to a disposable source subset.
mkdir -p "$scratch/cmake"
cp "$root/cegui/CMakeLists.txt" "$scratch/"
cp "$root/cegui/cmake/"{CEGUIFindHelpers,CEGUIMacros}.cmake "$scratch/cmake/"
patch -d "$scratch" -f -p1 < "$root/cegui-cmake-policy.patch"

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
include(cmake/CEGUIMacros.cmake)
file(WRITE "${CMAKE_BINARY_DIR}/probe.cpp" "void probe() {}")
foreach(lib base base_Static internal internal_Static)
  add_library(${lib} STATIC "${CMAKE_BINARY_DIR}/probe.cpp")
endforeach()
cegui_target_link_libraries(base internal winmm debug DbgHelp)

# vcpkg's FreeType wrapper supplies the plural include variable only.
set(FREETYPE_INCLUDE_DIRS "${CMAKE_BINARY_DIR}/FreeType headers")
file(WRITE "${FREETYPE_INCLUDE_DIRS}/ft2build.h" "#define TSC_FREETYPE_PROBE 1\n")
file(WRITE "${CMAKE_BINARY_DIR}/font.cpp" [=[
#include <ft2build.h>
#ifndef TSC_FREETYPE_PROBE
#error CEGUI picked up a system header instead of the selected FreeType
#endif
]=])
foreach(lib font font_Static)
  add_library(${lib} STATIC "${CMAKE_BINARY_DIR}/font.cpp")
endforeach()
cegui_add_dependency(font FREETYPE)
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/static-$<CONFIG>.txt"
  CONTENT "$<TARGET_GENEX_EVAL:base_Static,$<TARGET_PROPERTY:base_Static,LINK_LIBRARIES>>")

list(PREPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/modules")
set(TSC_SOURCE_DIR "${CMAKE_SOURCE_DIR}")
set(TSC_BINARY_DIR "${CMAKE_BINARY_DIR}")
set(MSVC TRUE)
include("${TSC_MODULE_DIR}/ProvideCEGUI.cmake")
get_target_property(patch_commands cegui _EP_PATCH_COMMAND)
if(NOT "${TSC_SOURCE_DIR}/../cegui-formatting.patch" IN_LIST patch_commands)
  message(FATAL_ERROR "The CEGUI build skips the formatting writer patch")
endif()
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
    grep -Fq 'internal_Static;winmm' "$scratch/$config/static-$config.txt"
    cmake --build "$scratch/$config" --config "$config" --target font font_Static
    command_file="$scratch/$config/cegui-prefix/tmp/cegui-cfgcmd.txt"
    grep -Fq -- "-DCMAKE_TOOLCHAIN_FILE:FILEPATH=$scratch/tool chain/example.cmake" "$command_file"
    grep -Fq -- '-DVCPKG_TARGET_TRIPLET=x64-windows' "$command_file"
    grep -Fq -- '-DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig:BOOL=ON' "$command_file"
    grep -Fq 'winmm' "$scratch/$config/links-$config.txt"
done
grep -Fq 'DbgHelp' "$scratch/Debug/static-Debug.txt"
if grep -Fq 'DbgHelp' "$scratch/Release/static-Release.txt"; then exit 1; fi
grep -Fq 'DbgHelp' "$scratch/Debug/links-Debug.txt"
if grep -Fq 'DbgHelp' "$scratch/Release/links-Release.txt"; then
    echo "Release unexpectedly links DbgHelp." >&2
    exit 1
fi
echo "Bundled CEGUI inherits the toolchain and selects the MSVC SDK libraries by configuration."
