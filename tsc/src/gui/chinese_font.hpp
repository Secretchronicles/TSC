// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <CEGUI/FontManager.h>
#include <CEGUI/GUIContext.h>
#include <CEGUI/System.h>
#include <filesystem>
#ifdef _WIN32
#include <windows.h>
#endif

namespace TSC {

// CEGUI does not fall back to system fonts for missing glyphs. Share one
// face across all widgets instead of loading a large TTC for every style.
inline CEGUI::Font* Traditional_Chinese_Font()
{
    auto& fonts = CEGUI::FontManager::getSingleton();
    const char* name = "TSC-Traditional-Chinese";
    if (fonts.isDefined(name))
        return &fonts.get(name);

#ifdef __APPLE__
    const std::filesystem::path candidates[] = {
        "/System/Library/Fonts/STHeiti Light.ttc",
        "/System/Library/Fonts/STHeiti Medium.ttc",
        "/System/Library/Fonts/PingFang.ttc"
    };
#elif defined(_WIN32)
    wchar_t windows[MAX_PATH];
    const auto length = GetWindowsDirectoryW(windows, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return nullptr;
    const auto dir = std::filesystem::path(windows) / L"Fonts";
    const std::filesystem::path candidates[] = {
        dir / L"msjh.ttc", dir / L"mingliu.ttc", dir / L"msyh.ttc"
    };
#else
    const std::filesystem::path candidates[] = {
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc",
        "/usr/local/share/fonts/Noto/NotoSansCJK-Regular.ttc"
    };
#endif
    for (const auto& path : candidates) {
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error))
            continue;

        try {
            // An unmapped group leaves the absolute system path intact.
            const auto filename = path.u8string();
            auto& font = fonts.createFreeTypeFont(name, 13, true,
                reinterpret_cast<const CEGUI::utf8*>(filename.c_str()),
                "system-fonts", CEGUI::ASM_Both, CEGUI::Sizef(1024, 768));
            if (font.isCodepointAvailable(U'體') && font.isCodepointAvailable(U'選'))
                return &font;
            fonts.destroy(name);
        }
        catch (const CEGUI::Exception&) {
            // An optional font can be unavailable or unreadable.
        }
    }
    return nullptr;
}

inline bool Using_Chinese_Font()
{
    auto* font = CEGUI::System::getSingleton().getDefaultGUIContext().getDefaultFont();
    return font && font->getName() == "TSC-Traditional-Chinese";
}
}
