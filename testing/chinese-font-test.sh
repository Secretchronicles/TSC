#!/usr/bin/env bash
# Test the installed macOS font through TSC's bundled CEGUI without a display.
set -euo pipefail
cd "$(dirname "$0")/.."
scratch="$(mktemp -d "${TMPDIR:?}/tsc-zh-font.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
build="${1:-$PWD/tsc/build}"
cegui="$build/cegui-install"
python3 - "$build/translations/zh_TW/LC_MESSAGES/Secretchronicles.mo" > "$scratch/points" <<'PY'
import gettext, sys
with open(sys.argv[1], 'rb') as catalog:
    messages = gettext.GNUTranslations(catalog)._catalog
for c in sorted(set(''.join(messages.values()) + '繁體中文')):
    if c.isprintable():
        print(ord(c))
PY
cat > "$scratch/test.cpp" <<'CPP'
#include <CEGUI/CEGUI.h>
#include <CEGUI/RendererModules/Null/Renderer.h>
#include <CEGUI/XMLParserModules/Expat/XMLParser.h>
#include <CEGUI/ImageCodecModules/STB/ImageCodec.h>
#include "gui/chinese_font.hpp"
#include <cassert>
#include <iostream>

int main(int, char** argv) {
    auto& renderer = CEGUI::NullRenderer::create();
    renderer.setDisplaySize(CEGUI::Sizef(1024, 768));
    CEGUI::ExpatParser parser;
    CEGUI::STBImageCodec codec;
    auto& system = CEGUI::System::create(renderer, nullptr, &parser, &codec);
    auto* provider = static_cast<CEGUI::DefaultResourceProvider*>(system.getResourceProvider());
    for (const char* group : {"fonts", "schemes", "looknfeels", "imagesets"})
        provider->setResourceGroupDirectory(group, std::string(argv[1]) + "/" + group);
    CEGUI::Font::setDefaultResourceGroup("fonts");
    CEGUI::ImageManager::setImagesetDefaultResourceGroup("imagesets");
    CEGUI::WidgetLookManager::setDefaultResourceGroup("looknfeels");
    CEGUI::SchemeManager::getSingleton().createFromFile("TSCLook256.scheme", "schemes");
    auto& context = system.getDefaultGUIContext();
    context.setDefaultFont("Ubuntu");
    assert(!context.getDefaultFont()->isCodepointAvailable(U'選'));
    auto* font = TSC::Traditional_Chinese_Font();
    assert(font && font == TSC::Traditional_Chinese_Font());
    system.getDefaultGUIContext().setDefaultFont(font);
    assert(TSC::Using_Chinese_Font());
    auto* button = CEGUI::WindowManager::getSingleton().createWindow("TSCLook256/Button");
    context.setRootWindow(button);
    button->setText(reinterpret_cast<const CEGUI::utf8*>("選項"));
    assert(button->getFont() == font && font->getTextExtent(button->getText()) > 0);
    unsigned point, count = 0;
    while (std::cin >> point) {
        assert(font->isCodepointAvailable(point));
        ++count;
    }
    assert(count > 0);
    std::cout << font->getFileName().c_str() << " covers " << count << " characters\n";
    CEGUI::System::destroy();
    CEGUI::NullRenderer::destroy(renderer);
}
CPP
c++ -std=c++17 -DCEGUI_STATIC -Itsc/src -isystem "$cegui/include/cegui-0" \
    "$scratch/test.cpp" -L"$cegui/lib" -lCEGUINullRenderer-0_Static \
    -lCEGUIExpatParser_Static -lCEGUISTBImageCodec_Static -lCEGUIBase-0_Static -lCEGUICoreWindowRendererSet_Static \
    $(pkg-config --libs freetype2 expat) -liconv -o "$scratch/test"
gui="$PWD/tsc/data/gui"
cd "$scratch"
./test "$gui" < points
