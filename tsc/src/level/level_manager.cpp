/***************************************************************************
 * level_manager.cpp  -  class for handling levels
 *
 * Copyright © 2007 - 2011 Florian Richter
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

#include "../gui/network_window.hpp"
#include "collection_records.hpp"
#include "../level/level_manager.hpp"
#include "../core/main.hpp"
#include "../core/game_core.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/i18n.hpp"
#include "../core/errors.hpp"
#include "../overworld/overworld.hpp"
#include "../core/framerate.hpp"
#include "../objects/path.hpp"
#include "../objects/level_exit.hpp"
#include "../audio/audio.hpp"
#include "level_settings.hpp"
#include "../level/level_editor.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../input/mouse.hpp"
#include "../input/replay.hpp"
#include "../core/global_basic.hpp"
#include "../gui/hud.hpp"
#include "../gui/game_console.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** LevelManager *** *** *** *** *** *** *** *** *** *** *** *** */

LevelManager::LevelManager(void)
    : ObjectManager<Level>()
{
    m_camera = new Camera(NULL);
    m_partner_camera = std::make_unique<Camera>(nullptr);

    // set the first camera available
    if (pActive_Camera == NULL) {
        pActive_Camera = m_camera;
    }
}

LevelManager::~LevelManager(void)
{
    if (Owns_Level(pActive_Level))
        pActive_Level = nullptr;
    if (pActive_Camera == m_camera)
        pActive_Camera = nullptr;

    m_camera->Set_Sprite_Manager(nullptr);
    m_partner_camera->Set_Sprite_Manager(nullptr);
    Delete_All();
    m_departing_levels.clear();
    delete m_camera;
}

bool LevelManager::Owns_Level(const Level* level) const
{
    return level && (std::find(objects.begin(), objects.end(), level) != objects.end() ||
        std::any_of(m_departing_levels.begin(), m_departing_levels.end(), [level](const auto& departing) {
            return departing.get() == level;
        }));
}

void LevelManager::Init(void)
{

}

void LevelManager::Unload(void)
{
    m_game_values.level.clear();
    m_camera->m_fixed_hor_vel = 0.0f;

    // A title screen or overworld can run without an active gameplay level.
    pActive_Level = nullptr;
    if (Game_Mode == MODE_LEVEL_SETTINGS)
        pActive_Camera = m_camera;

    if (pLevel_Editor)
        pLevel_Editor->Set_Level(nullptr);
    if (pMouseCursor) {
        const auto* sprites = pMouseCursor->Get_Editor_Sprite_Manager();
        if (sprites && Owns_Level(sprites->Get_Owning_Level()))
            pMouseCursor->Set_Editor_Sprite_Manager(nullptr);
    }
    m_camera->Set_Sprite_Manager(nullptr);
    m_partner_camera->Set_Sprite_Manager(nullptr);

    Delete_All();
    m_departing_levels.clear();
}

Level* LevelManager::Start_Fresh_Run(std::unique_ptr<Level> level)
{
    m_departing_levels.reserve(m_departing_levels.size() + objects.size());
    objects.reserve(std::max<std::size_t>(objects.size(), 1));
    for (auto* previous : objects)
        m_departing_levels.emplace_back(previous);
    objects.clear();

    Add(level.get());
    Reset_Run_Level_State();
    return level.release();
}

void LevelManager::Reset_Run_Level_State()
{
    m_game_values.level.clear();
    pLevel_Player->Clear_Return();
}

Level* LevelManager::New(std::string levelname)
{
    // Do not replace an existing user level.
    if (!Get_Path(levelname, true).empty())
        return nullptr;

    auto level = std::make_unique<Level>();
    if (!level->New(levelname))
        return nullptr;

    return Start_Fresh_Run(std::move(level));
}

Level* LevelManager::Load(std::string levelname, bool loading_sublevel)
{
    auto& replay = Get_Level_Replay();
    const auto& initial = replay.Embedded_Initial_Level();
    const bool load_initial = !loading_sublevel && !initial.empty();
    const bool recorded_path = replay.Uses_Recorded_Level_Path();
    auto filename = load_initial ? replay.Initial_Level_File()
        : recorded_path ? replay.Recorded_Level_Path(levelname) : Resolve_Level_Path(levelname);
    if (loading_sublevel) {
        if (recorded_path && replay.Matches_Recorded_Initial_Path(levelname))
            filename = replay.Initial_Level_File();
        const auto requested_name = recorded_path ? path_to_utf8(Trim_Filename(filename, false, false)) : levelname;
        const bool name_only = recorded_path && levelname.find_first_of("/\\") == std::string::npos;
        for (auto* level : objects) {
            if ((!filename.empty() && level->Get_Filename() == filename) ||
                ((filename.empty() || name_only ||
                  (recorded_path && level->Get_Filename().parent_path() == filename.parent_path())) &&
                 level->Get_Level_Name() == requested_name))
                return level;
        }
    }

    auto transition = replay.Read_Embedded_Transition(levelname);
    if (transition)
        filename = transition->filename;
    const auto& source = transition ? transition->source : initial;
    std::unique_ptr<Level> level;
    try {
        level.reset(Level::Load_From_File(filename, source));
    }
    catch (const InvalidLevelError& error) {
        if (replay.Enabled())
            throw ReplayLevelError(error.what());
        throw;
    }
    if (!level) {
        if (replay.Enabled())
            throw ReplayLevelError("Cannot load replay level: " + path_to_utf8(filename));
        return nullptr;
    }
    if (replay.Enabled() && !transition)
        replay.Check_Level_Load(path_to_utf8(filename), level->Get_Authored_Source());

    if (!loading_sublevel)
        return Start_Fresh_Run(std::move(level));

    // Sublevels share the player's return stack and level values with the current run.
    Add(level.get());
    return level.release();
}

fs::path LevelManager::Resolve_Level_Path(const std::string& levelname)
{
    const fs::path requested = utf8_to_path(levelname);
    const fs::path parent = requested.parent_path();
    const bool explicit_level = requested.is_absolute()
        && (parent == pResource_Manager->Get_Game_Level_Directory()
            || parent == pResource_Manager->Get_User_Level_Directory());
    return explicit_level ? requested : Get_Path(levelname);
}

bool LevelManager::Set_Active(Level* level)
{
    if (!level) {
        return false;
    }

    if (pActive_Level && pActive_Level != level) {
        // Restore the preview actors before attaching the player to the next scene.
        if (m_camera->Has_Editor_Path_Preview())
            m_camera->Stop_Editor_Path_Preview();

        if (pActive_Level->Unloads_After_Exit()) {
            const auto previous = std::find(objects.begin(), objects.end(), pActive_Level);
            if (previous != objects.end()) {
                // Drop it from the run cache now, but keep camera and editor
                // references valid until Enter has rebound them.
                m_departing_levels.emplace_back(pActive_Level);
                objects.erase(previous);
            }
        }
        pActive_Level->Dismiss_Secret_Area_Messages();
        pActive_Level->Clear_Scene_Values();
    }
    pActive_Level = level;
    // Level initialization can run scripts before the mode switch calls Enter.
    level->Get_Sprite_Manager()->Set_Scene_Player(pLevel_Player);
    m_next_exit_preload_check = {};
    gp_game_console->Reset();

    return true;
}

void LevelManager::Release_Unloaded_Levels()
{
    m_departing_levels.erase(std::remove_if(m_departing_levels.begin(), m_departing_levels.end(),
        [](const auto& level) { return level.get() != pActive_Level; }), m_departing_levels.end());

    for (auto it = objects.begin(); it != objects.end();) {
        auto* level = *it;
        if (level != pActive_Level && !level->Is_Loaded()) {
            it = objects.erase(it);
            delete level;
        }
        else {
            ++it;
        }
    }
}

Level* LevelManager::Get(const std::string& levelname)
{
    for (vector<Level*>::iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        Level* obj = (*itr);

        if (obj->Get_Level_Name().compare(levelname) == 0) {
            return obj;
        }
    }

    return NULL;
}

fs::path LevelManager::Get_Path(const std::string& levelname, bool check_only_user_dir /* = false */)
{
    // Strip off directories and file extension (although we should
    // only receive the plain level name here).
    fs::path filename = Trim_Filename(utf8_to_path(levelname));

    // user level directory as default
    fs::path user_filename = fs::absolute(filename, pResource_Manager->Get_User_Level_Directory());
    // use new file type as default
    user_filename.replace_extension(".tsclvl");

    if (File_Exists(user_filename)) {
        // found
        return user_filename;
    }

    // use old SMC file type
    user_filename.replace_extension(".smclvl");

    if (File_Exists(user_filename)) {
        // found
        return user_filename;
    }

    // use very old file type
    user_filename.replace_extension(".txt");

    if (File_Exists(user_filename)) {
        // found
        return user_filename;
    }

    if (!check_only_user_dir) {
        fs::path game_filename = fs::absolute(filename, pResource_Manager->Get_Game_Level_Directory());

        // use new TSC file type
        game_filename.replace_extension(".tsclvl");

        if (File_Exists(game_filename)) {
            // found
            return game_filename;
        }

        // use old SMC file type
        game_filename.replace_extension(".smclvl");

        if (File_Exists(game_filename)) {
            // found
            return game_filename;
        }

        // use very old file type
        game_filename.replace_extension(".txt");

        if (File_Exists(game_filename)) {
            // found
            return game_filename;
        }
    }

    // not found
    return fs::path();
}

void LevelManager::Preload_Nearby_Exit()
{
    if (Get_Level_Replay().Plays_Embedded_Transitions())
        return;

    const auto now = std::chrono::steady_clock::now();
    if (now < m_next_exit_preload_check)
        return;
    m_next_exit_preload_check = now + std::chrono::milliseconds(200);

    constexpr float preload_distance = 240.0f;
    float nearest_distance = preload_distance * preload_distance;
    const auto& player = pLevel_Player->m_col_rect;
    const auto current_level = pActive_Level->Get_Level_Name();
    const auto& returns = pLevel_Player->m_return_stack;
    const std::string* nearest = nullptr;

    for (const auto* sprite : pActive_Level->Get_Sprite_Manager()->objects) {
        const auto* exit = dynamic_cast<const LevelExit*>(sprite);
        if (!exit || exit->m_auto_destroy)
            continue;
        const auto* destination = &exit->m_dest_level;
        if (destination->empty() && exit->m_dest_entry.empty() && !returns.empty())
            destination = &returns.back().level;
        if (destination->empty() || *destination == current_level)
            continue;

        const auto& bounds = exit->m_col_rect;
        const float dx = std::max({0.0f, bounds.m_x - (player.m_x + player.m_w),
                                       player.m_x - (bounds.m_x + bounds.m_w)});
        const float dy = std::max({0.0f, bounds.m_y - (player.m_y + player.m_h),
                                       player.m_y - (bounds.m_y + bounds.m_h)});
        const float distance = dx * dx + dy * dy;
        if (distance < nearest_distance) {
            nearest_distance = distance;
            nearest = destination;
        }
    }

    if (!nearest)
        return;
    const auto target = Resolve_Level_Path(*nearest);
    const auto is_loaded = [&target](const Level* level) { return level->Get_Filename() == target; };
    if (!target.empty() && std::none_of(objects.begin(), objects.end(), is_loaded))
        Level::Preload_Source(target);
}

void LevelManager::Update_Partner_Camera()
{
    auto* sprites = pActive_Level ? pActive_Level->Get_Sprite_Manager() : nullptr;
    auto* partner = sprites ? sprites->Get_Local_Partner() : nullptr;
    m_partner_camera->Set_Sprite_Manager(partner ? sprites : nullptr);
    m_partner_camera->Set_Split_Focus(partner
        ? std::optional<float>(partner->m_col_rect.m_x + partner->m_col_rect.m_w * 0.5f)
        : std::nullopt);
    if (!partner)
        return;
    m_partner_camera->Set_Limits(pActive_Level->Get_Camera_Limits());
    m_partner_camera->Set_Pos(partner->m_col_rect.m_x + partner->m_col_rect.m_w * 0.5f - game_res_w * 0.5f,
                              partner->m_col_rect.m_y + partner->m_col_rect.m_h - game_res_h * 0.70f);
}

void LevelManager::Update(void)
{
    if (!pActive_Level)
        return;

    Update_Partner_Camera();
    // input
    pActive_Level->Process_Input();

    // update performance timer
    pFramerate->m_perf_timer[PERF_UPDATE_PROCESS_INPUT]->Update();

    // update
    pActive_Level->Update();

    // update performance timer
    pFramerate->m_perf_timer[PERF_UPDATE_LEVEL]->Update();

    // editor
    pLevel_Editor->Update();

    // update performance timer
    pFramerate->m_perf_timer[PERF_UPDATE_LEVEL_EDITOR]->Update();

    // player
    pLevel_Player->Update();

    // update performance timer
    pFramerate->m_perf_timer[PERF_UPDATE_PLAYER]->Update();

    // player collisions
    if (!editor_enabled) {
        pLevel_Player->Collide_Move();
        pLevel_Player->Handle_Collisions();
    }

    // update performance timer
    pFramerate->m_perf_timer[PERF_UPDATE_PLAYER_COLLISIONS]->Update();

    // late update for level objects
    pActive_Level->Update_Late();

    // update performance timer
    pFramerate->m_perf_timer[PERF_UPDATE_LATE_LEVEL]->Update();

    // level collisions
    if (!editor_enabled) {
        pActive_Level->Get_Sprite_Manager()->Handle_Collision_Items();
        if (pLevel_Player->m_active && Game_Action == GA_NONE)
            Preload_Nearby_Exit();
    }

    // update performance timer
    pFramerate->m_perf_timer[PERF_UPDATE_LEVEL_COLLISIONS]->Update();

    // Camera ( update after new player position was set )
    pActive_Camera->Update();

    // update performance timer
    pFramerate->m_perf_timer[PERF_UPDATE_CAMERA]->Update();
}

void LevelManager::Draw(void)
{
    // clear
    pVideo->Clear_Screen();
    if (!pActive_Level)
        return;

    Update_Partner_Camera();
    if (!editor_enabled && m_partner_camera->m_sprite_manager && pActive_Camera == m_camera) {
        auto* sprites = pActive_Level->Get_Sprite_Manager();
        const auto draw_scene = [&](const LevelPlayer* viewer) {
            sprites->Update_Items_Valid_Draw();
            pLevel_Player->Update_Valid_Draw();
            pActive_Level->Draw_Layer_1();
            pLevel_Player->Draw();
            Draw_Network_Players();
            pActive_Level->Draw_Layer_2(LVL_DRAW, viewer);
        };
        m_camera->Set_Split_Focus(pLevel_Player->m_col_rect.m_x + pLevel_Player->m_col_rect.m_w * 0.5f);
        draw_scene(pLevel_Player);
        pVideo->Render_Split_View(false);
        m_camera->Set_Split_Focus(std::nullopt);
        pActive_Camera = m_partner_camera.get();
        pVideo->Clear_Screen();
        draw_scene(sprites->Get_Local_Partner());
        pVideo->Render_Split_View(true);
        pActive_Camera = m_camera;
        sprites->Update_Items_Valid_Draw();
        pLevel_Player->Update_Valid_Draw();
        return;
    }

    // draw level layer 1
    pActive_Level->Draw_Layer_1();

    // update performance timer
    pFramerate->m_perf_timer[PERF_DRAW_LEVEL_LAYER1]->Update();

    // player draw
    pLevel_Player->Draw();

    // update performance timer
    pFramerate->m_perf_timer[PERF_DRAW_LEVEL_PLAYER]->Update();

    // draw level layer 2
    Draw_Network_Players();
    pActive_Level->Draw_Layer_2();

    // update performance timer
    pFramerate->m_perf_timer[PERF_DRAW_LEVEL_LAYER2]->Update();

    // level editor
    pLevel_Editor->Draw();

    // update performance timer
    pFramerate->m_perf_timer[PERF_DRAW_LEVEL_EDITOR]->Update();
}

void LevelManager::Finish_Level(bool win_music /* = false */, std::string taken_exit /* = "" */)
{
    if (m_course_clear.entry_points && pActive_Level && !pActive_Level->Get_Filename().empty()) {
        auto& records = m_game_values.global;
        const auto level_name = pActive_Level->Get_Level_Name();
        const bool user_level = pActive_Level->Get_Filename().parent_path() == pResource_Manager->Get_User_Level_Directory();
        const auto level_prefix = Collection::Level_Prefix(level_name, user_level);
        const auto earned = m_course_clear.Earned_Points(gp_hud->Get_Points());
        const auto score = static_cast<std::int64_t>(
            std::min<std::uint64_t>(earned, std::numeric_limits<std::int64_t>::max()));
        Collection::Record_Level(records, level_prefix, score,
            Collection::Read(m_game_values.level, Collection::run_red_jewels), taken_exit);

        if (Game_Mode_Type != MODE_TYPE_LEVEL_CUSTOM && pActive_Overworld) {
            const auto world_prefix = Collection::World_Prefix(pActive_Overworld->Get_Name());
            if (Collection::Record_World(records, world_prefix, level_prefix, score)) {
                gp_hud->Add_Lives(1);
                gp_hud->Set_Text(_("Collection reward: extra life"));
            }
        }
    }

    if (Game_Mode_Type != MODE_TYPE_LEVEL_CUSTOM) {
        pActive_Overworld->Goto_Next_Level(taken_exit);
    }

    Return_From_Level(win_music);
}

void LevelManager::Abandon_Level()
{
    Game_Action_Data_Middle.add("unload_menu", "1");
    Return_From_Level(false);
}

void LevelManager::Return_From_Level(bool win_music)
{
    gp_hud->Reset_Elapsed_Time();

    // clear per-run data when finishing a level
    m_game_values.level.clear();
    pLevel_Player->Clear_Return();

    // custom level
    if (Game_Mode_Type == MODE_TYPE_LEVEL_CUSTOM) {
        // Enter Menu
        Game_Action = GA_ENTER_MENU;
        Game_Action_Data_Start.add("screen_fadeout_speed", "1.5");
        Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_START));
        if (pActive_Level)
            Game_Action_Data_Middle.add("menu_start_current_level", path_to_utf8(pActive_Level->Get_Filename()));
        Game_Action_Data_End.add("screen_fadein_speed", "1.5");
    }
    else {
        Game_Action = GA_ENTER_WORLD;
    }

    Game_Action_Data_Start.add("music_fadeout", "1500");
    Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_RANDOM));
    if (win_music) {
        Game_Action_Data_Middle.add("play_music", m_course_clear.Music(gp_hud->Get_Points()));
    }
    m_course_clear = {};
    // delay unload level
    Game_Action_Data_Middle.add("unload_levels", "1");
    Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_RANDOM));
}

void LevelManager::Goto_Sub_Level(std::string str_level, const std::string& str_entry, CameraMovement move_camera /* = CAMERA_MOVE_FLY */, const std::string& path_identifier /* = "" */)
{
    if (!pActive_Level)
        return;

    // if empty use same level
    if (str_level.empty()) {
        str_level = pActive_Level->Get_Level_Name();
    }

    // same level
    if (str_level.compare(pActive_Level->Get_Level_Name()) == 0) {
        pLevel_Player->Release_Item(true, true);
        pLevel_Player->Reset(false);

        // get entry
        LevelEntry* entry = pActive_Level->Get_Entry(str_entry);

        // use entry position
        if (entry) {
            pLevel_Player->Set_Pos(entry->Get_Player_Pos_X(*pLevel_Player), entry->Get_Player_Pos_Y(*pLevel_Player));
            // set invisible for warp animation
            pLevel_Player->Set_Active(false);
        }
        // not found
        else if (!str_entry.empty()) {
            cerr << "Warning : Level entry " << str_entry << " not found" << endl;
        }

        // move camera to new position
        if (move_camera != CAMERA_MOVE_NONE) {
            pFramerate->m_speed_factor = 1.0f;

            // fly to new position or move along path to new position
            if (move_camera == CAMERA_MOVE_FLY || move_camera == CAMERA_MOVE_ALONG_PATH || move_camera == CAMERA_MOVE_ALONG_PATH_BACKWARDS) {
                // move along path
                if (move_camera == CAMERA_MOVE_ALONG_PATH || move_camera == CAMERA_MOVE_ALONG_PATH_BACKWARDS) {
                    // create path state
                    PathState path_state = PathState(pActive_Level->Get_Sprite_Manager());
                    // set parent path
                    path_state.Set_Path_Identifier(path_identifier);

                    // path found
                    if (path_state.m_path) {
                        // forward
                        if (move_camera == CAMERA_MOVE_ALONG_PATH) {
                            path_state.Move_Start_Forward();
                        }
                        // backward
                        else {
                            path_state.Move_Start_Backward();
                        }

                        // start path position
                        float start_path_pos_x = path_state.m_path->m_col_rect.m_x - (game_res_w * 0.5f);
                        float start_path_pos_y = path_state.m_path->m_col_rect.m_y - (game_res_h * 0.5f);
                        // move gradually to start point
                        pActive_Camera->Move_to_Position_Gradually(start_path_pos_x + path_state.m_pos_x, start_path_pos_y + path_state.m_pos_y, 20);
                        // reset offset
                        //pActive_Camera->x_offset = 0;
                        //pActive_Camera->y_offset = 0;

                        while (true) {
                            // move along path
                            if (path_state.Path_Move(30 * pFramerate->m_speed_factor) == 0) {
                                // we can not move further along the path
                                break;
                            }

                            // update audio
                            pAudio->Update();
                            // Move camera
                            pActive_Camera->Set_Pos(start_path_pos_x + path_state.m_pos_x, start_path_pos_y + path_state.m_pos_y);

                            // keep particles on screen
                            for (SpriteList::iterator itr = pActive_Level->Get_Sprite_Manager()->objects.begin(); itr != pActive_Level->Get_Sprite_Manager()->objects.end(); ++itr) {
                                Sprite* obj = (*itr);

                                if (auto* emitter = dynamic_cast<ParticleEmitter*>(obj)) {
                                    emitter->Update_Position();
                                }
                            }

                            // draw
                            Draw_Game();

                            pVideo->Render();
                            pFramerate->Update();
                        }
                    }
                    // not found
                    else {
                        cerr << "Warning : Level path " << path_identifier << " not found" << endl;
                    }
                }

                /* fly to player position
                * also needed after the move along path or it is not smooth
                */
                pActive_Camera->Move_to_Position_Gradually(pActive_Camera->Get_Center_Pos_X(), pActive_Camera->Get_Center_Pos_Y());
            }
            // blink to new position
            else {
                Draw_Effect_Out(EFFECT_OUT_BLACK, 5);
                pActive_Camera->Center();
                Draw_Effect_In(EFFECT_IN_BLACK, 5);
            }
        }

        // warp animation
        if (entry) {
            // set back visible
            pLevel_Player->Set_Active(true);
            // activate entry
            entry->Activate(*pLevel_Player);
        }
    }
    // another level
    else {
        Level* level = NULL;
        try {
            level = pLevel_Manager->Load(str_level, true);
        }
        catch(InvalidLevelError& err) {
            gp_hud->Set_Text(_("Invalid target level."));
            pLevel_Player->DownGrade(true);
            return;
        }

        if (level) {
            Game_Action = GA_ENTER_LEVEL;
            // only fade out music if different
            if (pActive_Level->Get_Music_Filename().filename().compare(level->Get_Music_Filename().filename()) != 0) {
                Game_Action_Data_Start.add("music_fadeout", "1000");
            }
            Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_HORIZONTAL_VERTICAL));
            Game_Action_Data_Start.add("screen_fadeout_speed", "3");
            Game_Action_Data_Middle.add("load_level", str_level.c_str());
            Game_Action_Data_Middle.add("load_level_entry", str_entry.c_str());
            Game_Action_Data_Middle.add("load_level_sublevel", "1");
            Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_BLACK));
            Game_Action_Data_End.add("screen_fadein_speed", "3");
            Game_Action_Data_End.add("activate_level_entry", str_entry.c_str());
        }
    }
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

// Level information handler
LevelManager* pLevel_Manager = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
