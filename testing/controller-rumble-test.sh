#!/bin/bash

set -euo pipefail

src="$(cd "$(dirname "${BASH_SOURCE[0]}")/../tsc/src" && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/no-rumble.cpp" <<'CPP'
#include "input/controller_rumble.hpp"
#include <cassert>

int main()
{
    TSC::ControllerRumble rumble;
    assert(!rumble.Is_Available());
    assert(!rumble.Pulse(10, 20, 100, 100, 100));
    rumble.Update();
    rumble.Close();
}
CPP

"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -I "$src" "$tmp/no-rumble.cpp" \
    "$src/input/controller_rumble.cpp" -o "$tmp/no-rumble"
"$tmp/no-rumble"
echo 'Build without SDL3 passed.'

if ! pkg-config --atleast-version=3.2 sdl3; then
    echo 'SDL3 3.2 or newer is required for the virtual controller test.'
    exit 0
fi
read -r -a sdl_flags <<< "$(pkg-config --cflags --libs sdl3)"

cat > "$tmp/rumble.cpp" <<'CPP'
#include "input/controller_rumble.hpp"
#include <SDL3/SDL.h>
#include <cassert>
#include <utility>
#include <vector>

using Sample = std::pair<Uint16, Uint16>;

SDL_JoystickID Device(std::vector<Sample>& calls, Uint16 product)
{
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.vendor_id = 0xfe10;
    desc.product_id = product;
    desc.nbuttons = 4;
    desc.name = "TSC virtual rumble";
    desc.userdata = &calls;
    desc.Rumble = [](void* data, Uint16 low, Uint16 high) -> bool {
        static_cast<std::vector<Sample>*>(data)->emplace_back(low, high);
        return true;
    };
    return SDL_AttachVirtualJoystick(&desc);
}

int main()
{
    assert(TSC::ControllerRumble::Is_Available());
    assert(SDL_Init(SDL_INIT_JOYSTICK));
    std::vector<Sample> calls, other, duplicate, replacement;
    const auto target = Device(calls, 1);
    const auto wrong = Device(other, 2);
    assert(target && wrong);
    {
        TSC::ControllerRumble rumble;
        assert(!rumble.Pulse(0, 0, 10, 20, 10));
        assert(!rumble.Pulse(0xfe10, 3, 10, 20, 10));
        assert(rumble.Pulse(0xfe10, 1, 15000, 30000, 30));
        assert((calls.back() == Sample{15000, 30000}) && other.empty());
        SDL_Delay(50);
        rumble.Update();
        assert((calls.back() == Sample{0, 0}));
        const auto second = Device(duplicate, 1);
        assert(second && !rumble.Pulse(0xfe10, 1, 1000, 4000, 50));
        assert(duplicate.empty());
        assert(SDL_DetachVirtualJoystick(second));
        assert(rumble.Pulse(0xfe10, 1, 1000, 4000, 50));
        rumble.Close();
        assert((calls.back() == Sample{0, 0}));
        assert(SDL_DetachVirtualJoystick(target));
        assert(!rumble.Pulse(0xfe10, 1, 1000, 4000, 50));
        const auto new_target = Device(replacement, 1);
        assert(new_target && rumble.Pulse(0xfe10, 1, 8000, 10000, 200));
        assert((replacement.back() == Sample{8000, 10000}));
        rumble.Close();
        assert((replacement.back() == Sample{0, 0}));
        assert(SDL_DetachVirtualJoystick(new_target));
    }
    assert(SDL_DetachVirtualJoystick(wrong));
    SDL_Quit();
}
CPP

"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -DTSC_ENABLE_CONTROLLER_RUMBLE \
    -I "$src" "$tmp/rumble.cpp" "$src/input/controller_rumble.cpp" \
    "${sdl_flags[@]}" -o "$tmp/rumble"
"$tmp/rumble"
echo 'Virtual controller feedback, timeout, ambiguity, disconnect and reconnection passed.'
