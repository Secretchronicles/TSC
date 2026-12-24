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

#ifdef __APPLE__
    // gettext ignores LANGUAGE under the C locale (including C.UTF-8).
    // Terminal launches may use C even when macOS has a display language.
    if (!selected_language.empty()) {
        const std::string messages = setlocale(LC_MESSAGES, nullptr);
        if (messages == "C" || messages == "POSIX" || messages.rfind("C.", 0) == 0) {
            // macOS libintl also checks LC_ALL in the environment.
            unsetenv("LC_ALL");
            setenv("LC_MESSAGES", "en_US.UTF-8", 1);
            setlocale(LC_MESSAGES, "");
        }
    }
#endif

    // CEGUI layouts and game data use a decimal point regardless of locale.
    setlocale(LC_NUMERIC, "C");

    const char* textdomain_directory = bindtextdomain(TSC_GETTEXT_DOMAIN, path_to_utf8(pResource_Manager->Get_Game_Translation_Directory()).c_str());

    if (!textdomain_directory) {
        cerr << "Warning: bindtextdomain() failed for '" << path_to_utf8(pResource_Manager->Get_Game_Translation_Directory()) << "'" << endl;
    }

    [[maybe_unused]] const char* textdomain_codeset = bind_textdomain_codeset(TSC_GETTEXT_DOMAIN, "UTF-8");
    [[maybe_unused]] const char* textdomain_default = textdomain(TSC_GETTEXT_DOMAIN);

    TSC_DEBUG_LOG("Translation support with gettext set to:\n\tDirectory "
                  << (textdomain_directory ? textdomain_directory : "(unavailable)") << "\n\tCodeset: "
                  << (textdomain_codeset ? textdomain_codeset : "(unavailable)") << "\n\tText domain: "
                  << (textdomain_default ? textdomain_default : "(unavailable)") << "\n");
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
                const char* translated = gettext(original);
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

int Get_Windows_Primary_Language(const std::string& language)
{
    if (language.compare("en") == 0) {
        return LANG_ENGLISH;
    }
    else if (language.compare("de") == 0) {
        return LANG_GERMAN;
    }
    else if (language.compare("el") == 0) {
        return LANG_GREEK;
    }
    else if (language.compare("es") == 0) {
        return LANG_SPANISH;
    }
    else if (language == "fi" || language == "fi_FI") {
        return LANG_FINNISH;
    }
    else if (language.compare("fr") == 0) {
        return LANG_FRENCH;
    }
    else if (language.compare("it") == 0) {
        return LANG_ITALIAN;
    }
    else if (language.compare("nb") == 0) {
        return LANG_NORWEGIAN;
    }
    else if (language.compare("nl") == 0) {
        return LANG_DUTCH;
    }
    else if (language.compare("nn") == 0) {
        return LANG_NORWEGIAN;
    }
    else if (language.compare("pl") == 0) {
        return LANG_POLISH;
    }
    else if (language.compare("ru") == 0) {
        return LANG_RUSSIAN;
    }
    else if (language.compare("sv") == 0) {
        return LANG_SWEDISH;
    }
    else if (language.compare("zh_TW") == 0) {
        return LANG_CHINESE;
    }

    return LANG_NEUTRAL;
}

int Get_Windows_Sub_Language(const std::string& language)
{
    if (language.compare("nn") == 0) {
        return SUBLANG_NORWEGIAN_NYNORSK;
    }
    else if (language.compare("zh_TW") == 0) {
        return SUBLANG_CHINESE_TRADITIONAL;
    }

    return SUBLANG_NEUTRAL;
}
#endif

void I18N_Set_Language(const std::string& language)
{
#ifdef _WIN32
    selected_language = Windows_Language(language);
    _putenv_s("LANGUAGE", selected_language.c_str());
    if (language.empty())
        return;

    int primary_language = Get_Windows_Primary_Language(selected_language);
    int sub_language = Get_Windows_Sub_Language(selected_language);
    if (primary_language == LANG_FINNISH)
        sub_language = SUBLANG_DEFAULT;

    bool success = SetThreadLocale(MAKELCID(MAKELANGID(primary_language, sub_language), SORT_DEFAULT)) != FALSE;

    if (!success) {
        TSC_DEBUG_LOG("Failed to set translation locale to " << primary_language << " " << sub_language
                      << "\n");
    }
    else {
        TSC_DEBUG_LOG("Translation locale set to " << primary_language << " " << sub_language << "\n");
    }
#else
    selected_language = language;
#ifdef __APPLE__
    if (selected_language.empty())
        selected_language = Mac_Display_Language();
#endif
    setenv("LANGUAGE", selected_language.c_str(), 1);
#endif
}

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

std::string I18N_Get_Locale()
{
    std::string locale = selected_language;
    if (locale.empty()) {
#ifdef _WIN32
        wchar_t name[LOCALE_NAME_MAX_LENGTH];
        const int length = GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH);
        if (length > 1) {
            locale.assign(name, name + length - 1);
        }
#else
        if (const char* name = setlocale(LC_MESSAGES, nullptr)) {
            locale = name;
        }
#endif
    }

    const size_t suffix = locale.find_first_of(".@");
    if (suffix != std::string::npos) {
        locale.erase(suffix);
    }
    std::replace(locale.begin(), locale.end(), '-', '_');
    if (locale.empty() || locale == "C" || locale == "POSIX") {
        return "en";
    }
    return locale;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
