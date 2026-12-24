#!/bin/bash
#
# The default language comes from the macOS display language, even
# when the terminal runs TSC with the C locale.

set -uo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cmakelists="$here/../tsc/CMakeLists.txt"
i18n="$here/../tsc/src/core/i18n.cpp"

passed=0
failed=0
ok()   { echo "  ok   - $1"; passed=$((passed + 1)); }
fail() { echo "  FAIL - $1"; failed=$((failed + 1)); }

echo "===== macOS CoreFoundation: display language lookup"

for f in "$cmakelists" "$i18n"; do
    [ -f "$f" ] || { echo "  FAIL - missing $f" >&2; exit 1; }
done

if grep -q 'CFLocaleCopyPreferredLanguages' "$i18n"; then
    ok "the default language follows macOS preferences"
else
    fail "missing macOS display language lookup"
fi

if grep -q 'find_library(TSC_COREFOUNDATION CoreFoundation REQUIRED)' "$cmakelists" \
   && grep -q 'target_link_libraries(tsc ${TSC_COREFOUNDATION})' "$cmakelists"; then
    ok "CMakeLists finds CoreFoundation and links it"
else
    fail "CoreFoundation is not linked; the macOS link ends in _CFBundleCopyBundleURL"
fi

# NEGATIVE: the link must be inside if (APPLE). A CoreFoundation link on Linux
# or Windows is a REQUIRED find that cannot succeed there.
if awk '/find_library\(TSC_COREFOUNDATION/ { print prev } { prev = $0 }' "$cmakelists" \
   | grep -q 'if (APPLE)'; then
    ok "negative: only macOS asks for CoreFoundation"
else
    fail "the CoreFoundation find is not guarded by if (APPLE)"
fi

if [ "$(uname -s)" = "Darwin" ] && command -v cmake >/dev/null 2>&1; then
    tmp="$(mktemp -d)"
    trap 'rm -rf "$tmp"' EXIT
    cat > "$tmp/main.cpp" <<'CPP'
#include <CoreFoundation/CoreFoundation.h>
#include <algorithm>
#include <iostream>
#include <string>
CPP
    sed -n '/^std::string Mac_Display_Language()/,/^}/p' "$i18n" >> "$tmp/main.cpp"
    cat >> "$tmp/main.cpp" <<'CPP'
int main() { std::cout << Mac_Display_Language(); }
CPP
    cat > "$tmp/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.5)
project(t CXX)
set(CMAKE_CXX_STANDARD 17)
add_executable(tsc main.cpp)
set_target_properties(tsc PROPERTIES LINK_FLAGS "-Wl,-dead_strip_dylibs")
find_library(TSC_COREFOUNDATION CoreFoundation REQUIRED)
target_link_libraries(tsc ${TSC_COREFOUNDATION})
CMAKE
    if cmake -S "$tmp" -B "$tmp/b" >/dev/null 2>&1 && cmake --build "$tmp/b" >/dev/null 2>&1; then
        ok "live: the display language lookup links with CoreFoundation"
        if [[ "$(LC_ALL=C "$tmp/b/tsc" -AppleLanguages '(fi-FI)')" == fi_FI ]]; then
            ok "Finnish selects fi_FI even under the C locale"
        else
            fail "Finnish did not select fi_FI"
        fi
    else
        fail "live: the CoreFoundation link does not work here"
    fi
else
    echo "  --   not macOS (or no cmake); skipping the live link"
fi

echo "===== macOS CoreFoundation: $passed passed, $failed failed"
[ "$failed" -eq 0 ]
