#!/usr/bin/env bash
# Exercise the game's axis mapping without a controller or a window.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d "${TMPDIR:?}/tsc-directions.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
cat > "$scratch/test.cpp" <<'CPP'
#include <array>
#include <cassert>
#include <utility>
namespace sf::Joystick { enum class Axis { X, Y, PovX, PovY }; }
using sf::Joystick::Axis;
struct Preferences {
    static constexpr int NUM_JOYSTICK_AXIS_TYPES = 2;
    static constexpr float m_joy_axis_dead_zone_default = 30;
    float m_joy_axis_dead_zone = 20;
    Axis m_joy_axis_hor[2] = {Axis::X, Axis::PovX};
    Axis m_joy_axis_ver[2] = {Axis::Y, Axis::PovY};
} prefs, *pPreferences = &prefs;
struct Joystick {
    using AxisPositions = std::array<float, 4>;
    static std::pair<int, int> Read_Directions(const AxisPositions&);
};
#undef __APPLE__
#undef _WIN32
#ifdef TEST_MAC
#define __APPLE__ 1
#elif defined(TEST_WINDOWS)
#define _WIN32 1
#endif
CPP
sed -n '/^std::pair<int, int> Joystick::Read_Directions(/,/^}/p' \
    "$root/tsc/src/input/joystick.cpp" >> "$scratch/test.cpp"
cat >> "$scratch/test.cpp" <<'CPP'
int main() {
    for (int direction : {-1, 0, 1}) {
        float value = 100.f * direction;
        float hat = value;
#ifdef TEST_WINDOWS
        hat = -value;
#endif
        auto expected = std::make_pair(direction, direction);
        assert(Joystick::Read_Directions({0, 0, value, hat}) == expected);
        assert(Joystick::Read_Directions({value, value, 0, 0}) == expected);
    }
}
CPP
for platform in MAC LINUX WINDOWS; do
    "${CXX:-c++}" -std=c++17 "-DTEST_$platform" "$scratch/test.cpp" -o "$scratch/test"
    "$scratch/test"
done
