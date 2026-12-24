#!/usr/bin/env bash
# Check the menu labels and saved codes without opening a game window.
set -euo pipefail
cd "$(dirname "$0")/.."
scratch="$(mktemp -d "${TMPDIR:?}/tsc-language-menu.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
{
cat <<'CPP'
#include <cassert>
#include <map>
#include <string>
#include <vector>
#define _(text) text
CPP
sed -n '/^static std::string Language_Label(/,/^}/p' tsc/src/gui/menus/options.cpp
cat <<'CPP'
struct Item {
    unsigned id;
    unsigned getID() const { return id; }
    unsigned getFont() const { return id; }
};
namespace CEGUI { using ListboxTextItem = Item; }
struct Combo {
    unsigned font = 0;
    Combo* getEditbox() { return this; }
    void setFont(unsigned value) { font = value; }
};
Combo combo, *m_game_combo_language = &combo;
struct Preferences { std::string m_language; } prefs, *pPreferences = &prefs;
std::vector<std::string> m_language_codes = {"", "en", "fi_FI", "zh_TW"};
bool select_language(Item* item) {
CPP
sed -n '/^bool MenuOptions::Game_Language_Select(/,/^}/p' tsc/src/gui/menus/option_events.cpp |
    sed -n '/if (!item/,$p'
cat <<'CPP'
int main(int argc, char** argv) {
    assert(Language_Label("") == "default");
    assert(Language_Label("en") == "English (en)");
    assert(Language_Label("fi_FI") == "Suomi (fi_FI)");
    assert(Language_Label("el") == "Ελληνικά (el)");
    assert(Language_Label("unknown") == "unknown");
    for (int i = 1; i < argc; ++i) {
        const std::string code = argv[i];
        assert(Language_Label(code).find(" (" + code + ")") != std::string::npos);
    }
    Item english{1}, finnish{2}, automatic{0}, invalid{99};
    Item chinese{3};
    assert(select_language(&chinese) && prefs.m_language == "zh_TW" && combo.font == 3);
    assert(select_language(&finnish) && combo.font == 2 && prefs.m_language == "fi_FI");
    assert(!select_language(nullptr) && !select_language(&invalid));
    assert(prefs.m_language == "fi_FI");
    assert(select_language(&english) && prefs.m_language == "en");
    assert(select_language(&automatic) && prefs.m_language.empty());
}
CPP
} > "$scratch/test.cpp"
"${CXX:-c++}" -std=c++17 "$scratch/test.cpp" -o "$scratch/test"
codes=()
for po in tsc/data/translations/*.po; do
    codes+=("$(basename "$po" .po)")
done
"$scratch/test" "${codes[@]}"
