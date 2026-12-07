#!/bin/bash

set -euo pipefail

src="$(cd "$(dirname "${BASH_SOURCE[0]}")/../tsc/src" && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/test.cpp" <<'CPP'
#include "core/math/random.hpp"

#include <array>
#include <cassert>

int main()
{
    using namespace TSC;

    // Fixed vectors exercise the bound mapping, including rejection.
    Seed_Random(5489);
    assert(Gameplay_Random(0) == 0);
    assert(Gameplay_Random(1) == 0);
    assert(Gameplay_Random(1000) == 612);
    assert(Gameplay_Random(1000) == 302);
    assert(Gameplay_Random(1000) == 734);
    Seed_Random(1);
    assert(Gameplay_Random(2147483649u) == 2135392490u);

    std::array<unsigned, 1000> integers{};
    std::array<float, 1000> floats{};
    Seed_Random(0x54f1u);
    for (unsigned i = 0; i < integers.size(); ++i) {
        integers[i] = Gameplay_Random(i + 2);
        floats[i] = Gameplay_Random_Float(7.5f, -3.2f);
        assert(integers[i] < i + 2 && floats[i] >= -3.2f && floats[i] <= 7.5f);
    }

    // Vary the number of presentation draws between samples.
    Seed_Random(0x54f1u);
    for (unsigned i = 0; i < integers.size(); ++i) {
        for (unsigned effect = 0; effect < i % 7; ++effect) {
            Presentation_Random(2 + i * 7);
            Presentation_Random_Float(-100.0f, 20.0f);
        }
        assert(integers[i] == Gameplay_Random(i + 2));
        assert(floats[i] == Gameplay_Random_Float(7.5f, -3.2f));
    }
}
CPP

"${CXX:-c++}" "$@" -std=c++17 -Wall -Wextra -Werror -I "$src" \
    "$tmp/test.cpp" "$src/core/math/random.cpp" -o "$tmp/test"
"$tmp/test"
echo 'Random stream vectors and separation passed.'
