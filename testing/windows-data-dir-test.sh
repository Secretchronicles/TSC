#!/usr/bin/env bash
# Exercise the Windows resource lookup with simulated Win32 calls on Unix.
set -euo pipefail
cd "$(dirname "$0")/.."
scratch="$(mktemp -d "${TMPDIR:?}/tsc-windows-data.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
{
    cat <<'CPP'
#include <cassert>
#include <cwchar>
#include <filesystem>
#include <stdexcept>
namespace fs = std::filesystem;
using ConfigurationError = std::runtime_error;
constexpr unsigned MAX_PATH = 260;
const wchar_t* override_dir;
const wchar_t* _wgetenv(const wchar_t* name) {
    assert(std::wcscmp(name, L"TSC_DATA_DIR") == 0);
    return override_dir;
}
unsigned GetModuleFileNameW(void*, wchar_t* out, unsigned capacity) {
    assert(!override_dir || !*override_dir);
    return std::swprintf(out, capacity, L"C:/Program Files/TSC/bin/tsc.exe");
}
fs::path lookup(const wchar_t* value) {
    override_dir = value;
    struct { fs::path game_data_dir; } m_paths;
CPP
    sed -n '/^void ResourceManager::init_directories()/,/^#else$/p' \
        tsc/src/core/filesystem/resource_manager.cpp | sed '1,/^#ifdef _WIN32$/d; /^#else$/d'
    cat <<'CPP'
    return m_paths.game_data_dir;
}
int main() {
    assert(fs::is_regular_file(lookup(L"tsc/data") / "gui/schemes/TSCLook256.scheme"));
    assert(lookup(L"C:/Local Build/tsc/data") == "C:/Local Build/tsc/data");
    assert(lookup(nullptr) == "C:/Program Files/TSC/share/tsc");
    assert(lookup(L"") == lookup(nullptr));
}
CPP
} > "$scratch/test.cpp"
"${CXX:-c++}" -std=c++17 "$scratch/test.cpp" -o "$scratch/test"
"$scratch/test"
