/***************************************************************************
 * i18n.cpp  -  internationalization with gettext
 *
 * Copyright © 2008 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/
/*
   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif

#include "../core/global_basic.hpp"
#include "../gui/chinese_font.hpp"
#include "../core/property_helper.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/i18n.hpp"

using namespace std;

namespace TSC {

namespace {
std::string selected_language;

#ifdef __APPLE__
std::string Mac_Display_Language()
{
    CFArrayRef languages = CFLocaleCopyPreferredLanguages();
    if (!languages)
        return {};

    std::string locale;
    if (CFArrayGetCount(languages) > 0) {
        auto first = static_cast<CFStringRef>(CFArrayGetValueAtIndex(languages, 0));
        char tag[128];
        if (CFStringGetCString(first, tag, sizeof(tag), kCFStringEncodingUTF8))
            locale = tag;
    }
    CFRelease(languages);
    std::replace(locale.begin(), locale.end(), '-', '_');
    if (locale == "fi" || locale.rfind("fi_", 0) == 0)
        return "fi_FI";
    if (locale.rfind("zh_Hant", 0) == 0)
        return "zh_TW";
    return locale;
}
#endif
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

void I18N_Init(void)
{
    const char* sys_locale = setlocale(LC_ALL, "");

    if (sys_locale == NULL) {
        TSC_DEBUG_LOG("Failed to set translation locale\n");
    }
    else {
        TSC_DEBUG_LOG("Translation locale is " << sys_locale << "\n");
    }

    // CEGUI layouts and game data use a decimal point regardless of locale.
    setlocale(LC_NUMERIC, "C");
}

CEGUI::Window* Load_Translated_Layout(const CEGUI::String& filename)
{
    return CEGUI::WindowManager::getSingleton().loadLayoutFromFile(
        filename, "", [](CEGUI::Window*, CEGUI::String& property, CEGUI::String& value, void*) {
            // Let the widget inherit the system font instead of a Latin-only style.
            if ((property == "Font" || property == "TitlebarFont") && Using_Chinese_Font())
                return false;
            if ((property == "Text" || property == "TooltipText") && !value.empty()) {
                const char* original = value.c_str();
                const char* translated = Translate(original);
                if (translated != original)
                    value = reinterpret_cast<const CEGUI::utf8*>(translated);
            }
            return true;
        });
}

#ifdef _WIN32
static std::string Windows_Language(const std::string& saved)
{
    if (!saved.empty())
        return saved == "fi" ? "fi_FI" : saved;

    // The display language can differ from the regional date/number format.
    wchar_t name[LOCALE_NAME_MAX_LENGTH];
    const LCID ui = MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT);
    const int length = LCIDToLocaleName(ui, name, LOCALE_NAME_MAX_LENGTH, 0);
    if (length <= 1)
        return {};

    std::string locale(name, name + length - 1);
    std::replace(locale.begin(), locale.end(), '-', '_');
    return locale;
}

#endif

std::string I18N_Default_Locale()
{
#ifdef _WIN32
    return Windows_Language("");
#elif defined(__APPLE__)
    return Mac_Display_Language();
#else
    const char* locale = setlocale(LC_MESSAGES, nullptr);
    return locale ? locale : "";
#endif
}

void I18N_Set_Language(const std::string& language)
{
    std::string locale = language.empty() ? I18N_Default_Locale() : language;
    locale = locale.substr(0, locale.find_first_of(".@"));
    std::replace(locale.begin(), locale.end(), '-', '_');
    if (locale == "fi")
        locale = "fi_FI";

    auto& catalog = Active_Catalog();
    catalog.Clear();
    selected_language = "en";
#if ENABLE_NLS
    // The preference comes from an editable file. Only accept locale names.
    if (locale.empty() || locale == "en" || locale == "C" || locale == "POSIX" ||
        locale.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos)
        return;

    const std::filesystem::path root(pResource_Manager->Get_Game_Translation_Directory().native());
    const auto load = [&](const std::string& code) {
        return catalog.Load(root / code / "LC_MESSAGES" / TSC_GETTEXT_DOMAIN ".mo", code);
    };
    if (load(locale)) {
        selected_language = locale;
        return;
    }
    const auto base = locale.substr(0, locale.find('_'));
    if (base != locale && load(base))
        selected_language = base;
#endif
}

void I18N_Apply_Font()
{
    auto& context = CEGUI::System::getSingleton().getDefaultGUIContext();
    if (selected_language == "zh_TW") {
        if (auto* font = Traditional_Chinese_Font()) {
            context.setDefaultFont(font);
            return;
        }
        cerr << "No Traditional Chinese font available. Using English for this session." << endl;
        I18N_Set_Language("en");
    }
    context.setDefaultFont("Ubuntu");
}

std::string I18N_Get_Locale()
{
    return selected_language.empty() ? "en" : selected_language;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
