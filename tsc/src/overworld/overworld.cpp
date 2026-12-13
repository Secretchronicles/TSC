/***************************************************************************
 * overworld.cpp  -  Overworld class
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

#include "../core/global_basic.hpp"
#include "../overworld/overworld.hpp"
#include "../audio/audio.hpp"
#include "../core/game_core.hpp"
#include "../level/level_settings.hpp"
#include "../level/level_editor.hpp"
#include "../overworld/world_editor.hpp"
#include "../core/framerate.hpp"
#include "../gui/menu.hpp"
#include "../user/preferences.hpp"
#include "../input/mouse.hpp"
#include "../input/joystick.hpp"
#include "../input/keyboard.hpp"
#include "../level/level.hpp"
#include "../core/i18n.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/errors.hpp"
#include "overworld_description_loader.hpp"
#include "overworld_layer_loader.hpp"
#include "overworld_loader.hpp"

#include <algorithm>
#include <memory>

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** *** Overworlddescription *** *** *** *** *** *** *** *** *** */

Overworlddescription::Overworlddescription(const fs::path& directory, int user_dir)
    : m_path(directory),
      m_name(_("Unnamed")),
      m_visible(true),
      m_user(user_dir),
      m_comment(_("Empty"))
{
}

Overworlddescription::~Overworlddescription(void)
{
    //
}

void Overworlddescription::Note_Source(bool user_dir)
{
    if (m_user != static_cast<int>(user_dir))
        m_user = 2;
}

/* *** *** *** *** *** *** *** *** Overworld *** *** *** *** *** *** *** *** *** */

const char* Overworld::Get_Display_Name() const
{
    const char* name = Get_Name().c_str();
    return Get_Source() == 0 && *name ? pgettext_expr("world name", name) : name;
}

Overworld::Overworld(const std::string& name)
    // Use the supplied name as the initial path, without assuming world_1 exists.
    : Overworld(utf8_to_path(name), 0)
{
    // The default name for a new world is its path.
    m_description.Set_Name(name);
    m_background_color = Color(0.2f, 0.5f, 0.1f);
    m_engine_version = world_engine_version;
}

Overworld* Overworld::Load_From_Path(const fs::path& path, int user_dir)
{
    TSC_DEBUG_LOG("Loading world from '" << path_to_utf8(path) << "'\n");

    const bool directory = fs::is_directory(path);
    const fs::path world_path = directory ? path : path.parent_path() / path.stem();
    auto overworld = std::unique_ptr<Overworld>(new Overworld(world_path, user_dir));

    // Read the main file, including the description and layer in the single-file format.
    OverworldLoader loader(*overworld);
    loader.parse_file(directory ? path / "world.xml" : path);
    if (!directory && (!loader.Has_Description() || !loader.Has_Layer())) {
        throw TSCError("Incomplete world XML: " + path_to_utf8(path));
    }

    // Legacy directories can store the description and layer in separate files.
    if (!loader.Has_Description()) {
        OverworldDescriptionLoader descloader(overworld->m_description);
        descloader.parse_file(path / "description.xml");
    }
    if (!loader.Has_Layer()) {
        OverworldLayerLoader layerloader(overworld.get());
        layerloader.parse_file(path / "layer.xml");
        // Replace the default layer and take ownership of the parsed layer.
        delete overworld->m_layer;
        overworld->m_layer = layerloader.Release_Layer();
    }

    return overworld.release();
}

Overworld::~Overworld(void)
{
    Unload();

    delete m_sprite_manager;
    delete m_animation_manager;
    delete m_layer;
}

Overworld::Overworld(const fs::path& directory, int user_dir)
    : m_description(directory, user_dir)
{
    m_sprite_manager = new WorldSpriteManager(this);
    m_animation_manager = new AnimationManager();
    m_sprite_manager->Set_Animation_Manager(m_animation_manager);
    m_layer = new Layer(this);

    m_engine_version = -1;
    m_last_saved = 0;
    m_background_color = Color();
    m_musicfile = "overworld/land_1.ogg";
    m_next_level = false;
    m_cheat_counter = 0.0f;

    m_player_start_waypoint = 0;
    m_player_moving_state = STA_STAY;
}

void Overworld::Unload(void)
{
    // not loaded
    if (!Is_Loaded()) {
        return;
    }

    // Objects
    m_sprite_manager->Delete_All();
    // Waypoints
    m_waypoints.clear();
    // Layer
    m_layer->Delete_All();
    // animations
    m_animation_manager->Delete_All();

    // no engine version
    m_engine_version = -1;
    m_last_saved = 0;
}

void Overworld::Save(void)
{
    pAudio->Play_Sound("editor/save.ogg");

    // Ensure we save in the user world dir (the user may take a game world to edit
    // and then save; in that case we want to save in the user dir, because the game
    // dir most likely is not writable at all.
    fs::path filename = pResource_Manager->Get_User_World(path_to_utf8(Get_Path().filename()));
    filename += ".xml";

    try {
        fs::create_directories(filename.parent_path());
        Save_To_File(filename);
    }
    catch (const std::exception& error) {
        cerr << "Error: Could not save overworld '" << path_to_utf8(filename) << "': " << error.what() << endl;
        gp_hud->Set_Text(_("Couldn't save world ") + path_to_utf8(filename));
        return;
    }

    gp_hud->Set_Text(_("World ") + Get_Name() + _(" saved"));
}

void Overworld::Save_To_File(const fs::path& path)
{
    xmlpp::Document doc;
    xmlpp::Element* p_root = doc.create_root_node("overworld");
    xmlpp::Element* p_node = NULL;

    // General information
#ifdef USE_LIBXMLPP3
    p_node = p_root->add_child_element("information");
#else
    p_node = p_root->add_child("information");
#endif
    Add_Property(p_node, "game_version", int_to_string(TSC_VERSION_MAJOR) + "." + int_to_string(TSC_VERSION_MINOR) + "." + int_to_string(TSC_VERSION_PATCH));
    Add_Property(p_node, "engine_version", world_engine_version);
    Add_Property(p_node, "save_time", static_cast<uint64_t>(time(NULL))); // seconds since 1970

    // Settings (currently only music)
#ifdef USE_LIBXMLPP3
    p_node = p_root->add_child_element("settings");
    Add_Property(p_node, "music", m_musicfile);
#else
    p_node = p_root->add_child("settings");
    Add_Property(p_node, "music", m_musicfile);
#endif

    // Background color
#ifdef USE_LIBXMLPP3
    p_node = p_root->add_child_element("background");
#else
    p_node = p_root->add_child("background");
#endif
    Add_Property(p_node, "color_red", static_cast<int>(m_background_color.red));
    Add_Property(p_node, "color_green", static_cast<int>(m_background_color.green));
    Add_Property(p_node, "color_blue", static_cast<int>(m_background_color.blue));

    // Player
#ifdef USE_LIBXMLPP3
    p_node = p_root->add_child_element("player");
#else
    p_node = p_root->add_child("player");
#endif
    Add_Property(p_node, "waypoint", m_player_start_waypoint);
    Add_Property(p_node, "moving_state", static_cast<int>(m_player_moving_state));

#ifdef USE_LIBXMLPP3
    auto* description = p_root->add_child_element("description");
#else
    auto* description = p_root->add_child("description");
#endif
    Add_Property(description, "name", Get_Name());
    Add_Property(description, "visible", Is_Visible());

    SpriteList::const_iterator iter;
    for (iter = m_sprite_manager->objects.begin(); iter != m_sprite_manager->objects.end(); iter++) {
        Sprite* p_sprite = (*iter);

        // Skip spawned and destroyed objects
        if (p_sprite->m_spawned || p_sprite->m_auto_destroy)
            continue;

        // Save below this node
        p_sprite->Save_To_XML_Node(p_root);
    }

    m_layer->Save_To_XML_Node(p_root);
    const auto pending = path.parent_path() / fs::unique_path("%%%%-%%%%-%%%%.tmp");
    try {
        doc.write_to_file_formatted(Glib::filename_from_utf8(path_to_utf8(pending)));
        fs::rename(pending, path);
    }
    catch (...) {
        boost::system::error_code ignored;
        fs::remove(pending, ignored);
        throw;
    }
    TSC_DEBUG_LOG("Wrote world file '" << path_to_utf8(path) << "'.\n");
}

void Overworld::Enter(const GameMode old_mode /* = MODE_NOTHING */)
{
    if (game_exit) {
        return;
    }

    // if not loaded
    if (!Is_Loaded()) {
        return;
    }

    const bool resuming = old_mode == MODE_MENU && pActive_Camera == pOverworld_Manager->m_camera &&
                          pMouseCursor->Get_Editor_Sprite_Manager() == m_sprite_manager &&
                          pOverworld_Player->m_current_waypoint != -2;

    // set active camera
    pActive_Camera = pOverworld_Manager->m_camera;
    // set active player
    pActive_Player = pOverworld_Player;

    pMouseCursor->Set_Editor_Sprite_Manager(m_sprite_manager);

    // if player start waypoint not set
    if (!resuming && pOverworld_Player->m_current_waypoint < 0) {
        pOverworld_Player->Reset();
        pOverworld_Player->Set_Waypoint(m_player_start_waypoint, true);
    }

    // if goto next level
    if (m_next_level) {
        Goto_Next_Level();
    }

    // if on start waypoint
    if (!resuming && pOverworld_Player->m_current_waypoint == static_cast<int>(m_player_start_waypoint)) {
        // if player state is walk
        if (m_player_moving_state == STA_WALK) {
            // walk to the next Waypoint
            pOverworld_Player->Start_Walk(m_waypoints[pOverworld_Player->m_current_waypoint]->m_direction_forward);
        }
    }

    if (old_mode == MODE_NOTHING || old_mode == MODE_OVERWORLD) {
        // set default camera limit
        pOverworld_Manager->m_camera->Set_Limit_Y(0);
    }

    if (!resuming) {
        Update_Camera();
        pOverworld_Manager->m_camera->Reset_Pos();
    }

    // play music
    pAudio->Play_Music(m_musicfile, true, false, 3000);

    // reset custom level mode type
    if (Game_Mode_Type == MODE_TYPE_LEVEL_CUSTOM) {
        Game_Mode_Type = MODE_TYPE_DEFAULT;
    }

    // disable level editor
    pLevel_Editor->Disable();

    // set editor enabled state
    // FIXME: Duplicates the information in pWorld_Editor->m_enabled
    editor_enabled = pWorld_Editor->m_enabled;

    if (pWorld_Editor->m_enabled) {
        pMouseCursor->Set_Active(true);
    }

    // reset speedfactor
    pFramerate->Reset();

    // Show HUD with updated world name
    gp_hud->Set_World_Name(Get_Display_Name());
    gp_hud->Show();
}

void Overworld::Leave(const GameMode next_mode /* = MODE_NOTHING */)
{
    // if not in world mode
    if (Game_Mode != MODE_OVERWORLD) {
        return;
    }

    // reset mouse
    pMouseCursor->Reset(false);

    // world to world
    if (next_mode == MODE_OVERWORLD) {
        // fade out music
        pAudio->Fadeout_Music(500);
        return;
    }

    if (next_mode == MODE_LEVEL) {
        m_animation_manager->Delete_All();
    }

    pWorld_Editor->Disable();
    editor_enabled = false;

    // if new mode is not menu
    if (next_mode != MODE_MENU) {
        // fade out music
        pAudio->Fadeout_Music(1000);

        // clear input
        Clear_Input_Events();
    }

    gp_hud->Hide();
}

void Overworld::Draw(void)
{
    // Background
    pVideo->Clear_Screen();
    Draw_Layer_1();

    // Player
    pOverworld_Player->Draw();

    // Editor
    pWorld_Editor->Draw();

    // update performance timer
    pFramerate->m_perf_timer[PERF_DRAW_OVERWORLD]->Update();
}

void Overworld::Draw_Layer_1(void)
{
    pVideo->Draw_Rect(NULL, 0.0001f, &m_background_color);

    // sprites
    m_sprite_manager->Draw_Items();
    // animations
    m_animation_manager->Draw();
}

void Overworld::Process_Input()
{
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::O) && sf::Keyboard::isKeyPressed(sf::Keyboard::Key::M) && !editor_world_enabled) {
        if (m_cheat_counter > 50.0f) {
            // all waypoint access
            gp_hud->Set_Text(_("Omega Mode unlocks all waypoints"));
            for (Waypoint* waypoint: m_waypoints) {
                waypoint->Set_Access(true);
                waypoint->Unlock_All_Exits();
            }
            m_cheat_counter = 0.0f;
        }
        else {
            m_cheat_counter += pFramerate->m_speed_factor;
        }
    }
}

void Overworld::Update(void)
{
    if (!editor_world_enabled) {
        // Camera
        Update_Camera();
        // Map
        m_sprite_manager->Update_Items();
        // Player
        pOverworld_Player->Update();
        // Animations
        m_animation_manager->Update();
    }
    // if world-editor is enabled
    else {
        // only update particle emitters
        for (SpriteList::iterator itr = m_sprite_manager->objects.begin(); itr != m_sprite_manager->objects.end(); ++itr) {
            Sprite* obj = (*itr);

            if (auto* emitter = dynamic_cast<ParticleEmitter*>(obj)) {
                emitter->Update();
            }
        }
    }

    Process_Input();

    // Editor
    pWorld_Editor->Update();

    // update performance timer
    pFramerate->m_perf_timer[PERF_UPDATE_OVERWORLD]->Update();
}

void Overworld::Update_Camera(void)
{
    if (editor_world_enabled) {
        return;
    }

    // todo : move to a Process_Input function
    if (pOverworld_Manager->m_camera_mode) {
        if (sf::Keyboard::isKeyPressed(pPreferences->m_key_right) || pJoystick->Right()) {
            pOverworld_Manager->m_camera->Move(pFramerate->m_speed_factor * 15, 0);
        }
        else if (sf::Keyboard::isKeyPressed(pPreferences->m_key_left) || pJoystick->Left()) {
            pOverworld_Manager->m_camera->Move(pFramerate->m_speed_factor * -15, 0);
        }
        if (sf::Keyboard::isKeyPressed(pPreferences->m_key_up) || pJoystick->Up()) {
            pOverworld_Manager->m_camera->Move(0, pFramerate->m_speed_factor * -15);
        }
        else if (sf::Keyboard::isKeyPressed(pPreferences->m_key_down) || pJoystick->Down()) {
            pOverworld_Manager->m_camera->Move(0, pFramerate->m_speed_factor * 15);
        }
    }
    // default player camera
    else {
        pOverworld_Manager->m_camera->Update();
    }
}

void Overworld::Move_From_Input(InputIdentifier direction)
{
    if (!pOverworld_Manager->m_camera_mode && !editor_world_enabled) {
        pOverworld_Player->Action_Interact(direction);
    }
}

bool Overworld::Key_Down(const sf::Event& evt)
{
    const sf::Event::KeyPressed* keyPressed = evt.getIf<sf::Event::KeyPressed>();
    assert(keyPressed); // Caller in Handle_Input_Global() ensures this is a KeyPressed event

    if (keyPressed->code == sf::Keyboard::Key::Left) {
        Move_From_Input(INP_LEFT);
        return false;
    }
    else if (keyPressed->code == sf::Keyboard::Key::Right) {
        Move_From_Input(INP_RIGHT);
        return false;
    }
    else if (keyPressed->code == sf::Keyboard::Key::Up) {
        Move_From_Input(INP_UP);
        return false;
    }
    else if (keyPressed->code == sf::Keyboard::Key::Down) {
        Move_From_Input(INP_DOWN);
        return false;
    }
    else if (keyPressed->code == sf::Keyboard::Key::C && !editor_world_enabled) {
        pOverworld_Manager->m_camera_mode = !pOverworld_Manager->m_camera_mode;
    }
    else if (keyPressed->code == sf::Keyboard::Key::F8) {
        pWorld_Editor->Toggle(m_sprite_manager);
    }
    else if (keyPressed->code == sf::Keyboard::Key::D && keyPressed->control) {
        pOverworld_Manager->m_debug_mode = !pOverworld_Manager->m_debug_mode;
        game_debug = pOverworld_Manager->m_debug_mode;
    }
    else if (keyPressed->code == sf::Keyboard::Key::L && editor_world_enabled) {
        // toggle layer drawing
        pOverworld_Manager->m_draw_layer = !pOverworld_Manager->m_draw_layer;
    }
    // Exit
    else if (keyPressed->code == sf::Keyboard::Key::Escape || keyPressed->code == sf::Keyboard::Key::Backspace) {
        pOverworld_Player->Action_Interact(INP_EXIT);
    }
    // Action
    else if (keyPressed->code == sf::Keyboard::Key::Enter || keyPressed->code == sf::Keyboard::Key::Space) {
        pOverworld_Player->Action_Interact(INP_ACTION);
    }
    // ## editor
    else if (pWorld_Editor->Key_Down(evt)) {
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

bool Overworld::Key_Up(const sf::Event& evt)
{
    // nothing yet
    if (false) {
        //
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

bool Overworld::Mouse_Down(sf::Mouse::Button button)
{
    // ## editor
    if (pWorld_Editor->Mouse_Down(button)) {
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

bool Overworld::Mouse_Up(sf::Mouse::Button button)
{
    // ## editor
    if (pWorld_Editor->Mouse_Up(button)) {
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

bool Overworld::Joy_Button_Down(unsigned int button)
{
    // Exit
    if (button == pPreferences->m_joy_button_exit) {
        pOverworld_Player->Action_Interact(INP_EXIT);
    }
    // Action
    else if (button == pPreferences->m_joy_button_action) {
        pOverworld_Player->Action_Interact(INP_ACTION);
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

bool Overworld::Joy_Button_Up(unsigned int button)
{
    // nothing yet
    if (false) {
        //
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

Waypoint* Overworld::Get_Waypoint(const std::string& name)
{
    for (WaypointList::iterator itr = m_waypoints.begin(); itr != m_waypoints.end(); ++itr) {
        Waypoint* obj = (*itr);

        // accessible
        if (obj->m_destination.compare(name) == 0) {
            return obj;
        }
    }

    return NULL;
}

Waypoint* Overworld::Get_Waypoint(unsigned int num)
{
    if (num >= m_waypoints.size()) {
        // out of bounds
        return NULL;
    }

    // available
    return m_waypoints[num];
}

int Overworld::Get_Level_Waypoint_Num(std::string level_name)
{
    // erase file type if set
    if (level_name.rfind(".txt") != std::string::npos || level_name.rfind(".smclvl") != std::string::npos || level_name.rfind(".tsclvl") != std::string::npos) {
        level_name.erase(level_name.rfind("."));
    }

    return Get_Waypoint_Num(level_name);
}

int Overworld::Get_Waypoint_Num(const std::string& name)
{
    int count = 0;

    // search waypoint
    for (WaypointList::iterator itr = m_waypoints.begin(); itr != m_waypoints.end(); ++itr) {
        Waypoint* obj = (*itr);

        if (obj->m_destination.compare(name) == 0) {
            // found
            return count;
        }

        count++;
    }

    // not found
    return -1;
}

int Overworld::Get_Waypoint_Collision(const GLRect& rect_2)
{
    int count = 0;

    for (WaypointList::iterator itr = m_waypoints.begin(); itr != m_waypoints.end(); ++itr) {
        Waypoint* obj = (*itr);

        if (rect_2.Intersects(obj->m_rect)) {
            return count;
        }

        count++;
    }

    return -1;
}

int Overworld::Get_Last_Valid_Waypoint(void)
{
    // no waypoints
    if (m_waypoints.empty()) {
        return -1;
    }

    for (int i = m_waypoints.size() - 1; i > 0; i--) {
        if (m_waypoints[i]->m_access) {
            return i;
        }
    }

    return -1;
}

void Overworld::Update_Waypoint_text(void)
{
    // get waypoint
    Waypoint* waypoint = m_waypoints[pOverworld_Player->m_current_waypoint];

    // set color
    Color color = static_cast<uint8_t>(0);

    if (waypoint->m_waypoint_type == WAYPOINT_NORMAL) {
        color = lightblue;
    }
    else if (waypoint->m_waypoint_type == WAYPOINT_WORLD_LINK) {
        color = green;
    }

    gp_hud->Set_Waypoint_Name(waypoint->Get_Destination(), color);
}

bool Overworld::Goto_Next_Level(std::string taken_exit)
{
    // if not in overworld only go to the next level on overworld enter
    if (Game_Mode != MODE_OVERWORLD) {
        m_next_level = true;
        m_exit_for_next_level = taken_exit;
        return false;
    }

    m_next_level = false;
    if (taken_exit.empty())
        taken_exit = m_exit_for_next_level;
    m_exit_for_next_level.clear();

    Waypoint* current_waypoint = pOverworld_Player->Get_Waypoint();

    // no Waypoint
    if (!current_waypoint) {
        return false;
    }

    Waypoint* next_waypoint = NULL;
    ObjectDirection new_direction = DIR_UNDEFINED;
    bool direct = false;

    const bool direct_default = std::any_of(current_waypoint->m_exits.begin(), current_waypoint->m_exits.end(),
        [](const WaypointExit& exit) { return exit.target_waypoint_uid >= 0 && exit.level_exit_name.empty(); });
    if (taken_exit.empty() && !direct_default) { // legacy forward direction
        // Waypoint forward direction is invalid/unset
        if (current_waypoint->m_direction_forward == DIR_UNDEFINED) {
            return false;
        }

        // Get Layer Line in front
        LayerLinePointStart* front_line = pOverworld_Player->Get_Front_Line(current_waypoint->m_direction_forward);

        if (!front_line) {
            return false;
        }

        // Get forward Waypoint
        next_waypoint = front_line->Get_End_Waypoint();
        new_direction = current_waypoint->m_direction_forward;
    }
    else { // Since 2.1.0: use taken exit to determine line
        // No exits defined
        if (current_waypoint->m_exits.empty()) {
            cerr << "Warning: Cannot advance to new level because no level exit mappings defined!" << endl;
            return false;
        }

        for(WaypointExit& ex: current_waypoint->m_exits) {
            if (ex.level_exit_name == taken_exit) {
                if (ex.target_waypoint_uid >= 0) {
                    auto* target = current_waypoint->Get_Direct_Target(ex);
                    const auto direction = current_waypoint->Get_Exit_Direction(ex);
                    if (target && direction != DIR_UNDEFINED) {
                        ex.locked = false;
                        next_waypoint = target;
                        new_direction = direction;
                        direct = true;
                        break;
                    }
                    continue;
                }

                LayerLinePointStart* walk_line = m_layer->Get_Line_Start_By_UID(ex.line_start_uid);

                if (walk_line) {
                    // Unlock the associated line pathes for further movements.
                    // Unlocking of opposite direction happens during walking
                    // so it also works with legacy waypoints.
                    ex.locked = false;

                    next_waypoint = walk_line->Get_Opposite_Waypoint_for_UID(ex.line_start_uid);
                    new_direction = ex.direction;
                    break;
                }
            }
        }
    }

    // if no next waypoint available
    if (!next_waypoint) {
        return false;
    }

    // if next waypoint is new
    if (!next_waypoint->m_access) {
        next_waypoint->Set_Access(true);

        // animation
        ParticleEmitter* anim = new ParticleEmitter(m_sprite_manager);
        anim->Set_Emitter_Rect(next_waypoint->m_rect.m_x + (next_waypoint->m_rect.m_w * 0.5f), next_waypoint->m_rect.m_y + (next_waypoint->m_rect.m_h * 0.5f), 1.0f, 1.0f);
        anim->Set_Emitter_Time_to_Live(1.5f);
        anim->Set_Emitter_Iteration_Interval(0.05f);
        anim->Set_Quota(1);
        anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
        anim->Set_Pos_Z(0.081f);
        anim->Set_Time_to_Live(1.3f);
        anim->Set_Speed(1.0f, 0.5f);
        anim->Set_Scale(0.5f, 0.2f);
        anim->Set_Const_Rotation_Z(-6, 12);

        // World Waypoint
        if (next_waypoint->m_waypoint_type == WAYPOINT_WORLD_LINK) {
            anim->Set_Color(whitealpha128, Color(static_cast<uint8_t>(0), 0, 0, 128));
        }
        else {
            anim->Set_Color(orange, Color(static_cast<uint8_t>(6), 60, 20, 0));
        }

        // add animation
        m_animation_manager->Add(anim);
    }

    if (direct)
        return pOverworld_Player->Start_Direct_Walk(*next_waypoint, new_direction);
    pOverworld_Player->Start_Walk(new_direction);

    return  true;
}

void Overworld::Reset_Waypoints(void)
{
    for (WaypointList::iterator itr = m_waypoints.begin(); itr != m_waypoints.end(); ++itr) {
        Waypoint* obj = (*itr);

        obj->Set_Access(obj->m_access_default);
        for (auto& exit : obj->m_exits)
            exit.locked = exit.locked_by_default;
    }
}

bool Overworld::Is_Loaded(void) const
{
    // if not loaded version is -1
    if (m_engine_version >= 0) {
        return true;
    }

    return false;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

Overworld* pActive_Overworld = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
