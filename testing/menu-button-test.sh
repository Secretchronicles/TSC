#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d "${TMPDIR:?}/tsc-button.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
"${CXX:-c++}" -std=c++17 -I"$root/tsc/src/input" -x c++ - -o "$scratch/button" <<'CPP'
#include "menu_button.hpp"
#include <cassert>
int main() {
    for (bool press : {false, true}) {
        for (bool release : {false, true}) {
            TSC::MenuButton button;
            assert(!button.Missed_Transition(false));
            if (press) button.Received(true);
            assert(button.Missed_Transition(true) == !press);
            assert(!button.Missed_Transition(true));
            if (release) button.Received(false);
            assert(button.Missed_Transition(false) == !release);
            assert(!button.Missed_Transition(false));
            button.Reset();
            assert(!button.Missed_Transition(true));
            button.Reset();
            assert(!button.Missed_Transition(false));
        }
    }
}
CPP
"$scratch/button"
