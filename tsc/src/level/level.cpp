/***************************************************************************
 * level.cpp  -  level handling class
 *
 * Copyright © 2003 - 2011 Florian Richter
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

#include "../core/math/random.hpp"
#include "../scripting/events/level_save_load_event.hpp"
#include <chrono>
#include <filesystem>
#include <future>
#include <memory>
#include "../video/loading_screen.hpp"
#include "../level/level.hpp"
#include "../objects/secret_area.hpp"
#include "level_settings.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level_editor.hpp"
#include "../gui/generic.hpp"
#include "level_loader.hpp"
#include "../core/game_core.hpp"
#include "../gui/menu.hpp"
#include "../gui/game_console.hpp"
#include "../user/preferences.hpp"
#include "../audio/audio.hpp"
#include "../level/level_player.hpp"
#include "../objects/jewel.hpp"
#include "../objects/light_source.hpp"
#include "../objects/level_exit.hpp"
#include "../input/replay.hpp"
#include "../input/keyboard.hpp"
#include "../input/mouse.hpp"
#include "../input/joystick.hpp"
#include "../user/savegame/save.hpp"
#include "../overworld/world_manager.hpp"
#include "../overworld/overworld.hpp"
#include "../enemies/army.hpp"
#include "../enemies/bat.hpp"
#include "../enemies/bosses/army_boss.hpp"
#include "../enemies/rokko.hpp"
#include "../enemies/krush.hpp"
#include "../enemies/furball.hpp"
#include "../enemies/flyon.hpp"
#include "../enemies/thromp.hpp"
#include "../enemies/eato.hpp"
#include "../enemies/gee.hpp"
#include "../enemies/spika.hpp"
#include "../enemies/static.hpp"
#include "../enemies/spikeball.hpp"
#include "../objects/powerups/powerup.hpp"
#include "../objects/powerups/lemon.hpp"
#include "../objects/enemystopper.hpp"
#include "../objects/spinbox.hpp"
#include "../objects/bonusbox.hpp"
#include "../objects/text_box.hpp"
#include "../objects/moving_platform.hpp"
#include "../video/renderer.hpp"
#include "../core/math/utilities.hpp"
#include "../core/i18n.hpp"
#include "../objects/path.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/filesystem/relative.hpp"
#include "../overworld/world_editor.hpp"
#include "../scripting/events/key_down_event.hpp"
#include "../scripting/objects/misc/mrb_timer.hpp"
#include "../core/global_basic.hpp"

using namespace std;

/* Function call order on level (un)loading
 * ========================================
 *
 * The following table gives a brief overview over which functions are
 * called when creating a level and which ones when loading or destroying
 * one.
 *
 * New level       | Loaded level
 * ================+================
 * operator new    | operator new
 * New()           | Load()
 * Init()          | Init()
 * - - - - - - - - + - - - - - - - -
 * Unload()        | Unload()
 * operator delete | operator delete
 *
 * The loading functions are called from the main event loop at core/game_core.cpp
 * in Handle_Generic_Game_Events() (events "new_level" and "load_level"). Note
 * that loading of the XML elements happens in Load(), so on adding features
 * to the level startup that happen for both new and loaded levels you want
 * to hook into Init(), otherwise choose the apropriate methods.
 */

namespace TSC {

/* *** *** *** *** *** Level *** *** *** *** *** *** *** *** *** *** *** *** */

Level::Level(void)
{
    m_delayed_unload = false;
    m_cheat_counter = 0.0f;

    m_mruby = NULL; // Initialized in Init()
    m_mruby_has_been_initialized = false;

    m_sprite_manager = new SpriteManager(*this);

    // Settings include the sunlight stored in the scene’s sprite manager.
    Reset_Settings();

    m_background_manager = new BackgroundManager();
    m_animation_manager = new AnimationManager();
    m_sprite_manager->Set_Animation_Manager(m_animation_manager);

    // add default gradient layer
    Background* gradient_background = new Background(m_sprite_manager);
    gradient_background->Set_Type(BG_GR_VER);
    gradient_background->m_pos_z = 0.0001f;
    m_background_manager->Add(gradient_background);
}

Level::~Level(void)
{
    Unload();

    // delete
    delete m_background_manager;
    m_sprite_manager->Set_Animation_Manager(nullptr);
    delete m_animation_manager;
    delete m_sprite_manager;
}

bool Level::New(std::string levelname)
{
    Unload();

    string_trim(levelname, ' ');
    fs::path filename = utf8_to_path(levelname);

    fs::ifstream ifs;

    // if no name is given create name
    if (filename.empty()) {
        unsigned int i = 1;

        // search for a not existing file
        while (true) {
            // set name
            filename = pResource_Manager->Get_User_Level("new_" + int_to_string(i));
            // try to open the file
            ifs.open(filename, ios::in);

            // found unused name
            if (!ifs.is_open()) {
                break;
            }

            // stop on 99
            if (i > 99) {
                return false;
            }

            ifs.close();
            i++;
        }
    }
    else {
        // set file type
        if (filename.extension() != fs::path(".tsclvl"))
            filename.replace_extension(".tsclvl");

        // set user directory, creating an absolute path if necessary
        filename = fs::absolute(filename, pResource_Manager->Get_User_Level_Directory());
    }

    // open file
    ifs.open(filename, ios::in);

    // level doesn't exist
    if (!ifs) {
        TSC_DEBUG_LOG("Created new level: " << path_to_utf8(filename) << "\n");
        // set filename
        m_level_filename = filename;
        m_engine_version = level_engine_version;

        return true;
    }

    // level already exists
    ifs.close();

    return false;
}

namespace {

class LevelLoadingDisplay {
public:
    LevelLoadingDisplay()
    {
        auto* system = CEGUI::System::getSingletonPtr();
        m_can_display = pVideo && pVideo->mp_window->isOpen() && pRenderer &&
            system && system->getDefaultGUIContext().getRootWindow() &&
            !Loading_Screen_Active();
    }

    ~LevelLoadingDisplay()
    {
        if (m_visible) {
            Loading_Screen_Exit();
        }
    }

    void Update()
    {
        if (!m_can_display || game_exit) {
            return;
        }

        const auto now = std::chrono::steady_clock::now();
        if (now - m_last_update < std::chrono::milliseconds(32)) {
            return;
        }
        m_last_update = now;

        // Keep the OS window responsive without dispatching gameplay inputs
        // while the next level is only partially built.
        for (int i = 0; i < 64; ++i) {
            const auto event = pVideo->PollEvent();
            if (!event) {
                break;
            }
            if (event->is<sf::Event::Closed>()) {
                game_exit = true;
                return;
            }
        }

        if (!m_visible && now - m_started >= std::chrono::milliseconds(150)) {
            Loading_Screen_Init(false);
            m_visible = true;
            Loading_Screen_Draw_Text(_("Loading level…"));
        }
        else if (m_visible) {
            Loading_Screen_Draw();
        }
    }

private:
    bool m_can_display = false;
    bool m_visible = false;
    const std::chrono::steady_clock::time_point m_started = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point m_last_update = m_started;
};

}

bool Level::Is_Level_Object_Element(const CEGUI::String& element)
{
    return element == "information" || element == "settings" || element == "background" ||
        element == "music" || element == "player" || LevelLoader::Is_Object_Tag(element.c_str());
}

namespace {

struct LevelFileStamp {
    std::filesystem::file_time_type modified;
    std::uintmax_t bytes;

    bool operator==(const LevelFileStamp& other) const
    {
        return modified == other.modified && bytes == other.bytes;
    }
};

std::optional<LevelFileStamp> Get_Level_File_Stamp(const fs::path& filename)
{
    const auto path = std::filesystem::u8path(path_to_utf8(filename));
    std::error_code error;
    const auto modified = std::filesystem::last_write_time(path, error);
    if (error)
        return {};
    const auto bytes = std::filesystem::file_size(path, error);
    if (error)
        return {};
    return LevelFileStamp{modified, bytes};
}

struct CachedLevelSource {
    fs::path filename;
    LevelFileStamp stamp;
    LevelLoader::Source source;
};

struct LevelSourceCache {
    std::optional<CachedLevelSource> loaded;
    std::optional<CachedLevelSource> prefetched;
    fs::path pending_filename;
    std::future<std::optional<CachedLevelSource>> pending;

    void Collect()
    {
        if (pending.valid() && pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            prefetched = pending.get();
    }
};

LevelSourceCache& Get_Level_Source_Cache()
{
    static LevelSourceCache cache;
    return cache;
}

bool Is_Level_File(const fs::path& filename)
{
    return filename.extension() == ".tsclvl" || filename.extension() == ".smclvl";
}

bool Matches_Source(const std::optional<CachedLevelSource>& source, const fs::path& filename,
                    const std::optional<LevelFileStamp>& stamp)
{
    return source && stamp && source->filename == filename && source->stamp == *stamp;
}

}

bool Level::Preload_Source(const fs::path& filename)
{
    if (!Is_Level_File(filename))
        return true;

    auto& cache = Get_Level_Source_Cache();
    cache.Collect();
    const auto key = fs::absolute(filename).lexically_normal();
    if (cache.pending.valid())
        return cache.pending_filename == key;

    const auto stamp = Get_Level_File_Stamp(key);
    if (!stamp || Matches_Source(cache.loaded, key, stamp) || Matches_Source(cache.prefetched, key, stamp))
        return true;

    try {
        cache.pending = std::async(std::launch::async, [key, stamp = *stamp]() -> std::optional<CachedLevelSource> {
            try {
                auto source = LevelLoader::Read_Source(key);
                if (Get_Level_File_Stamp(key) == stamp)
                    return CachedLevelSource{key, stamp, std::move(source)};
            }
            catch (...) {
                // A failed preload must leave normal level loading available.
            }
            return {};
        });
        cache.pending_filename = key;
    }
    catch (const std::system_error&) {
        // Normal loading can still proceed without a background worker.
    }
    return true;
}

Level* Level::Load_From_File(fs::path filename, const std::string& embedded_source)
{
    if (filename.empty())
        throw(InvalidLevelError("Empty level filename!"));
    if (embedded_source.empty() && !File_Exists(filename)) {
        std::string msg = "Level file not found: " + path_to_utf8(filename);
        throw (InvalidLevelError(msg));
    }

    LevelLoadingDisplay display;
    LevelLoader loader([&display] { display.Update(); });

    // supported level format
    if (!Is_Level_File(filename)) {
        gp_hud->Set_Text(_("Unsupported Level format : ") + (const std::string)path_to_utf8(filename));
        return NULL;
    }

    if (!embedded_source.empty()) {
        loader.Parse_Text(filename, embedded_source);
    }
    else {
        auto& cache = Get_Level_Source_Cache();
        cache.Collect();
        const auto cache_key = fs::absolute(filename).lexically_normal();
        const auto stamp = Get_Level_File_Stamp(cache_key);

        if (Matches_Source(cache.loaded, cache_key, stamp)) {
            loader.Load_Source(filename, cache.loaded->source);
            TSC_DEBUG_LOG("Reused parsed level source: " << path_to_utf8(filename) << "\n");
        }
        else if (Matches_Source(cache.prefetched, cache_key, stamp)) {
            loader.Load_Source(filename, cache.prefetched->source);
            cache.loaded = std::move(cache.prefetched);
            cache.prefetched.reset();
            TSC_DEBUG_LOG("Loaded prefetched level source: " << path_to_utf8(filename) << "\n");
        }
        else {
            LevelLoader::Source source;
            loader.parse_file(filename, stamp ? &source : nullptr);
            if (stamp && stamp == Get_Level_File_Stamp(cache_key))
                cache.loaded = CachedLevelSource{cache_key, *stamp, std::move(source)};
            else
                cache.loaded.reset();
        }
    }

    auto p_level = loader.Take_Level();

    // FIXME: Move this into LevelLoader::on_end_document()
    /* late initialization
     * needed to create links to other objects
    */
    for (SpriteList::iterator itr = p_level->m_sprite_manager->objects.begin(); itr != p_level->m_sprite_manager->objects.end(); ++itr) {
        Sprite* obj = (*itr);

        if (obj->m_authored_tag > 0 && obj->m_authored_part > 0)
            p_level->m_authored_object_keys.emplace(obj->m_authored_tag, obj->m_authored_part);
        obj->Init_Links();
        display.Update();
    }

    TSC_DEBUG_LOG("Loaded level: " << path_to_utf8(p_level->m_level_filename) << "\n");

    return p_level.release();
}

void Level::Unload(bool delayed /* = false */)
{
    if (delayed) {
        m_delayed_unload = true;
        return;
    }
    else {
        m_delayed_unload = false;
    }

    if (pActive_Camera && pActive_Camera->m_sprite_manager == m_sprite_manager)
        pActive_Camera->Stop_Editor_Path_Preview();

    m_scene_values.clear();
    m_ambient_light = 1.0f;
    m_lights = {};
    m_flashlight_capacity = 0;
    m_flashlight_key_held = false;
    m_pending_flashlight_config.reset();
    m_pending_runtime_settings.reset();
    Set_Gravity_Scale(1.0f);
    m_camera_zoom = 1.0f;

    // Drop effects while the sprite manager and script interpreter are still alive.
    m_animation_manager->Delete_All();

    // not loaded
    if (!Is_Loaded()) {
        return;
    }

    // delete backgrounds
    m_background_manager->Delete_All();

    // add default gradient layer
    Background* gradient_background = new Background(m_sprite_manager);
    gradient_background->Set_Type(BG_GR_VER);
    gradient_background->m_pos_z = 0.0001f;
    m_background_manager->Add(gradient_background);

    // reset music
    m_musicfile.clear();
    m_valid_music = false;

    m_author.clear();
    m_version.clear();

    // no version
    m_engine_version = -1;

    TSC_DEBUG_LOG("Unloaded level: " << path_to_utf8(m_level_filename) << "\n");
    m_level_filename.clear();
    m_authored_source.clear();
    m_authored_object_keys.clear();

    Reset_Settings();

    gp_game_console->Hide();
    /* Shutdown the mruby interpreter. The menu level (the one shown on the
     * startup screen) has not been Init()ialized and hence has no mruby
     * interpreter attached. Therefore we need to check the existance
     * of the mruby interpreter here. */
    delete m_mruby;
    m_mruby = nullptr;
    m_mruby_has_been_initialized = false;
    m_pending_script_state.reset();

    /* delete sprites
     * do this at last
    */
    m_sprite_manager->Delete_All();
}

void Level::Build_Save_Document(xmlpp::Document& doc, time_t saved_at)
{
    if (pActive_Camera && pActive_Camera->m_sprite_manager == m_sprite_manager)
        pActive_Camera->Stop_Editor_Path_Preview();

    xmlpp::Element* p_root = doc.create_root_node("level");
    xmlpp::Element* p_node = NULL;

    // <information>
#ifdef USE_LIBXMLPP3
    p_node = p_root->add_child_element("information");
#else
    p_node = p_root->add_child("information");
#endif
    Add_Property(p_node, "game_version", int_to_string(TSC_VERSION_MAJOR) + "." + int_to_string(TSC_VERSION_MINOR) + "." + int_to_string(TSC_VERSION_PATCH));
    Add_Property(p_node, "engine_version", level_engine_version);
    Add_Property(p_node, "save_time", static_cast<uint64_t>(saved_at));
    // </information>

    // <settings>
#ifdef USE_LIBXMLPP3
    p_node = p_root->add_child_element("settings");
#else
    p_node = p_root->add_child("settings");
#endif
    Add_Property(p_node, "lvl_author", m_author);
    Add_Property(p_node, "lvl_version", m_version);
    Add_Property(p_node, "lvl_music", Get_Music_Filename().generic_string());
    if (m_music_volume_percent != 100)
        Add_Property(p_node, "lvl_music_volume", m_music_volume_percent);
    if (m_authored_ambient_light != 1.0f)
        Add_Property(p_node, "lvl_ambient_light", m_authored_ambient_light);
    if (m_authored_sun.strength > 0.0f) {
        Add_Property(p_node, "lvl_sun_angle", m_authored_sun.angle);
        Add_Property(p_node, "lvl_sun_strength", m_authored_sun.strength);
    }
    Add_Property(p_node, "lvl_description", m_description);
    Add_Property(p_node, "lvl_difficulty", static_cast<int>(m_difficulty));
    Add_Property(p_node, "lvl_land_type", Get_Level_Land_Type_Name(m_land_type));
    Add_Property(p_node, "cam_limit_x", static_cast<int>(m_camera_limits.m_x));
    Add_Property(p_node, "cam_limit_y", static_cast<int>(m_camera_limits.m_y));
    Add_Property(p_node, "cam_limit_w", static_cast<int>(m_camera_limits.m_w));
    Add_Property(p_node, "cam_limit_h", static_cast<int>(m_camera_limits.m_h));
    Add_Property(p_node, "cam_fixed_hor_vel", m_fixed_camera_hor_vel);
    Add_Property(p_node, "unload_after_exit", m_unload_after_exit ? 1 : 0);
    for (std::size_t i = 0; i < m_course_clear_thresholds.size(); ++i) {
        if (m_course_clear_thresholds[i] >= 0)
            Add_Property(p_node, Course_Clear_Threshold_Key(i), m_course_clear_thresholds[i]);
    }
    // </settings>

    // backgrounds
    vector<Background*>::iterator iter;
    for (iter=m_background_manager->objects.begin(); iter != m_background_manager->objects.end(); iter++)
        (*iter)->Save_To_XML_Node(p_root);

    // <player>
#ifdef USE_LIBXMLPP3
    p_node = p_root->add_child_element("player");
#else
    p_node = p_root->add_child("player");
#endif
    Add_Property(p_node, "posx", static_cast<int>(pLevel_Player->m_start_pos_x));
    Add_Property(p_node, "posy", static_cast<int>(pLevel_Player->m_start_pos_y));
    Add_Property(p_node, "direction", Get_Direction_Name(pLevel_Player->m_start_direction));
    // </player>

    SpriteList::iterator iter2;
    for (iter2=m_sprite_manager->objects.begin(); iter2 != m_sprite_manager->objects.end(); iter2++) {
        Sprite* p_obj = *iter2;

        // skip spawned and destroyed objects
        if (p_obj->m_spawned || p_obj->m_auto_destroy)
            continue;

        // save to XML node
        p_obj->Save_To_XML_Node(p_root);
    }

    // MRuby script code
    // <script>
#ifdef USE_LIBXMLPP3
    p_node = p_root->add_child_element("script");
    p_node->add_child_text(m_script);
#else
    p_node = p_root->add_child("script");
    p_node->add_child_text(m_script);
#endif
    // </script>
}

std::string Level::Serialize_For_Backup()
{
    xmlpp::Document doc;
    // Keep comparisons stable across repeated snapshots of the same edits.
    Build_Save_Document(doc, m_last_saved);
    return doc.write_to_string_formatted();
}

fs::path Level::Save_To_File(fs::path filename /* = fs::path() */)
{
    xmlpp::Document doc;
    Build_Save_Document(doc, time(NULL));
    // Write to file (raises xmlpp::exception on write error)
    doc.write_to_file_formatted(Glib::filename_from_utf8(path_to_utf8(filename)));
    m_authored_source = doc.write_to_string_formatted();
    LevelLoader::Refresh_Authored_Object_Keys(*this, filename);
    TSC_DEBUG_LOG("Wrote level file '" << path_to_utf8(filename) << "'.\n");

    return filename;
}

// TODO: Merge Save() with Save_To_File() after ENABLE_NEW_LOADER
// is the only variant?
bool Level::Save(void)
{
    const auto show_result = [](const std::string& text) {
        if (pLevel_Editor && pLevel_Editor->m_enabled)
            pLevel_Editor->Show_Status_Message(text);
        else
            gp_hud->Set_Text(text);
    };

    const fs::path directory = pResource_Manager->Get_User_Level_Directory();
    const bool user_level = m_level_filename.parent_path() == directory;
    fs::path tsc_level_filename = directory / m_level_filename.filename();
    tsc_level_filename.replace_extension(".tsclvl");

    if (!user_level && File_Exists(tsc_level_filename)
        && !Box_Question(_("Replace your existing copy of this level?"))) {
        return false;
    }

    try {
        Save_To_File(tsc_level_filename);
    }
    catch (xmlpp::exception& e) {
        cerr << "Error: Couldn't save level file: " << e.what() << endl;
        cerr << "Is the file read-only?" << endl;
        show_result(_("Couldn't save level ") + path_to_utf8(m_level_filename));

        // Abort
        return false;
    }

    if (user_level && m_level_filename.extension() == ".smclvl" && fs::exists(m_level_filename)) {
        fs::remove(m_level_filename);
    }
    m_level_filename = tsc_level_filename;

    pAudio->Play_Sound("editor/save.ogg");
    show_result(_("Level ") + path_to_utf8(Trim_Filename(m_level_filename, false, false)) + _(" saved"));
    return true;
}

void Level::Delete(void)
{
    fs::remove(m_level_filename);
    Unload();
}

void Level::Reset_Settings(void)
{
    // no engine version
    m_engine_version = -1;
    m_last_saved = 0;
    m_author.clear();
    m_version.clear();

    Set_Authored_Ambient_Light(1.0f);
    Set_Authored_Sun_Light(45.0f, 0.0f);

    // set default music
    Set_Music_Volume(100);
    Set_Music(pResource_Manager->Get_Game_Music(LEVEL_DEFAULT_MUSIC));

    m_description.clear();
    m_difficulty = 0;
    m_land_type = LLT_UNDEFINED;

    // player
    m_player_start_pos_x = LevelPlayer::m_default_pos_x;
    m_player_start_pos_y = LevelPlayer::m_default_pos_y;
    m_player_start_direction = DIR_RIGHT;

    // camera
    m_camera_limits = Camera::m_default_limits;
    m_fixed_camera_hor_vel = 0.0f;

    // unload after exit
    m_unload_after_exit = false;
    m_course_clear_thresholds = no_course_clear_thresholds;

    // MRuby script code
    m_script = std::string();
    m_boss_health.reset();
    m_script_drawings.clear();
}

void Level::Init(bool apply_pending_script_state)
{
    // if not loaded
    if (!Is_Loaded()) {
        return;
    }

    // player position
    pLevel_Player->Set_Pos(m_player_start_pos_x, m_player_start_pos_y, true);
    // player direction
    pLevel_Player->Set_Direction(m_player_start_direction, true);
    // player reset
    pLevel_Player->Reset(false);

    // pre-update animations
    for (SpriteList::iterator itr = m_sprite_manager->objects.begin(); itr != m_sprite_manager->objects.end(); ++itr) {
        Sprite* obj = (*itr);

        if (auto* emitter = dynamic_cast<ParticleEmitter*>(obj)) {
            emitter->Pre_Update();
        }
    }

    /* For unknown reasons, Init() is public. And for even more
     * unknown reasons, it is called from the outside at some totally
     * unfitting places such as when returning from a sublevel or
     * ending a scene. We do NOT want to reload all the scripting
     * stuff in such a case, but rather continue where we left off.
     * This is a HACK. It should be removed when Init() is made private as it
     * should be with regard to the secrecy principle of OOP. */
    if (!m_mruby_has_been_initialized) {
        Reinitialize_MRuby_Interpreter();
        m_mruby_has_been_initialized = true;
    }
    if (m_pending_runtime_settings) {
        const auto& settings = *m_pending_runtime_settings;
        Set_Gravity_Scale(settings.gravity_scale);
        m_ambient_light = settings.ambient_light;
        m_camera_zoom = settings.camera_zoom;
        m_sprite_manager->Set_Sun_Light(settings.sun);
        m_lights = settings.lights;
        m_pending_runtime_settings.reset();
    }
    if (m_pending_flashlight_config) {
        m_flashlight_capacity = m_pending_flashlight_config->capacity;
        m_flashlight_range = m_pending_flashlight_config->range;
        m_pending_flashlight_config.reset();
    }
    if (apply_pending_script_state && m_pending_script_state) {
        auto script_state = std::move(*m_pending_script_state);
        m_pending_script_state.reset();
        Restore_Script_State(std::move(script_state), false);
    }
}

std::string Level::Get_Level_Name() const
{
    return path_to_utf8(Trim_Filename(m_level_filename, false, false));
}

void Level::Set_Sprite_Manager(void)
{
    pMouseCursor->Set_Editor_Sprite_Manager(m_sprite_manager);
    pLevel_Editor->Set_Level(this);
    // camera
    pLevel_Manager->m_camera->Set_Sprite_Manager(m_sprite_manager);
    pLevel_Manager->m_camera->Set_Limits(m_camera_limits);
    pLevel_Manager->m_camera->m_fixed_hor_vel = m_fixed_camera_hor_vel;

    m_sprite_manager->Set_Scene_Player(pLevel_Player);
}

void Level::Enter(const GameMode old_mode /* = MODE_NOTHING */)
{
    // if not loaded
    if (!Is_Loaded()) {
        return;
    }

    const bool resuming = old_mode == MODE_MENU && pActive_Camera == pLevel_Manager->m_camera &&
                          pActive_Camera->m_sprite_manager == m_sprite_manager;
    Set_Sprite_Manager();
    // set active camera
    pActive_Camera = pLevel_Manager->m_camera;
    // set active player
    pActive_Player = pLevel_Player;

    // The camera, editor, player and animation manager now all use this level.
    pLevel_Manager->Release_Unloaded_Levels();

    // disable world editor
    pWorld_Editor->Disable();

    // set editor enabled state
    // FIXME: Duplicates the information in pLevel_Editor->m_enabled (set in Level::Enter())
    editor_enabled = pLevel_Editor->m_enabled;

    if (pLevel_Editor->m_enabled) {
        pMouseCursor->Set_Active(true);
    }

    // Keep the camera where it was when the level was paused.
    if (pLevel_Editor->m_enabled) {
        pActive_Camera->Update_Position();
    }
    else if (!resuming) {
        pLevel_Manager->m_camera->Center();
    }

    // Continue timers
    Continue_All_Timers();

    // play music
    if (m_valid_music) {
        Play_Music(false, 1000);
    }
    else if (pAudio->m_music_enabled) {
        cerr << "Warning : Music file not found: " << path_to_utf8(pActive_Level->m_musicfile) << endl;
    }

    // reset speed factor
    pFramerate->Reset();

    // Show HUD
    gp_hud->Show();
}

void Level::Leave(const GameMode next_mode /* = MODE_NOTHING */)
{
    // if not in level mode
    if (Game_Mode != MODE_LEVEL) {
        return;
    }

    Pause_All_Timers();

    // The pause menu draws the level through this camera.
    if (next_mode != MODE_MENU)
        pLevel_Manager->m_camera->Reset_Limits();
    pLevel_Manager->m_camera->m_fixed_hor_vel = 0.0f;

    // reset mouse
    pMouseCursor->Reset(false);

    // A level-to-level transition may fail. Retire this level only after
    // the level manager has a replacement ready.
    if (next_mode == MODE_LEVEL)
        return;
    // if new mode: it should play different music
    else if (next_mode != MODE_MENU && next_mode != MODE_LEVEL_SETTINGS) {
        // fade out music
        pAudio->Fadeout_Music(1000);
    }

    pJoystick->Reset_keys();

    pLevel_Editor->Disable();
    editor_enabled = false;

    gp_hud->Hide();
}

namespace {
constexpr char flashlight_battery_key[] = "tsc:flashlight_battery_us";
constexpr char flashlight_on_key[] = "tsc:flashlight_on";
}

void Level::Enable_Flashlight(float seconds, float range)
{
    m_flashlight_capacity = static_cast<std::int64_t>(seconds * 1000000.0);
    m_flashlight_range = range;
    m_scene_values.try_emplace(flashlight_battery_key, m_flashlight_capacity);
}

void Level::Dismiss_Secret_Area_Messages()
{
    for (auto* object : m_sprite_manager->objects) {
        if (auto* area = dynamic_cast<SecretArea*>(object))
            area->Dismiss_Message();
    }
}

void Level::Set_Boss_Health(std::optional<float> health)
{
    if (m_boss_health == health)
        return;

    m_boss_health = health;
    if (Game_Mode == MODE_LEVEL && pActive_Level == this && gp_hud)
        gp_hud->Set_Boss_Health(health);
}

float Level::Get_Gravity_Scale() const
{
    return m_sprite_manager->Get_Gravity_Scale();
}

void Level::Set_Gravity_Scale(float scale)
{
    m_sprite_manager->Set_Gravity_Scale(scale);
}

std::optional<Level::RuntimeSettings> Level::Get_Runtime_Settings() const
{
    if (m_pending_runtime_settings)
        return m_pending_runtime_settings;
    if (m_mruby_has_been_initialized)
        return RuntimeSettings{Get_Gravity_Scale(), m_ambient_light, m_camera_zoom, Get_Sun_Light(), m_lights};
    return std::nullopt;
}

void Level::Restore_Runtime_Settings(std::optional<RuntimeSettings> settings)
{
    // Apply after script defaults and before the save-load callbacks.
    m_pending_runtime_settings = std::move(settings);
}

std::optional<Level::FlashlightConfig> Level::Get_Flashlight_Config() const
{
    if (m_pending_flashlight_config)
        return m_pending_flashlight_config;
    if (m_flashlight_capacity > 0)
        return FlashlightConfig{m_flashlight_capacity, m_flashlight_range};
    return std::nullopt;
}

void Level::Restore_Flashlight_Config(std::optional<FlashlightConfig> config)
{
    // Apply after the level script has had a chance to set its defaults.
    m_pending_flashlight_config = config;
}

std::int64_t Level::Get_Flashlight_Battery() const
{
    const auto battery = m_scene_values.find(flashlight_battery_key);
    return battery == m_scene_values.end() ? m_flashlight_capacity
        : std::clamp(battery->second, std::int64_t{0}, m_flashlight_capacity);
}

FlashlightBeam Level::Get_Flashlight_Beam() const
{
    if (!m_scene_values.count(flashlight_on_key) || Get_Flashlight_Battery() == 0 || !pLevel_Player || !pLevel_Player->m_active ||
        pLevel_Player->m_alex_type == ALEX_DEAD || pLevel_Player->Get_Warping())
        return {};
    const auto& player = pLevel_Player->m_col_rect;
    return {player.m_x + player.m_w * 0.5f, player.m_y + player.m_h * 0.35f,
        m_flashlight_range, pLevel_Player->m_direction == DIR_LEFT ? -1.0f : 1.0f};
}

void Level::Update_Flashlight()
{
    if (m_flashlight_capacity <= 0)
        return;

    auto beam = Get_Flashlight_Beam();
    if (beam.range > 0) {
        const auto elapsed = static_cast<std::int64_t>(
            pFramerate->m_speed_factor * (1000000.0 / speedfactor_fps));
        const auto remaining = std::max(std::int64_t{0}, Get_Flashlight_Battery() - elapsed);
        m_scene_values[flashlight_battery_key] = remaining;
        if (remaining == 0) {
            m_scene_values.erase(flashlight_on_key);
            beam = {};
            gp_hud->Set_Text(_("Flashlight battery empty"));
        }
    }

    for (auto* object : m_sprite_manager->objects) {
        if (auto* bat = dynamic_cast<Bat*>(object)) {
            const auto& bounds = bat->m_col_rect;
            bat->Set_Flashlight_Exposure(beam.Contains(bounds.m_x + bounds.m_w * 0.5f,
                bounds.m_y + bounds.m_h * 0.5f));
        }
    }
}

void Level::Update(void)
{
    if (m_delayed_unload) {
        Unload();
        return;
    }

    if (!m_next_level_filename.empty()) {
        // TODO: This should NOT be in Level::Update()!
        // Level changing belongs to the game loop or so!
        throw (NotImplementedError("Cannot load next level yet!"));
        //Load( path_to_utf8(m_next_level_filename) );
    }

    // if level-editor is not active
    if (!editor_level_enabled) {
        // backgrounds
        for (vector<Background*>::iterator itr = m_background_manager->objects.begin(); itr != m_background_manager->objects.end(); ++itr) {
            (*itr)->Update();
        }

        Update_Flashlight();

        // objects
        m_sprite_manager->Update_Items();
        // animations
        m_animation_manager->Update();

        // Scripted timers (if an MRuby interpreter is there)
        if (m_mruby)
            m_mruby->Evaluate_Timer_Callbacks();
    }
    // if level-editor enabled
    else {
        // only update particle emitters
        for (SpriteList::iterator itr = m_sprite_manager->objects.begin(); itr != m_sprite_manager->objects.end(); ++itr) {
            Sprite* obj = (*itr);

            if (auto* emitter = dynamic_cast<ParticleEmitter*>(obj)) {
                emitter->Update();
            }
        }
    }
}

void Level::Update_Late(void)
{
    // if leveleditor is not active
    if (!editor_level_enabled) {
        // objects
        m_sprite_manager->Update_Items_Late();
    }
}

void Level::Draw_Layer_1(LevelDrawType type /* = LVL_DRAW */)
{
    // with background
    if (type != LVL_DRAW_NO_BG) {
        for (vector<Background*>::iterator itr = m_background_manager->objects.begin(); itr != m_background_manager->objects.end(); ++itr) {
            (*itr)->Draw();
        }
    }

    // only background
    if (type == LVL_DRAW_BG) {
        return;
    }

    // Objects
    m_sprite_manager->Draw_Items();
    // Animations
    m_animation_manager->Draw();
}

void Level::Set_Authored_Ambient_Light(float brightness)
{
    m_authored_ambient_light = std::isfinite(brightness) ? std::clamp(brightness, 0.0f, 1.0f) : 1.0f;
    m_ambient_light = m_authored_ambient_light;
}

SunLight Level::Get_Sun_Light() const
{
    return m_sprite_manager->Get_Sun_Light();
}

void Level::Set_Sun_Light(float angle, float strength)
{
    angle = std::isfinite(angle) ? std::fmod(angle, 360.0f) : 45.0f;
    if (angle < 0.0f)
        angle += 360.0f;
    strength = std::isfinite(strength) ? std::clamp(strength, 0.0f, 1.0f) : 0.0f;
    m_sprite_manager->Set_Sun_Light({angle, strength});
}

void Level::Set_Authored_Sun_Light(float angle, float strength)
{
    Set_Sun_Light(angle, strength);
    m_authored_sun = Get_Sun_Light();
}

LevelLights Level::Get_Visible_Lights(const GLRect& view) const
{
    LevelLights lights{};
    auto slot = lights.begin();
    const auto add_if_visible = [&](const LevelLight& light) {
        if (light.radius > 0.0f && light.strength > 0.0f && slot != lights.end() &&
            view.Intersects(GLRect(light.x - light.radius, light.y - light.radius,
                light.radius * 2.0f, light.radius * 2.0f)))
            *slot++ = light;
    };
    for (const auto& light : m_lights)
        add_if_visible(light);
    for (const auto* sprite : m_sprite_manager->objects) {
        if (slot == lights.end())
            break;
        if (const auto* source = dynamic_cast<const LightSource*>(sprite))
            add_if_visible(source->Get_Light());
    }
    return lights;
}

void Level::Draw_Lighting() const
{
    if (editor_enabled || m_ambient_light >= 1.0f)
        return;

    const auto view = pActive_Camera->Get_View_Rect();
    pRenderer->Add(new LevelLightingRequest(view, m_ambient_light, Get_Visible_Lights(view),
        Get_Flashlight_Beam()));
}

void Level::Draw_Layer_2(LevelDrawType type /* = LVL_DRAW */)
{
    // only background
    if (type == LVL_DRAW_BG) {
        return;
    }

    // ghost
    if (pLevel_Player->m_alex_type == ALEX_GHOST) {
        // create request
        RectRequest* request = new RectRequest();

        Color color = Color(0.5f, 0.5f, 0.5f, 0.3f);

        // fade alpha in
        if (pLevel_Player->m_ghost_time > 220) {
            color.alpha = static_cast<uint8_t>(color.alpha * ((-pLevel_Player->m_ghost_time + 320) * 0.01f));
        }
        // fade alpha out
        else if (pLevel_Player->m_ghost_time < 100) {
            color.alpha = static_cast<uint8_t>(color.alpha * (pLevel_Player->m_ghost_time * 0.01f));
        }

        pVideo->Draw_Rect(0, 0, static_cast<float>(game_res_w), static_cast<float>(game_res_h), 0.12f, &color, request);

        request->m_combine_type = GL_MODULATE;

        request->m_combine_color[0] = 0.9f;
        request->m_combine_color[1] = 0.6f;
        request->m_combine_color[2] = 0.8f;

        // add request
        pRenderer->Add(request);
    }

    if (Game_Mode == MODE_LEVEL && !editor_enabled) {
        Draw_Lighting();
        if (m_flashlight_capacity > 0) {
            const float width = 72.0f;
            const float charge = static_cast<float>(Get_Flashlight_Battery()) / m_flashlight_capacity;
            const Color outline(0.15f, 0.15f, 0.15f, 0.9f);
            const Color battery(0.95f, 0.78f, 0.24f, 0.95f);
            pVideo->Draw_Rect(12, game_res_h - 18, width + 4, 10, 0.75f, &outline);
            if (charge > 0)
                pVideo->Draw_Rect(14, game_res_h - 16, width * charge, 6, 0.751f, &battery);
        }
        for (const auto& [slot, drawing] : m_script_drawings) {
            const float z = 0.6f + slot * 0.001f;
            const float offset_x = drawing.world_coordinates ? pActive_Camera->m_x : 0.0f;
            const float offset_y = drawing.world_coordinates ? pActive_Camera->m_y : 0.0f;
            if (const auto* rect = std::get_if<GLRect>(&drawing.shape)) {
                pVideo->Draw_Rect(rect->m_x - offset_x, rect->m_y - offset_y,
                    rect->m_w, rect->m_h, z, &drawing.color);
            }
            else {
                const auto& line = std::get<GLLine>(drawing.shape);
                pVideo->Draw_Line(line.m_x1 - offset_x, line.m_y1 - offset_y,
                    line.m_x2 - offset_x, line.m_y2 - offset_y, z, &drawing.color);
            }
        }
    }
}

void Level::Process_Input(void)
{
    if (Get_Level_Replay().Enabled())
        return;

    // Omega Mode
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::O) && sf::Keyboard::isKeyPressed(sf::Keyboard::Key::M) && !editor_enabled) {
        if (m_cheat_counter > 50.0f) {
            if (pLevel_Player->m_omega_mode) {
                gp_hud->Set_Text(_("Omega Mode disabled"));
                pLevel_Player->m_omega_mode = false;
            }
            else {
                gp_hud->Set_Text(_("Omega Mode enabled"));
                pLevel_Player->m_omega_mode = true;
            }
            m_cheat_counter = 0.0f;
        }
        else {
            m_cheat_counter += pFramerate->m_speed_factor;
        }
    }
    // Set Small state
    else if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::K) && sf::Keyboard::isKeyPressed(sf::Keyboard::Key::I) && sf::Keyboard::isKeyPressed(sf::Keyboard::Key::D) && !editor_enabled) {
        gp_hud->Set_Text(_("Kid cheat activated"));
        pLevel_Player->Set_Type(ALEX_SMALL, false);
    }
}

void Level::Handle_Gameplay_Input(InputIdentifier input, bool pressed, bool notify_script)
{
    if (editor_enabled && input != INP_EXIT)
        return;

    Get_Level_Replay().Record_Input(input, pressed, notify_script);
    if (input == INP_FLASHLIGHT) {
        // The switch shares the battery's saved scene state. The key latch
        // belongs to the current input session and is reset on load.
        if (pressed && !m_flashlight_key_held && Get_Flashlight_Battery() > 0) {
            if (!m_scene_values.erase(flashlight_on_key))
                m_scene_values.emplace(flashlight_on_key, 1);
        }
        m_flashlight_key_held = pressed;
        return;
    }

    if (!pressed) {
        pLevel_Player->Action_Stop_Interact(input);
        return;
    }

    const char* name = nullptr;
    switch (input) {
    case INP_UP: name = "up"; break;
    case INP_DOWN: name = "down"; break;
    case INP_LEFT: name = "left"; break;
    case INP_RIGHT: name = "right"; break;
    case INP_JUMP: name = "jump"; break;
    case INP_SHOOT: name = "shoot"; break;
    case INP_ACTION: name = "action"; break;
    case INP_ITEM: name = "item"; break;
    default: break;
    }

    if (notify_script && name) {
        Scripting::KeyDownEvent event(name);
        event.Fire(m_mruby, pKeyboard);
    }
    pLevel_Player->Action_Interact(input);
}

bool Level::Key_Down(const sf::Event& evt)
{
    const sf::Event::KeyPressed* keyPressed = evt.getIf<sf::Event::KeyPressed>();
    assert(keyPressed); // Caller in Handle_Input_Global() ensures this is a KeyPressed event

    if (keyPressed->code == sf::Keyboard::Key::L && !editor_enabled && m_flashlight_capacity > 0) {
        Handle_Gameplay_Input(INP_FLASHLIGHT, true, false);
        return true;
    }

    if (Get_Level_Replay().Enabled() &&
        (keyPressed->code == sf::Keyboard::Key::F2 || keyPressed->code == sf::Keyboard::Key::F4 ||
         keyPressed->code == sf::Keyboard::Key::F7 || keyPressed->code == sf::Keyboard::Key::F8))
        return true;

    // debug key F2
    if (keyPressed->code == sf::Keyboard::Key::F2 && game_debug && !editor_level_enabled) {
        pLevel_Player->Set_Type(ALEX_CAPE, false);
    }
    // special key F3
    else if (keyPressed->code == sf::Keyboard::Key::F3 && !editor_level_enabled) {
        //pLevel_Player->GotoNextLevel();
        //DrawEffect( HORIZONTAL_VERTICAL_FADE );
        //pLevel_Player->Draw_Animation( ALEX_FIRE );

        ParticleEmitter* anim = new ParticleEmitter(m_sprite_manager);
        anim->Set_Emitter_Rect(pLevel_Player->m_pos_x + static_cast<float>(pLevel_Player->m_col_rect.m_w / 2), pLevel_Player->m_pos_y - 100, 10, 10);
        anim->Set_Emitter_Time_to_Live(-1);
        anim->Set_Emitter_Iteration_Interval(5);
        anim->Set_Quota(200);
        anim->Set_Image(pVideo->Get_Surface("animation/particles/star.png"));
        anim->Set_Time_to_Live(3, 3);
        anim->Set_Fading_Alpha(true);
        anim->Set_Speed(1, 4);
        anim->Set_Scale(0.5f);
        anim->Set_Const_Rotation_Z(-5, 10);
        m_animation_manager->Add(anim);
    }
    // special key F4
    else if (keyPressed->code == sf::Keyboard::Key::F4) {
        Draw_Effect_Out(EFFECT_OUT_FIXED_COLORBOX);
        Draw_Effect_In();
    }
    // Toggle game console (not allowed in editor)
    else if (keyPressed->code == sf::Keyboard::Key::F7 && !editor_enabled) {
        gp_game_console->Toggle();
    }
    // Toggle leveleditor
    else if (keyPressed->code == sf::Keyboard::Key::F8) {
        gp_game_console->Hide(); // Disable console in editor
        pLevel_Editor->Toggle(m_sprite_manager);
    }
    // ## Game
    // Shoot
    else if (keyPressed->code == pPreferences->m_key_shoot && !editor_enabled) {
        Handle_Gameplay_Input(INP_SHOOT, true);
    }
    // Jump
    else if (keyPressed->code == pPreferences->m_key_jump && !editor_enabled) {
        Handle_Gameplay_Input(INP_JUMP, true);
    }
    // Action
    else if (keyPressed->code == pPreferences->m_key_action && !editor_enabled) {
        Handle_Gameplay_Input(INP_ACTION, true);
    }
    // Up
    else if (keyPressed->code == pPreferences->m_key_up && !editor_enabled) {
        Handle_Gameplay_Input(INP_UP, true);
    }
    // Down
    else if (keyPressed->code == pPreferences->m_key_down && !editor_enabled) {
        Handle_Gameplay_Input(INP_DOWN, true);
    }
    // Left
    else if (keyPressed->code == pPreferences->m_key_left && !editor_enabled) {
        Handle_Gameplay_Input(INP_LEFT, true);
    }
    // Right
    else if (keyPressed->code == pPreferences->m_key_right && !editor_enabled) {
        Handle_Gameplay_Input(INP_RIGHT, true);
    }
    // Request Item
    else if (keyPressed->code == pPreferences->m_key_item && !editor_enabled) {
        Handle_Gameplay_Input(INP_ITEM, true);
    }
    // Exit
    else if (keyPressed->code == sf::Keyboard::Key::Escape) {
        gp_game_console->Hide();
        Handle_Gameplay_Input(INP_EXIT, true);
    }
    // ## editor
    else if (pLevel_Editor->Key_Down(evt)) {
        // processed by the editor
        return true;
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

bool Level::Key_Up(const sf::Event& evt)
{
    const sf::Event::KeyReleased* keyReleased = evt.getIf<sf::Event::KeyReleased>();
    assert(keyReleased); // Caller in Handle_Input_Global() ensures this is a KeyReleased event
    if (keyReleased->code == sf::Keyboard::Key::L && m_flashlight_key_held) {
        Handle_Gameplay_Input(INP_FLASHLIGHT, false, false);
        return true;
    }

    // only if not in Editor
    if (editor_level_enabled) {
        return false;
    }

    // Interaction keys
    if (keyReleased->code == pPreferences->m_key_right) {
        if (!pJoystick->Right()) {
            Handle_Gameplay_Input(INP_RIGHT, false);
        }
    }
    else if (keyReleased->code == pPreferences->m_key_left) {
        if (!pJoystick->Left()) {
            Handle_Gameplay_Input(INP_LEFT, false);
        }
    }
    else if (keyReleased->code == pPreferences->m_key_down) {
        if (!pJoystick->Down()) {
            Handle_Gameplay_Input(INP_DOWN, false);
        }
    }
    else if (keyReleased->code == pPreferences->m_key_jump) {
        if (!pJoystick->Button(pPreferences->m_joy_button_jump)) {
            Handle_Gameplay_Input(INP_JUMP, false);
        }
    }
    else if (keyReleased->code == pPreferences->m_key_shoot) {
        if (!pJoystick->Button(pPreferences->m_joy_button_shoot)) {
            Handle_Gameplay_Input(INP_SHOOT, false);
        }
    }
    else if (keyReleased->code == pPreferences->m_key_action) {
        if (!pJoystick->Button(pPreferences->m_joy_button_action)) {
            Handle_Gameplay_Input(INP_ACTION, false);
        }
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

bool Level::Mouse_Down(sf::Mouse::Button button)
{
    // ## editor
    if (pLevel_Editor->Mouse_Down(button)) {
        // processed by the editor
        return true;
    }
    else {
        // not processed
        return false;
    }

    // button got processed
    return true;
}

bool Level::Mouse_Up(sf::Mouse::Button button)
{
    // ## editor
    if (pLevel_Editor->Mouse_Up(button)) {
        // processed by the editor
        return true;
    }
    else {
        // not processed
        return false;
    }

    // button got processed
    return true;
}

bool Level::Joy_Button_Down(unsigned int button)
{
    // Shoot
    if (button == pPreferences->m_joy_button_shoot && !editor_enabled) {
        Handle_Gameplay_Input(INP_SHOOT, true, false);
    }
    // Jump
    else if (button == pPreferences->m_joy_button_jump && !editor_enabled) {
        Handle_Gameplay_Input(INP_JUMP, true, false);
    }
    // Interaction keys
    else if (button == pPreferences->m_joy_button_action && !editor_enabled) {
        Handle_Gameplay_Input(INP_ACTION, true, false);
    }
    // Request Itembox Item
    else if (button == pPreferences->m_joy_button_item && !editor_enabled) {
        Handle_Gameplay_Input(INP_ITEM, true, false);
    }
    // Enter menu
    else if (button == pPreferences->m_joy_button_exit) {
        Handle_Gameplay_Input(INP_EXIT, true, false);
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

bool Level::Joy_Button_Up(unsigned int button)
{
    // only if not in Editor
    if (editor_level_enabled) {
        return false;
    }

    if (button == pPreferences->m_joy_button_jump) {
        if (!sf::Keyboard::isKeyPressed(pPreferences->m_key_jump)) {
            Handle_Gameplay_Input(INP_JUMP, false);
        }
    }
    else if (button == pPreferences->m_joy_button_shoot) {
        if (!sf::Keyboard::isKeyPressed(pPreferences->m_key_shoot)) {
            Handle_Gameplay_Input(INP_SHOOT, false);
        }
    }
    else if (button == pPreferences->m_joy_button_action) {
        if (!sf::Keyboard::isKeyPressed(pPreferences->m_key_action)) {
            Handle_Gameplay_Input(INP_ACTION, false);
        }
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

fs::path Level::Get_Music_Filename() const
{
    return fs::relative(m_musicfile, pResource_Manager->Get_Game_Music_Directory());
}

void Level::Set_Music(fs::path filename)
{
    // add music dir
    if (!filename.is_absolute())
        filename = pResource_Manager->Get_Game_Music(path_to_utf8(filename));

    // already set
    if (m_musicfile.compare(filename) == 0) {
        return;
    }

    m_musicfile = filename;
    // check if music is available
    m_valid_music = File_Exists(filename);
}

void Level::Set_Music_Volume(int percent)
{
    m_music_volume_percent = std::clamp(percent, 0, 100);
}

bool Level::Play_Music(bool force, unsigned int fadein_ms) const
{
    return pAudio->Play_Music(m_musicfile, true, force, fadein_ms, m_music_volume_percent);
}

void Level::Set_Filename(fs::path filename, bool rename_old /* = true */)
{
    // erase file type and directory
    filename = Trim_Filename(filename, false, false);

    // if invalid
    if (path_to_utf8(filename).length() < 2) {
        return;
    }

    // add level file type
    if (filename.extension() != fs::path(".tsclvl"))
        filename.replace_extension(".tsclvl");

    // add level dir if we aren’t absolute yet
    filename = fs::absolute(filename, pResource_Manager->Get_User_Level_Directory());

    // rename file
    if (rename_old) {
        fs::rename(m_level_filename, filename);
    }

    m_level_filename = filename;
}

void Level::Set_File_Information(int engine_version, time_t saved_at)
{
    m_engine_version = engine_version;
    m_last_saved = saved_at;
}

void Level::Set_Script(std::string script)
{
    m_script = std::move(script);
}

void Level::Set_Player_Start(const GLPoint& position, ObjectDirection direction)
{
    m_player_start_pos_x = position.m_x;
    m_player_start_pos_y = position.m_y;
    m_player_start_direction = direction;
}

void Level::Set_Course_Clear_Threshold(std::size_t rank, int threshold)
{
    m_course_clear_thresholds.at(rank) = threshold < 0 ? -1 : threshold;
}

void Level::Set_Author(const std::string& name)
{
    m_author = name;
}

void Level::Set_Version(const std::string& level_version)
{
    m_version = level_version;
}

void Level::Set_Description(const std::string& level_description)
{
    m_description = level_description;
}

void Level::Set_Difficulty(const uint8_t level_difficulty)
{
    m_difficulty = level_difficulty;

    // if invalid
    if (m_difficulty > 100) {
        m_difficulty = 0;
    }
}

void Level::Set_Land_Type(const LevelLandType level_land_type)
{
    m_land_type = level_land_type;
}

static LevelEntry* Match_Level_Entry(Sprite* sprite, const std::string& name)
{
    auto* entry = dynamic_cast<LevelEntry*>(sprite);
    return entry && !entry->m_auto_destroy && entry->m_entry_name == name ? entry : nullptr;
}

bool Level::Has_Entry(const std::string& name) const
{
    const auto& sprites = m_sprite_manager->objects;
    return !name.empty() && std::any_of(sprites.begin(), sprites.end(), [&](Sprite* sprite) {
        return Match_Level_Entry(sprite, name) != nullptr;
    });
}

LevelEntry* Level::Get_Entry(const std::string& name)
{
    if (name.empty()) {
        return NULL;
    }

    std::vector<LevelEntry*> entries;

    // Search for entries matching name
    for (auto* sprite : m_sprite_manager->objects) {
        if (auto* entry = Match_Level_Entry(sprite, name))
            entries.push_back(entry);
    }

    // Return a random entry
    if (!entries.empty()) {
        return entries[Gameplay_Random(static_cast<std::uint32_t>(entries.size()))];
    }

    return NULL;
}

bool Level::Is_Loaded(void) const
{
    // if not loaded version is -1
    if (m_engine_version >= 0) {
        return true;
    }

    return false;
}

/**
 * Counts how many secret areas exist in this level and in how
 * many of them exits are placed.
 *
 * \param[out] area_count
 * Number of secret areas counted.
 *
 * \param[out] exit_count
 * Number of exits in these secret areas. Beware this may be
 * larger than `area_count` if multiple exits are placed in
 * the same secret area.
 *
 * \remark The `exit_count` value is probably useless until
 * multiple exits (ticket #19) are implemented.
 *
 * \remark This method iterates the entire list of objects
 * in the level and is thus rather expensive to call
 * performance-wise.
 */
void Level::Count_Secrets(int& area_count, int& exit_count)
{
    SpriteList secret_areas;
    SpriteList possible_exits;
    area_count = 0;
    exit_count = 0;

    // Gather a list of all secret areas and all level exits
    SpriteList::iterator iter;
    for(iter=m_sprite_manager->objects.begin(); iter != m_sprite_manager->objects.end(); iter++) {
        Sprite* obj = *iter;

        // skip destroyed objects
        if (obj->m_auto_destroy)
            continue;

        switch(obj->m_type) {
        case TYPE_SECRET_AREA:
            secret_areas.push_back(obj);
            break;
        case TYPE_LEVEL_EXIT:
            possible_exits.push_back(obj);
            break;
        default:
            // ignore
            break;
        }
    }

    // Part of the result already found
    area_count = secret_areas.size();

    // Filter down the list of level exits to those that are
    // actually inside a secret area.
    for(iter=possible_exits.begin(); iter != possible_exits.begin(); iter++) {
        Sprite* levelexit = *iter;

        SpriteList::iterator iter2;
        for(iter2=secret_areas.begin(); iter2 != secret_areas.end(); iter2++) {
            Sprite* secret_area = *iter2;

            if (levelexit->m_col_rect.Intersects(secret_area->m_col_rect)) {
                exit_count++;

                // It may happen in badly designed levels that two
                // secret areas overlap and the exit is thus inside
                // multiple secret areas. In that case, only count it once.
                break;
            }
        }
    }
}

/**
 * This method wipes out the entire current mruby state (just
 * as if the level is finished), and sets up an entirely new
 * state, that also runs the script in `m_script` anew.
 * This method is intended for:
 *
 * 1. Initial level start, where no interpreter exists yet.
 * 2. The level settings to set the script code in the editor.
 *
 * It should NEVER be called outside one of these contexts.
 */
void Level::Reinitialize_MRuby_Interpreter()
{
    TSC_DEBUG_LOG("Reinitializing mruby interpreter.\n");

    // Delete any currently existing incarnation of an mruby
    // stack and completely annihilate it.
    if (m_mruby)
        delete m_mruby;

    m_boss_health.reset();
    m_script_drawings.clear();
    m_ambient_light = m_authored_ambient_light;
    m_sprite_manager->Set_Sun_Light(m_authored_sun);
    m_lights = {};
    m_flashlight_capacity = 0;
    m_flashlight_key_held = false;
    if (Game_Mode == MODE_LEVEL && pActive_Level == this && gp_hud)
        gp_hud->Set_Boss_Health(std::nullopt);

    // Initialize an mruby interpreter for this level. Each level has its own mruby
    // interpreter to prevent unintended object exchange between levels.
    m_mruby = new Scripting::MRubyInterpreter(this);

    // Run the mruby code associated with this level (this sets up
    // all the event handlers the user wants to register)
    m_mruby->Run_Code(m_script, "(level script)");
}

std::vector<ScriptData> Level::Save_Script_State()
{
    if (m_pending_script_state)
        return *m_pending_script_state;

    // Ruby's level-scoped APIs refer to the current level while serializing.
    struct RestoreActiveLevel {
        Level* level;
        ~RestoreActiveLevel() { pActive_Level = level; }
    } restore{pActive_Level};
    pActive_Level = this;

    Scripting::LevelSaveLoadEvent event(true);
    event.Fire(m_mruby, pSavegame);
    return event.Get_Storage();
}

void Level::Restore_Script_State(std::vector<ScriptData> data, bool defer_until_entry)
{
    if (defer_until_entry) {
        // Older saves and levels that have never been entered may have no script data.
        if (data.empty())
            m_pending_script_state.reset();
        else
            m_pending_script_state = std::move(data);
        return;
    }

    m_pending_script_state.reset();
    Scripting::LevelSaveLoadEvent event(false);
    event.Set_Storage(data);
    event.Fire(m_mruby, pSavegame);
}

void Level::Pause_All_Timers(bool pause)
{
    using namespace Scripting;

    // Get Ruby Timer class
    mrb_state* p_state = m_mruby->Get_MRuby_State();
    mrb_value klass    = mrb_obj_value(mrb_class_get(p_state, "Timer"));
    mrb_value timers   = mrb_iv_get(p_state, klass, mrb_intern_cstr(p_state, "instances"));

    // The timer class stores all its instances in the "instances"
    // class-instance variable (cf. Timer.new source code). Iterate it.
    mrb_int len = RARRAY_LEN(timers);
    for(mrb_int i=0; i < len; i++) {
        // Wire out the underlying C++ timer and pause it.
        mrb_value rb_timer = mrb_ary_ref(p_state, timers, i);
        Timer* p_timer = Get_Data_Ptr<Timer>(p_state, rb_timer);

        if (pause)
            p_timer->Pause();
        else
            p_timer->Continue();
    }
}

void Level::Continue_All_Timers()
{
    Pause_All_Timers(false);
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

/// Currently running level (NULL if no level is active).
Level* pActive_Level = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
