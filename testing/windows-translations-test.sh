#!/usr/bin/env bash
# Build the real catalogs without the graphics dependencies or a Windows host.
set -euo pipefail
cd "$(dirname "$0")/.."
scratch="$(mktemp -d "${TMPDIR:?}/tsc translations.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
mkdir "$scratch/data"
ln -s "$PWD/tsc/data/translations" "$scratch/data/translations"
{
    echo 'cmake_minimum_required(VERSION 3.10)'
    echo 'project(Catalogs NONE)'
    echo 'find_package(Gettext REQUIRED)'
    echo 'set(CMAKE_INSTALL_DATADIR share)'
    echo 'set(ENABLE_NLS ON)'
    sed -n '/^# Gettext internationalization$/,/^endif()/p' tsc/CMakeLists.txt
} > "$scratch/CMakeLists.txt"
cmake -S "$scratch" -B "$scratch/build" -DCMAKE_INSTALL_PREFIX="$scratch/install"
cmake --build "$scratch/build" --parallel 3
cmake --install "$scratch/build" --component base
for po in tsc/data/translations/*.po; do
    file="translations/$(basename "$po" .po)/LC_MESSAGES/Secretchronicles.mo"
    cmp "$scratch/build/$file" "$scratch/install/share/tsc/$file"
done
{
cat <<'CPP'
#include <algorithm>
#include <cassert>
#include <cwchar>
#include <iostream>
#include <string>
using LCID = int;
constexpr int LOCALE_NAME_MAX_LENGTH = 85, SORT_DEFAULT = 0;
int MAKELCID(int id, int) { return id; }
int GetUserDefaultUILanguage() { return 1035; }
int LCIDToLocaleName(int ui, wchar_t* name, int size, int) {
    assert(ui == 1035);
    return std::swprintf(name, size, L"fi-FI") + 1;
}
CPP
sed -n '/^static std::string Windows_Language(/,/^}/p' tsc/src/core/i18n.cpp
cat <<'CPP'
int main() {
    assert(Windows_Language("") == "fi_FI");
    assert(Windows_Language("en") == "en");
    assert(Windows_Language("de") == "de");
    assert(Windows_Language("fi") == "fi_FI");
    std::cout << Windows_Language("");
}
CPP
} > "$scratch/test.cpp"
"${CXX:-c++}" -std=c++17 "$scratch/test.cpp" -o "$scratch/test"
export TEXTDOMAINDIR="$scratch/build/translations" LC_ALL=en_US.UTF-8
language=$("$scratch/test")
test "$(LANGUAGE="$language" gettext -d Secretchronicles Options)" = Asetukset
test "$(LANGUAGE=en gettext -d Secretchronicles Options)" = Options
