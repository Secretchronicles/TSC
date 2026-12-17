#!/bin/bash
# Keep the CMake ABI selection in sync with the libxml++ packages on Windows.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
workflow="$root/.github/workflows/Windows.yml"
install="$root/INSTALL.md"

matrix_entry() {
    awk -v name="$1" '
        /^          - name:/ { selected = ($3 == name) }
        selected { print }
    ' "$workflow"
}

win64="$(matrix_entry win64)"
win32="$(matrix_entry win32)"
grep -qF 'mingw-w64-ucrt-x86_64-libxml++' <<< "$win64"
grep -qF 'msystem: MINGW32' <<< "$win32"
grep -qF -- '-DUSE_LIBXMLPP3=ON' "$workflow"
# Check the game build itself, not just the standalone finder probe.
grep -A12 'name: Build TSC' "$workflow" |
    grep -qF -- '-DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON'
grep -qF 'bash testing/libxmlpp-link-test.sh 3.0 -G Ninja' "$workflow"
grep -qF 'install-win32-dependencies.sh' "$workflow"
grep -qF 'libxml++ libxml2 glibmm' "$root/.github/scripts/install-win32-dependencies.sh"
if grep -qF 'MINGW32_MIRROR' "$workflow" "$root/.github/workflows/release-all-missing.yml"; then
    echo "Win32 builds must be selectable without a custom mirror." >&2
    exit 1
fi

if grep -qF 'mingw-w64-ucrt-x86_64-libxml++2.6' "$workflow"; then
    echo "Windows workflow still references the delisted UCRT64 libxml++ 2.6 package." >&2
    exit 1
fi

grep -qF 'libxml++-3.0' "$install"
grep -qF -- '-DUSE_LIBXMLPP3=ON' "$install"
echo "UCRT64 and archived MinGW32 use the libxml++ 3.0 ABI."

# Compile the actual setter with the Windows RPC macro and exercise the
# game's MSVC compatibility switch for both libxml++ ABIs.
scratch="$(mktemp -d "${TMPDIR:?}/tsc-msvc-xml.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
cd "$scratch"
cat > probe.cpp <<'CPP'
#define small char
#if EXPECT_COMPAT
#if !defined(_HAS_AUTO_PTR_ETC) || !_HAS_AUTO_PTR_ETC
#error Missing MSVC auto_ptr compatibility
#endif
#elif defined(_HAS_AUTO_PTR_ETC)
#error Unexpected compatibility override
#endif
struct Krush {
    bool m_start_small = false;
    float m_pos_x = 0, m_pos_y = 0;
    enum { STA_RUN, STA_WALK };
    void Set_Moving_State(int, bool) {}
    void Set_Pos(float, float) {}
CPP
sed -n '/void Set_Start_Small(/p' "$root/tsc/src/enemies/krush.hpp" >> probe.cpp
echo '};' >> probe.cpp
sed -n '/^void Krush::Set_Start_Small(/,/^}/p' "$root/tsc/src/enemies/krush.cpp" >> probe.cpp
cat > CMakeLists.txt <<'CMAKE'
cmake_minimum_required(VERSION 3.15)
project(WindowsHeaders LANGUAGES CXX)
add_library(tsc STATIC probe.cpp)
target_compile_features(tsc PRIVATE cxx_std_17)
target_compile_definitions(tsc PRIVATE EXPECT_COMPAT=${EXPECT_COMPAT})
set(MSVC ${SIMULATE_MSVC})
CMAKE
sed -n '/^if (MSVC AND NOT USE_LIBXMLPP3)/,/^endif()/p' "$root/tsc/CMakeLists.txt" >> CMakeLists.txt
for mode in 'ON OFF 1' 'ON ON 0' 'OFF OFF 0'; do
    read -r msvc xml3 expect <<< "$mode"
    cmake -S . -B "build-$msvc-$xml3" -DSIMULATE_MSVC="$msvc" -DUSE_LIBXMLPP3="$xml3" -DEXPECT_COMPAT="$expect" >/dev/null
    cmake --build "build-$msvc-$xml3"
done
