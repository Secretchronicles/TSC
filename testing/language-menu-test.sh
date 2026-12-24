#!/usr/bin/env bash
# Exercise the Options language tab with the bundled CEGUI null renderer.
set -euo pipefail
cd "$(dirname "$0")/.."
scratch="$(mktemp -d "${TMPDIR:?}/tsc-language.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
build="${1:-$PWD/tsc/build}"
cegui="$build/cegui-install"
cat > "$scratch/test.cpp" <<'CPP'
#include <CEGUI/CEGUI.h>
#include <CEGUI/RendererModules/Null/Renderer.h>
#include <CEGUI/XMLParserModules/Expat/XMLParser.h>
#include <CEGUI/ImageCodecModules/STB/ImageCodec.h>
#include "core/translation_catalog.hpp"
#define _(x) TSC::Translate(x)
#include "gui/language_menu.hpp"
#include <cassert>
#include <iostream>

int main(int argc, char** argv) {
    auto& renderer = CEGUI::NullRenderer::create();
    renderer.setDisplaySize(CEGUI::Sizef(1024, 768));
    CEGUI::ExpatParser parser;
    CEGUI::STBImageCodec codec;
    auto& system = CEGUI::System::create(renderer, nullptr, &parser, &codec);
    auto* provider = static_cast<CEGUI::DefaultResourceProvider*>(system.getResourceProvider());
    for (const char* group : {"fonts", "schemes", "looknfeels", "imagesets", "layouts"})
        provider->setResourceGroupDirectory(group, std::string(argv[1]) + "/" + group);
    CEGUI::Font::setDefaultResourceGroup("fonts");
    CEGUI::ImageManager::setImagesetDefaultResourceGroup("imagesets");
    CEGUI::WidgetLookManager::setDefaultResourceGroup("looknfeels");
    CEGUI::SchemeManager::getSingleton().createFromFile("TSCLook256.scheme", "schemes");
    auto& context = system.getDefaultGUIContext();
    context.setDefaultFont("Ubuntu");
    using namespace TSC::LanguageMenu;
    auto& wm = CEGUI::WindowManager::getSingleton();
    auto* root = wm.loadLayoutFromFile("menu/options_main.layout", "layouts");
    context.setRootWindow(root);
    auto* tabs = static_cast<CEGUI::TabControl*>(root->getChild("window_options/tabcontrol_main"));
    tabs->addTab(wm.loadLayoutFromFile("menu/tab_game.layout", "layouts"));
    auto* page = wm.loadLayoutFromFile("menu/tab_language.layout", "layouts");
    tabs->addTab(page);
    std::vector<std::string> codes(argv + 3, argv + argc);
    assert(Resolve("fi", codes) == "fi_FI");
    assert(Resolve("de_DE.UTF-8", codes) == "de");
    assert(Resolve("unknown", codes) == "en");
    assert(Name("unknown") == "unknown");
    std::string saved;
    int changes = 0;
    auto& catalog = TSC::Active_Catalog();
    auto change = [&]() {
        ++changes;
        auto code = saved.empty() ? "fi_FI" : saved;
        if (code == "en")
            catalog.Clear();
        else
            assert(catalog.Load(std::filesystem::path(argv[2]) / code / "LC_MESSAGES/Secretchronicles.mo", code));
    };
    change();
    Populate(*page, codes, "fi-FI", saved, change);
    assert(changes == 1 && !page->isChild("restart"));
    assert(std::string(_("Options")) == "Asetukset");
    tabs->setSelectedTabAtIndex(1);
    auto* summary = page->getChild("current_language");
    assert(summary->getText() == "Valittu kieli: Suomi");
    auto* pane = static_cast<CEGUI::ScrollablePane*>(page->getChild("languages"));
    auto* content = pane->getContentPane();
    assert(content->getChildCount() == codes.size() + 1);
    assert(content->getChildAtIdx(1)->getXPosition().d_offset > 0);
    auto* first = static_cast<CEGUI::RadioButton*>(content->getChildAtIdx(0));
    assert(first->isSelected() && saved.empty());
    auto* english = static_cast<CEGUI::RadioButton*>(content->getChild("language_en"));
    english->setSelected(true);
    assert(saved == "en" && !first->isSelected());
    assert(summary->getText() == "Currently selected language: English");
    assert(changes == 2 && std::string(_("Options")) == "Options");
    assert(first->getSelectedButtonInGroup() == english);
    auto* german = static_cast<CEGUI::RadioButton*>(content->getChild("language_de"));
    german->setSelected(true);
    assert(changes == 3 && saved == "de" && std::string(_("Options")) == "Optionen");
    first->setSelected(true);
    assert(changes == 4 && std::string(_("Options")) == "Asetukset");
    assert(saved.empty() && summary->getText() == "Valittu kieli: Suomi");
    auto* last = content->getChildAtIdx(codes.size());
    std::cout << content->getChildCount() << " choices, last row bottom "
              << last->getYPosition().d_offset + last->getPixelSize().d_height
              << ", viewport " << pane->getPixelSize().d_height << std::endl;
    pane->setSize(CEGUI::USize(CEGUI::UDim(0,480), CEGUI::UDim(0,110)));
    Reveal(*last);
    assert(pane->getVertScrollbar()->getScrollPosition() > 0);
    Reveal(*first);
    assert(pane->getVertScrollbar()->getScrollPosition() == 0);
    CEGUI::System::destroy();
    CEGUI::NullRenderer::destroy(renderer);
}
CPP
c++ -std=c++17 -DCEGUI_STATIC -Itsc/src -isystem "$cegui/include/cegui-0" \
    "$scratch/test.cpp" -L"$cegui/lib" -lCEGUINullRenderer-0_Static \
    -lCEGUIExpatParser_Static -lCEGUISTBImageCodec_Static -lCEGUIBase-0_Static -lCEGUICoreWindowRendererSet_Static \
    $(pkg-config --libs freetype2 expat) -liconv -o "$scratch/test"
gui="$PWD/tsc/data/gui"
codes=(en)
for file in tsc/data/translations/*.po; do
    codes+=("$(basename "$file" .po)")
done
cd "$scratch"
./test "$gui" "$build/translations" "${codes[@]}"
