#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch="$(mktemp -d "${TMPDIR:?}/tsc-object-manager.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT

# Supply only the standard types needed from the game's global header.
cat > "$scratch/test.cpp" <<'CPP'
#include <algorithm>
#include <cassert>
#include <vector>
using std::size_t;
using std::vector;
#define TSC_GLOBAL_BASIC_HPP
#include "core/obj_manager.hpp"

struct Item {
    bool& destroyed;
    ~Item() { destroyed = true; }
};

int main() {
    bool first = false, last = false;
    TSC::ObjectManager<Item> manager;
    manager.Add(new Item{first});
    auto* remaining = new Item{last};
    manager.Add(remaining);
    assert(!manager.Delete(size_t{2}));
    assert(manager.size() == 2);
    assert(manager.Delete(size_t{0}));
    assert(first && !last && manager.Get_Pointer(0) == remaining);
    assert(manager.Delete(size_t{0}, false));
    assert(manager.empty() && !last);
    delete remaining;
    assert(last && !manager.Delete(size_t{0}));
}
CPP
"${CXX:-c++}" -std=c++17 -Werror=delete-incomplete -Itsc/src "$scratch/test.cpp" -o "$scratch/test"
"$scratch/test"
