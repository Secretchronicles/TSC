#!/usr/bin/env bash
# Exercise the MinGW configure checks even on hosts without a Windows SDK.
set -euo pipefail
cd "$(dirname "$0")/.."
scratch="$(mktemp -d "${TMPDIR:?}/tsc-msys2.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
root="$PWD"
cd "$scratch"
mkdir -p src/audio
cat > CMakeLists.txt <<'CMAKE'
cmake_minimum_required(VERSION 3.18)
project(probe CXX)
set(CMAKE_CXX_STANDARD 17)
set(MINGW TRUE)
set(TSC_SAPI_LIBRARY "Windows Kits/um/x86/SAPI.Lib")
add_executable(tsc src/audio/text_speech.cpp)
# Stand in for the toolchain COM library on non-Windows test hosts.
if(NOT WIN32)
  add_library(ole32 INTERFACE IMPORTED)
endif()
CMAKE
sed -n '/^elseif (WIN32)$/,/^elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")$/p' "$root/tsc/CMakeLists.txt" |
    sed '1d;$d' >> CMakeLists.txt
cat >> CMakeLists.txt <<'CMAKE'
get_target_property(libs tsc LINK_LIBRARIES)
get_source_file_property(defs src/audio/text_speech.cpp COMPILE_DEFINITIONS)
if(expect_speech)
  if(NOT libs STREQUAL "ole32" OR NOT defs STREQUAL "TSC_SPEECH_WINDOWS")
    message(FATAL_ERROR "Unexpected speech configuration: ${libs}, ${defs}")
  endif()
elseif(libs OR defs)
  message(FATAL_ERROR "Speech enabled with missing headers")
endif()
set(CMAKE_CXX_COMPILER "C:/tools/msys64/ucrt64/bin/c++.exe")
CMAKE
sed -n '/^  set(TSC_RUNTIME_PREFIXES /,/^  endif()/p' "$root/tsc/CMakeLists.txt" >> CMakeLists.txt
cat >> CMakeLists.txt <<'CMAKE'
if(NOT "C:/tools/msys64/ucrt64" IN_LIST TSC_RUNTIME_PREFIXES)
  message(FATAL_ERROR "UCRT64 missing from DLL prefixes")
endif()
CMAKE
cat > src/audio/text_speech.cpp <<'CPP'
#ifndef TSC_SPEECH_WINDOWS
#error Windows speech must be enabled in the probe
#endif
namespace TSC { struct TextSpeech { static bool Is_Available() { return true; } }; }
CPP
if [[ ${MSYSTEM:-} == UCRT64 ]]; then
    cp "$root"/tsc/src/audio/text_speech.{cpp,hpp} src/audio/
fi
cmake -S . -B available -Dexpect_speech=ON
echo '#error SAPI unavailable' > src/audio/text_speech.cpp
cmake -S . -B unavailable -Dexpect_speech=OFF
