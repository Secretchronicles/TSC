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
namespace sf::Joystick {
    constexpr unsigned Count = 2;
    bool isConnected(unsigned) { return true; }
    unsigned getButtonCount(unsigned) { return 0; }
    bool isButtonPressed(unsigned, unsigned) { return false; }
}
enum InputIdentifier { INP_LEFT, INP_RIGHT, INP_UP, INP_DOWN, INP_JUMP, INP_SHOOT, INP_ACTION, INP_ITEM };
using sf::Joystick::Axis;
struct Preferences {
    static constexpr int NUM_JOYSTICK_AXIS_TYPES = 2;
    static constexpr float m_joy_axis_dead_zone_default = 30;
    bool m_joy_enabled = true;
    unsigned m_joy_button_jump{}, m_joy_button_shoot{}, m_joy_button_action{}, m_joy_button_item{};
    float m_joy_axis_dead_zone = 20;
    Axis m_joy_axis_hor[2] = {Axis::X, Axis::PovX};
    Axis m_joy_axis_ver[2] = {Axis::Y, Axis::PovY};
} prefs, *pPreferences = &prefs;
struct Joystick {
    using AxisPositions = std::array<float, 4>;
    unsigned m_current_joystick = 0;
    AxisPositions axes{};
    AxisPositions Read_Axes(unsigned) const { return axes; }
    unsigned Read_Actor_Controls(unsigned, bool) const;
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
sed -n -e '/^unsigned int Joystick::Read_Actor_Controls(/,/^}/p' -e '/^std::pair<int, int> Joystick::Read_Directions(/,/^}/p' \
    "$root/tsc/src/input/joystick.cpp" >> "$scratch/test.cpp"
cat >> "$scratch/test.cpp" <<'CPP'
int main() {
    Joystick pad;
    for (int direction : {-1, 0, 1}) {
        float value = 100.f * direction;
        float hat = value;
#ifdef TEST_WINDOWS
        hat = -value;
#endif
        const unsigned mask = direction == 0 ? 0u :
            (1u << (direction < 0 ? INP_UP : INP_DOWN)) |
            (1u << (direction < 0 ? INP_LEFT : INP_RIGHT));
        pad.axes = {value, value, 0, 0};
        assert(pad.Read_Actor_Controls(1, false) == mask);
#ifdef TEST_MAC
        // Model the reported local pad direction, including stick precedence.
        constexpr int sign = -1;
#else
        constexpr int sign = 1;
#endif
        pad.axes = {value, sign * value, 0, 0};
        assert(pad.Read_Actor_Controls(0, true) == mask);
        pad.axes = {0, 0, value, sign * hat};
        assert(pad.Read_Actor_Controls(0, true) == mask);
        pad.axes = {value, sign * value, -value, -sign * hat};
        assert(pad.Read_Actor_Controls(0, true) == mask);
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
