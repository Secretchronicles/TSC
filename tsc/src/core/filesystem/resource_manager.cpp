/***************************************************************************
 * resource_manager.cpp  -  Resource Manager
 *
 * Copyright © 2009 - 2011 Florian Richter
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

#if defined(_WIN32)
#include <windows.h>
#include <cstdlib>
#elif defined(__unix__)
#include <limits.h>
#endif

#include <algorithm>

#include "resource_manager.hpp"
#include "data_dir.hpp"
#include "filesystem.hpp"
#include "../property_helper.hpp"
#include "../errors.hpp"
#include "../global_basic.hpp"
#include "../../user/preferences.hpp"

using namespace std;

namespace errc = boost::system::errc;

namespace TSC {

void Normalize_Relative_Game_Asset_Path(std::string& name, [[maybe_unused]] const char* data_subdirectory)
{
    if (name.find('\\') == std::string::npos || name.front() == '/' || name.front() == '\\' ||
        (name.size() > 1 && name[1] == ':'))
        return;
#ifndef _WIN32
    // A backslash can also be a literal filename character on Unix.
    const auto directory = pResource_Manager ? pResource_Manager->Get_Game_Data_Directory()
                                             : ResourceManager().Get_Game_Data_Directory();
    boost::system::error_code error;
    if (boost::filesystem::is_regular_file(directory / data_subdirectory / utf8_to_path(name), error))
        return;
#endif
    std::replace(name.begin(), name.end(), '\\', '/');
}

/* *** *** *** *** *** *** ResourceManager *** *** *** *** *** *** *** *** *** *** *** */

ResourceManager::ResourceManager(void)
{
    init_directories();

    // Note ResourceManager is instanciated only once globally, therefore
    // printing this information here is fine.
    TSC_DEBUG_LOG("Game data directory: " << path_to_utf8(m_paths.game_data_dir) << "\n");
    TSC_DEBUG_LOG("User data directory: " << path_to_utf8(m_paths.user_data_dir) << "\n");
    TSC_DEBUG_LOG("User cache directory: " << path_to_utf8(m_paths.user_cache_dir) << "\n");
    TSC_DEBUG_LOG("User config directory: " << path_to_utf8(m_paths.user_config_dir) << "\n");
}

ResourceManager::~ResourceManager(void)
{

}

fs::path ResourceManager::Get_Game_Data_Directory()
{
    return m_paths.game_data_dir;
}

void ResourceManager::Init_User_Directory(void)
{
    // Create savegame directory
    if (!Dir_Exists(Get_User_Savegame_Directory())) {
        fs::create_directories(Get_User_Savegame_Directory());
    }
    // Create screenshot directory
    if (!Dir_Exists(Get_User_Screenshot_Directory())) {
        fs::create_directories(Get_User_Screenshot_Directory());
    }
    // Create level directory
    if (!Dir_Exists(Get_User_Level_Directory())) {
        fs::create_directories(Get_User_Level_Directory());
    }
    // Create world directory
    if (!Dir_Exists(Get_User_World_Directory())) {
        fs::create_directories(Get_User_World_Directory());
    }
    // Create campaign directory
    if (!Dir_Exists(Get_User_Campaign_Directory())) {
        fs::create_directories(Get_User_Campaign_Directory());
    }
    // Create scripting directory
    if (!Dir_Exists(Get_User_Scripting_Directory())) {
        fs::create_directories(Get_User_Scripting_Directory());
    }
    // Create config directory
    if (!Dir_Exists(m_paths.user_config_dir)) {
        fs::create_directories(m_paths.user_config_dir);
    }
}

fs::path ResourceManager::Get_Game_Pixmaps_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GAME_PIXMAPS_DIR);
}

fs::path ResourceManager::Get_Game_Pixmap(std::string pixmap)
{
    return Get_Game_Pixmaps_Directory() / utf8_to_path(pixmap);
}

fs::path ResourceManager::Get_User_Data_Directory()
{
    return m_paths.user_data_dir;
}

fs::path ResourceManager::Get_User_Level_Directory()
{
    return m_paths.user_data_dir / utf8_to_path(USER_LEVEL_DIR);
}

fs::path ResourceManager::Get_User_Level(std::string filename)
{
    return Get_User_Level_Directory() / utf8_to_path(filename);
}

fs::path ResourceManager::Get_User_World(std::string filename)
{
    return Get_User_World_Directory() / utf8_to_path(filename);
}

fs::path ResourceManager::Get_User_Pixmap(std::string pixmap)
{
    return Get_User_Pixmaps_Directory() / utf8_to_path("pixmaps") / utf8_to_path(pixmap);
}

fs::path ResourceManager::Get_User_Savegame_Directory()
{
    return m_paths.user_data_dir / utf8_to_path(USER_SAVEGAME_DIR);
}

fs::path ResourceManager::Get_User_Screenshot_Directory()
{
    return m_paths.user_data_dir / utf8_to_path(USER_SCREENSHOT_DIR);
}

fs::path ResourceManager::Get_User_Scripting_Directory()
{
    return m_paths.user_data_dir / utf8_to_path(USER_SCRIPTING_DIR);
}

fs::path ResourceManager::Get_User_World_Directory()
{
    return m_paths.user_data_dir / utf8_to_path(USER_WORLD_DIR);
}

fs::path ResourceManager::Get_User_Campaign_Directory()
{
    return m_paths.user_data_dir / utf8_to_path(USER_CAMPAIGN_DIR);
}

fs::path ResourceManager::Get_User_Imgcache_Directory()
{
    return m_paths.user_cache_dir / utf8_to_path(USER_IMGCACHE_DIR);
}

fs::path ResourceManager::Get_User_Pixmaps_Directory()
{
    // Earlier cache entries could mix dimensions when linked PNGs shared a cache key.
    const std::string resolution = int_to_string(pPreferences->m_video_screen_w) + "x" +
        int_to_string(pPreferences->m_video_screen_h) + "-rgba3";
    return Get_User_Imgcache_Directory() / utf8_to_path(resolution);
}

fs::path ResourceManager::Get_User_CEGUI_Logfile()
{
    return m_paths.user_cache_dir / utf8_to_path("cegui.log");
}

fs::path ResourceManager::Get_User_GameConsole_Logfile()
{
    return m_paths.user_cache_dir / path_to_utf8("gameconsole.log");
}

fs::path ResourceManager::Get_Game_Schema_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GAME_SCHEMA_DIR);
}

fs::path ResourceManager::Get_Game_Schema(std::string schema)
{
    return Get_Game_Schema_Directory() / utf8_to_path(schema);
}

fs::path ResourceManager::Get_Game_Level_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GAME_LEVEL_DIR);
}

fs::path ResourceManager::Get_Game_Level(std::string level)
{
    return Get_Game_Level_Directory() / utf8_to_path(level);
}

fs::path ResourceManager::Get_Game_Translation_Directory()
{
    // Local launchers use source assets and catalogs from the selected build.
#ifdef _WIN32
    const wchar_t* directory = _wgetenv(L"TSC_TRANSLATION_DIR");
    if (directory && *directory)
        return fs::path(directory);
#else
    const char* directory = getenv("TSC_TRANSLATION_DIR");
    if (directory && *directory)
        return utf8_to_path(directory);
#endif
    return m_paths.game_data_dir / utf8_to_path(GAME_TRANSLATION_DIR);
}

fs::path ResourceManager::Get_Game_Translation(std::string transname)
{
    return Get_Game_Translation_Directory() / utf8_to_path(transname);
}

fs::path ResourceManager::Get_Game_Sounds_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GAME_SOUNDS_DIR);
}

fs::path ResourceManager::Get_Game_Sound(std::string sound)
{
    return Get_Game_Sounds_Directory() / utf8_to_path(sound);
}

fs::path ResourceManager::Get_Game_Campaign_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GAME_CAMPAIGN_DIR);
}

fs::path ResourceManager::Get_Game_Campaign(std::string campaign)
{
    return Get_Game_Campaign_Directory() / utf8_to_path(campaign);
}

fs::path ResourceManager::Get_Game_Overworld_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GAME_OVERWORLD_DIR);
}

fs::path ResourceManager::Get_Game_Overworld(std::string overworld)
{
    return Get_Game_Overworld_Directory() / utf8_to_path(overworld);
}

fs::path ResourceManager::Get_Gui_Scheme_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GUI_SCHEME_DIR);
}

fs::path ResourceManager::Get_Gui_Imageset_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GUI_IMAGESET_DIR);
}

fs::path ResourceManager::Get_Gui_Font_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GUI_FONT_DIR);
}

fs::path ResourceManager::Get_Gui_LookNFeel_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GUI_LOOKNFEEL_DIR);
}

fs::path ResourceManager::Get_Gui_Layout_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GUI_LAYOUT_DIR);
}

fs::path ResourceManager::Get_Gui_XmlSchema_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GUI_XMLSCHEMA_DIR);
}


fs::path ResourceManager::Get_Game_Music_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GAME_MUSIC_DIR);
}

fs::path ResourceManager::Get_Game_Music(std::string music)
{
    return Get_Game_Music_Directory() / utf8_to_path(music);
}

fs::path ResourceManager::Get_Game_Editor_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GAME_EDITOR_DIR);
}

fs::path ResourceManager::Get_Game_Editor(std::string editor)
{
    return Get_Game_Editor_Directory() / utf8_to_path(editor);
}

fs::path ResourceManager::Get_Game_Scripting_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GAME_SCRIPTING_DIR);
}

fs::path ResourceManager::Get_Game_Scripting(std::string script)
{
    return Get_Game_Scripting_Directory() / utf8_to_path(script);
}

fs::path ResourceManager::Get_Game_Icon_Directory()
{
    return m_paths.game_data_dir / utf8_to_path(GAME_ICON_DIR);
}

fs::path ResourceManager::Get_Game_Icon(std::string icon)
{
    return Get_Game_Icon_Directory() / utf8_to_path(icon);
}

fs::path ResourceManager::Get_Preferences_File()
{
    return m_paths.user_config_dir / path_to_utf8("config.xml");
}

void ResourceManager::init_directories()
{
    ////////// The (usually unwritable) game data directory //////////
#ifdef _WIN32
    // build.bat runs from the build tree with the source data directory.
    const wchar_t* data_dir = _wgetenv(L"TSC_DATA_DIR");
    if (data_dir && *data_dir) {
        m_paths.game_data_dir = fs::path(data_dir);
    }
    else {
        wchar_t path_data[MAX_PATH];
        const auto length = GetModuleFileNameW(NULL, path_data, MAX_PATH);
        if (!length || length >= MAX_PATH)
            throw ConfigurationError("Failed to retrieve the executable's path from the Win32API!");
        m_paths.game_data_dir = fs::path(path_data).parent_path().parent_path() / L"share" / L"tsc";
    }

#else
    // The path configured at build time is the normal answer, but it is not
    // the only one: an AppImage mounts its whole /usr tree somewhere under
    // /tmp at runtime, so a compiled-in /usr/share/tsc does not exist there
    // and the game aborted while loading its CEGUI scheme. Determine_Game_Data_Dir
    // looks at $TSC_DATA_DIR, at the AppImage's $APPDIR and at the running
    // executable's own location before falling back to the compiled-in path.
    m_paths.game_data_dir = utf8_to_path(Determine_Game_Data_Dir(
        getenv("TSC_DATA_DIR"),
        getenv("APPDIR"),
        Running_Executable_Path(),
        INSTALL_PREFIX,
        INSTALL_DATADIR,
        [](const std::string& dir) -> bool {
            boost::system::error_code error;
            return fs::is_directory(utf8_to_path(dir), error);
        }));
#endif

    ////////// The (writeable) user directories //////////
#if defined(__APPLE__)
    const char* home = getenv("HOME");
    if (!home || !*home)
        throw ConfigurationError("$HOME environment variable is not set!");

    // Preserve the location used by existing Mac versions.
    const fs::path preferences_path = utf8_to_path(home) / "Library" / "Preferences" / "TSC";
    m_paths.user_data_dir = preferences_path;
    m_paths.user_cache_dir = preferences_path;
    m_paths.user_config_dir = preferences_path;
#elif defined(__unix__)
    m_paths.user_data_dir = xdg_get_directory("XDG_DATA_HOME", ".local/share") / utf8_to_path("tsc");
    m_paths.user_cache_dir = xdg_get_directory("XDG_CACHE_HOME", ".cache") / utf8_to_path("tsc");
    m_paths.user_config_dir = xdg_get_directory("XDG_CONFIG_HOME", ".config") / utf8_to_path("tsc");
#elif _WIN32
    wchar_t path_appdata[MAX_PATH + 1];

    // TODO: CSIDL_APPDATA has been deprecated with Windows Vista and upwards, and
    // has been replaced by FOLDERID_RoamingAppData (which is not available
    // on Windows XP). When dropping support for Windows XP, this should be changed.
    // See http://msdn.microsoft.com/en-us/library/windows/desktop/bb762181.aspx.
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, SHGFP_TYPE_CURRENT, path_appdata))) {
        cerr << "Error : Couldn't get Windows user data directory. Defaulting to ./data in the application directory." << endl;

        m_paths.user_data_dir = fs::current_path() / utf8_to_path("data");
        m_paths.user_cache_dir = fs::current_path() / utf8_to_path("data") / utf8_to_path("cache");
        m_paths.user_config_dir = fs::current_path() / utf8_to_path("data");
        return;
    }

    std::string str_path = ucs2_to_utf8(path_appdata);
    Convert_Path_Separators(str_path);
    fs::path app_path = utf8_to_path(str_path) / utf8_to_path("tsc");

    m_paths.user_data_dir = app_path;
    m_paths.user_cache_dir = app_path / utf8_to_path("cache");
    m_paths.user_config_dir = app_path;
#else
#error Dont know how to determine the user data directories on this platform!
#endif
}

#ifdef __unix__
fs::path ResourceManager::xdg_get_directory(const std::string& envvarname, const fs::path defaultpath)
{
    char* envval = NULL;
    envval = getenv(envvarname.c_str());

    if (envval)
        return utf8_to_path(envval); // Envionment variables are UTF-8 on Linux
    else {
        envval = NULL;
        envval = getenv("HOME");

        if (envval)
            return utf8_to_path(envval) / defaultpath;
        else
            throw (ConfigurationError("$HOME environment variable is not set!"));
    }
}
#endif

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

ResourceManager* pResource_Manager = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
