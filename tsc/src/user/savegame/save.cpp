/***************************************************************************
 * save.cpp  -  Main savegame save object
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

#include <glibmm/base64.h>
#include "save.hpp"
#include "../../core/property_helper.hpp"
#include "../../core/game_core.hpp"
#include "../../level/level_manager.hpp"
#include "savegame_loader.hpp"

#include "../../core/string_format.hpp"
#include "../preferences.hpp"
#include <limits>
#include <locale>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <unordered_set>
#include "../../core/obj_manager.hpp"
#include "../../core/errors.hpp"
#include "../../level/level.hpp"
#include "../../objects/path.hpp"
#include "../../overworld/world_manager.hpp"
#include "../../level/level_player.hpp"
#include "../../overworld/overworld.hpp"
#include "../../core/i18n.hpp"
#include "../../core/filesystem/filesystem.hpp"
#include "../../core/filesystem/resource_manager.hpp"
#include "../../core/global_basic.hpp"
#include "../../audio/audio.hpp"
#include "../../enemies/army.hpp"
#include "../../gui/hud.hpp"
using namespace std;
using namespace TSC;

/* *** *** *** *** *** *** *** Save *** *** *** *** *** *** *** *** *** *** */

Save::Save(void)
{
    Init();
}

Save::~Save(void)
{
    for (SaveLevelList::iterator itr = m_levels.begin(); itr != m_levels.end(); ++itr) {
        delete *itr;
    }

    m_levels.clear();

    for (SaveOverworldList::iterator itr = m_overworlds.begin(); itr != m_overworlds.end(); ++itr) {
        delete *itr;
    }

    m_overworlds.clear();
}

void Save::Init(void)
{
    m_game_values = {};
    m_scene_values.clear();
    // save
    m_save_time = 0;
    m_version = 0;

    // player
    m_lives = 0;
    m_points = 0;
    m_course_clear = {};
    m_jewels = 0;
    m_player_type = 0;
    m_player_state = 0;
    m_itembox_item = 0;
    m_invincible = 0;
    m_invincible_lemon = 0;
    m_ghost_time = 0;
    m_ghost_time_mod = 0;
    m_scuba_gear = false;

    //Player state (ie power ups)
    m_player_type = 0;
    m_player_type_temp_power = 0;

    // level
    m_level_time = 0;
    // set earliest available version
    m_level_engine_version = 39;

    // overworld
    m_overworld_current_waypoint = 0;
}

Save* Save::Load_From_File(fs::path filepath)
{
    TSC_DEBUG_LOG("Loading savegame file '" << path_to_utf8(filepath) << "'\n");

    SavegameLoader loader;
    loader.parse_file(filepath);
    return loader.Take_Save();
}

std::string Save::Get_Active_Level(void)
{
    if (m_levels.empty()) {
        return "";
    }

    for (SaveLevelList::iterator itr = m_levels.begin(); itr != m_levels.end(); ++itr) {
        SaveLevel* save_level = (*itr);

        if (!save_level->Get_Snapshot() && pLevel_Manager->Get_Path(save_level->Get_Name()).empty()) {
            continue;
        }

        // if active level
        if (save_level->m_player_position) {
            return save_level->Get_Name();
        }
    }

    return "";
}

void Save::Write_To_File(fs::path filepath)
{
    xmlpp::Document doc;
    xmlpp::Element* p_root = doc.create_root_node("savegame");
    xmlpp::Element* p_node = NULL;

    // <information>
#ifdef USE_LIBXMLPP3
    p_node = p_root->add_child_element("information");
#else
    p_node = p_root->add_child("information");
#endif
    Add_Property(p_node, "version", m_version);
    Add_Property(p_node, "level_engine_version", m_level_engine_version);
    Add_Property(p_node, "save_time", static_cast<uint64_t>(m_save_time));
    Add_Property(p_node, "description", m_description);
    // </information>

    // <player>
#ifdef USE_LIBXMLPP3
    p_node = p_root->add_child_element("player");
#else
    p_node = p_root->add_child("player");
#endif
    Add_Property(p_node, "lives", m_lives);
    Add_Property(p_node, "points", m_points);
    if (m_course_clear.entry_points) {
        Add_Property(p_node, "course_clear_entry_points", *m_course_clear.entry_points);
        for (std::size_t i = 0; i < course_clear_ranks.size(); ++i) {
            const int threshold = m_course_clear.thresholds[i];
            if (threshold >= 0)
                Add_Property(p_node, Course_Clear_Threshold_Key(i), threshold);
        }
    }
    Add_Property(p_node, "goldpieces", m_jewels);
    Add_Property(p_node, "type", m_player_type);
    Add_Property(p_node, "type_temp_power", m_player_type_temp_power);
    SaveLevelObject::Write_Float(p_node, "invincible_star", m_invincible_lemon);
    SaveLevelObject::Write_Float(p_node, "invincible", m_invincible);
    SaveLevelObject::Write_Float(p_node, "ghost_time", m_ghost_time);
    SaveLevelObject::Write_Float(p_node, "ghost_time_mod", m_ghost_time_mod);
    if (m_scuba_gear)
        Add_Property(p_node, "scuba_gear", true);

    Add_Property(p_node, "state", m_player_state);
    Add_Property(p_node, "itembox_item", m_itembox_item);
    // if a level is available
    if (!m_levels.empty()) {
        Add_Property(p_node, "level_time", m_level_time);
        if (m_player_velocity) {
            SaveLevelObject::Write_Float(p_node, "player_velx", m_player_velocity->m_x);
            SaveLevelObject::Write_Float(p_node, "player_vely", m_player_velocity->m_y);
        }
        if (m_player_on_ground)
            Add_Property(p_node, "player_on_ground", *m_player_on_ground);
        if (!m_blocked_warp_exits.empty()) {
            std::string uids;
            for (const int uid : m_blocked_warp_exits) {
                if (!uids.empty())
                    uids += ' ';
                uids += std::to_string(uid);
            }
            Add_Property(p_node, "blocked_warp_exits", uids);
        }
        if (m_player_gravity)
            Add_Property(p_node, "player_gravity", static_cast<int>(*m_player_gravity));
        if (m_player_gravity_tuning) {
            std::ostringstream tuning;
            tuning.imbue(std::locale::classic());
            tuning.precision(std::numeric_limits<float>::max_digits10);
            tuning << m_player_gravity_tuning->scale << ' ' << m_player_gravity_tuning->terminal_velocity
                   << ' ' << m_player_gravity_tuning->parachute;
            Add_Property(p_node, "player_gravity_tuning", tuning.str());
        }
        if (m_player_direction)
            Add_Property(p_node, "player_direction", static_cast<int>(*m_player_direction));
        if (m_player_cinematic_pose)
            m_player_cinematic_pose->Write(p_node);
        if (m_water_submerged > 0.0f)
            SaveLevelObject::Write_Float(p_node, "water_submerged", m_water_submerged);
        if (m_quicksand_submerged > 0.0f)
            SaveLevelObject::Write_Float(p_node, "quicksand_submerged", m_quicksand_submerged);
    }
    Add_Property(p_node, "overworld_active", m_overworld_active);
    if (!m_overworld_active_id.empty())
        Add_Property(p_node, "overworld_active_id", m_overworld_active_id);
    Add_Property(p_node, "overworld_current_waypoint", m_overworld_current_waypoint);
    if (m_overworld_waypoint) {
        Add_Property(p_node, "overworld_waypoint_destination", m_overworld_waypoint->destination);
        Add_Property(p_node, "overworld_waypoint_uid", m_overworld_waypoint->uid);
    }
    // </player>

    // player return stack
    std::vector<SavePlayerReturnEntry>::const_iterator return_iter;
    for (return_iter = m_return_entries.begin(); return_iter != m_return_entries.end(); return_iter++) {
        SavePlayerReturnEntry item = *return_iter;

#ifdef USE_LIBXMLPP3
        p_node = p_root->add_child_element("return");
#else
        p_node = p_root->add_child("return");
#endif

        if (!item.m_level.empty())
            Add_Property(p_node, "level", item.m_level);
        if (!item.m_entry.empty())
            Add_Property(p_node, "entry", item.m_entry);
    }

    // levels
    SaveLevelList::const_iterator iter;
    for (iter=m_levels.begin(); iter != m_levels.end(); iter++) {
        SaveLevel* p_level = *iter;
        p_level->Save_To_Node(p_root);
    }

    // Overworlds
    SaveOverworldList::const_iterator oiter;
    for (oiter=m_overworlds.begin(); oiter != m_overworlds.end(); oiter++) {
        SaveOverworld* p_overworld = *oiter;

        // <overworld>
#ifdef USE_LIBXMLPP3
        p_node = p_root->add_child_element("overworld");
        Add_Property(p_node, "name", p_overworld->m_name);
#else
        p_node = p_root->add_child("overworld");
        Add_Property(p_node, "name", p_overworld->m_name);
#endif
        if (!p_overworld->m_world_id.empty())
            Add_Property(p_node, "world_id", p_overworld->m_world_id);

        SaveOverworldWaypointList::const_iterator wpiter;
        for (wpiter=p_overworld->m_waypoints.begin(); wpiter != p_overworld->m_waypoints.end(); wpiter++) {
            SaveOverworldWaypoint* p_wp = *wpiter;

            // skip empty waypoints
            if (p_wp->m_reference.destination.empty())
                continue;

            // <waypoint>
#ifdef USE_LIBXMLPP3
            xmlpp::Element* p_waypoint_node = p_node->add_child_element("waypoint");
#else
            xmlpp::Element* p_waypoint_node = p_node->add_child("waypoint");
#endif
            Add_Property(p_waypoint_node, "destination", p_wp->m_reference.destination);
            if (p_wp->m_reference.uid >= 0)
                Add_Property(p_waypoint_node, "waypoint_uid", p_wp->m_reference.uid);
            Add_Property(p_waypoint_node, "access", p_wp->m_access);

            for (const auto& [index, locked] : p_wp->m_exit_locks)
                Add_Property(p_waypoint_node, "waypoint_exit_" + std::to_string(index) + "_locked", locked);
            // </waypoint>
        }

        // </overworld>
    }

    const auto write_values = [p_root](const char* scope, const LevelValues& values, const std::string& level = {}) {
        for (const auto& entry : values) {
#ifdef USE_LIBXMLPP3
            auto* value = p_root->add_child_element("scoped_value");
#else
            auto* value = p_root->add_child("scoped_value");
#endif
            value->set_attribute("scope", scope);
            value->set_attribute("key", Glib::Base64::encode(entry.first));
            value->set_attribute("value", std::to_string(entry.second));
            if (!level.empty())
                value->set_attribute("level", Glib::Base64::encode(level));
        }
    };
    write_values("scene", m_scene_values);
    write_values("level", m_game_values.level);
    write_values("global", m_game_values.global);
    for (const auto& level : m_game_values.persistent)
        write_values("persistent", level.second, level.first);

    // Publish a complete save without opening the existing slot for writing.
    const auto pending = filepath.parent_path() / fs::unique_path("save-%%%%-%%%%-%%%%.tmp");
    try {
        doc.write_to_file_formatted(Glib::filename_from_utf8(path_to_utf8(pending)));
        fs::rename(pending, filepath);
    }
    catch (...) {
        boost::system::error_code ignored;
        fs::remove(pending, ignored);
        throw;
    }
    TSC_DEBUG_LOG("Wrote savegame file '" << path_to_utf8(filepath) << "'.\n");
}

/* *** *** *** *** *** SavePlayerReturnEntry *** *** *** *** *** *** *** *** */
SavePlayerReturnEntry::SavePlayerReturnEntry(const std::string& level, const std::string& entry) :
    m_level(level), m_entry(entry)
{
}

/* *** *** *** *** *** *** *** Savegame *** *** *** *** *** *** *** *** *** *** */

mrb_value Save::Create_MRuby_Object(mrb_state* p_state)
{
    // See mrb_level.cpp for why the save callback receiver uses LevelClass.
    return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "LevelClass"), &Scripting::rtTSC_Scriptable, this));
}

namespace {

Overworld* Find_Saved_Overworld(const std::string& name, const std::string& id)
{
    Overworld* match = nullptr;
    for (auto* world : pOverworld_Manager->objects) {
        const auto key = id.empty() ? world->Get_Name() : path_to_utf8(world->Get_Path().filename());
        if (key != (id.empty() ? name : id))
            continue;
        if (match)
            return nullptr;
        match = world;
    }
    // Older versions could also identify the active map by its path.
    if (!match && id.empty() && !name.empty())
        return pOverworld_Manager->Get_from_Path(utf8_to_path(name));
    return match;
}

} // namespace

int Save::Load_Game(unsigned int save_slot, bool reset_session)
{
    std::unique_ptr<Save> savegame;
    try {
        savegame.reset(Load(save_slot));
    }
    catch (const std::exception& error) {
        cerr << "Couldn't read Savegame " << save_slot << ": " << error.what() << endl;
        gp_hud->Set_Text(_("Savegame loading failed"));
        return 0;
    }
    catch (const Glib::Error& error) {
        cerr << "Couldn't read Savegame " << save_slot << ": " << error.what() << endl;
        gp_hud->Set_Text(_("Savegame loading failed"));
        return 0;
    }

    if (!savegame) {
        return 0;
    }

    // check if unsupported save
    if (savegame->m_version <= SAVEGAME_VERSION_UNSUPPORTED) {
        cerr << "Warning : Savegame " << save_slot << " : Versions " << SAVEGAME_VERSION_UNSUPPORTED << " and below are unsupported" << endl;
    }

    const bool has_saved_world = !savegame->m_overworld_active.empty() || !savegame->m_overworld_active_id.empty();
    auto* saved_active_world = has_saved_world
        ? Find_Saved_Overworld(savegame->m_overworld_active, savegame->m_overworld_active_id)
        : nullptr;
    const bool has_active_level = std::any_of(savegame->m_levels.begin(), savegame->m_levels.end(),
        [](const SaveLevel* level) { return level->m_player_position.has_value(); });
    if (!has_active_level && !saved_active_world) {
        cerr << "Couldn't restore Savegame " << save_slot << ": active overworld is missing or ambiguous" << endl;
        gp_hud->Set_Text(_("Savegame loading failed"));
        return 0;
    }

    // Resolve every scene before applying any saved state.
    const bool has_snapshots = std::any_of(savegame->m_levels.begin(), savegame->m_levels.end(),
        [](const SaveLevel* level) { return level->Get_Snapshot().has_value(); });
    const bool reuse_legacy_levels = !has_snapshots && !reset_session;
    struct PreparedLevel {
        std::unique_ptr<Level> owned_level;
        Level* scene = nullptr;
        std::vector<PreparedSpawnedObject> spawned;
    };
    std::map<fs::path, Level*> legacy_levels;
    if (reuse_legacy_levels) {
        for (auto* level : pLevel_Manager->objects)
            legacy_levels.emplace(level->Get_Filename(), level);
    }
    std::vector<PreparedLevel> prepared_levels;
    prepared_levels.reserve(savegame->m_levels.size());
    std::set<fs::path> saved_level_paths;
    for (const auto* saved_level : savegame->m_levels) {
        try {
            PreparedLevel prepared;
            fs::path filename;
            const auto& snapshot = saved_level->Get_Snapshot();
            if (!snapshot) {
                filename = pLevel_Manager->Get_Path(saved_level->Get_Name());
            }
            else {
                const auto directory = snapshot->user_level
                    ? pResource_Manager->Get_User_Level_Directory()
                    : pResource_Manager->Get_Game_Level_Directory();
                filename = directory / utf8_to_path(snapshot->filename).filename();
            }

            // A run has only one instance of each level file.
            if (!saved_level_paths.insert(filename.lexically_normal()).second)
                throw InvalidLevelError("Duplicate level file in savegame");

            const auto existing = legacy_levels.find(filename);
            if (existing != legacy_levels.end()) {
                prepared.scene = existing->second;
            }
            else {
                prepared.owned_level.reset(snapshot ? Level::Load_From_File(filename, snapshot->xml)
                                                    : Level::Load_From_File(filename));
                if (!prepared.owned_level)
                    throw InvalidLevelError("Unsupported saved level file");
                prepared.scene = prepared.owned_level.get();
                if (snapshot) {
                    const auto authored = Index_Authored_Objects(*prepared.scene->Get_Sprite_Manager());
                    const auto check_key = [&](int tag, int part) -> const Sprite& {
                        const auto found = authored.find({tag, part});
                        if (found == authored.end() || !found->second)
                            throw InvalidLevelError("Unknown authored object " + int_to_string(tag) +
                                                    ":" + int_to_string(part) + " in " + snapshot->filename);
                        return *found->second;
                    };
                    for (const auto& [tag, part] : saved_level->m_removed_authored_objects)
                        check_key(tag, part);
                    for (const auto& state : saved_level->m_level_objects) {
                        if (const auto tag = state->Read_Int("authored_tag")) {
                            const int part = state->Read_Int("authored_part").value_or(0);
                            if (!state->Matches_Type(check_key(*tag, part)))
                                throw InvalidLevelError("Mismatched type for authored object " + int_to_string(*tag) +
                                                        ":" + int_to_string(part) + " in " + snapshot->filename);
                        }
                    }
                }
                saved_level->Remove_Authored_Objects(*prepared.scene->Get_Sprite_Manager());
                if (reuse_legacy_levels)
                    legacy_levels.emplace(filename, prepared.scene);
            }

            if (!saved_level->m_spawned_definitions.empty()) {
                prepared.spawned = saved_level->Create_Spawned_Objects(
                    *prepared.scene->Get_Sprite_Manager(), savegame->m_level_engine_version);
            }
            prepared_levels.push_back(std::move(prepared));
        }
        catch (const std::exception& error) {
            cerr << "Couldn't restore Savegame Level " << saved_level->Get_Name() << ": " << error.what() << endl;
            gp_hud->Set_Text(_("Loading Level failed : ") + saved_level->Get_Name());
            return 0;
        }
        catch (const Glib::Error& error) {
            cerr << "Couldn't restore Savegame Level " << saved_level->Get_Name() << ": " << error.what() << endl;
            gp_hud->Set_Text(_("Loading Level failed : ") + saved_level->Get_Name());
            return 0;
        }
    }

    if (reset_session)
        pLevel_Player->Reset_Save();
    else if (has_snapshots && !pLevel_Manager->objects.empty())
        pLevel_Manager->Unload();

    pLevel_Manager->m_game_values = savegame->m_game_values;

    // A recoverable level without its original map must not use the previous game's map.
    Game_Mode_Type = saved_active_world ? MODE_TYPE_DEFAULT : MODE_TYPE_LEVEL_CUSTOM;

    // #### Overworld ####

    // Resolve every saved waypoint before applying progress. Multiple records
    // with conflicting states for the same live waypoint are ambiguous across world records.
    std::map<Waypoint*, const SaveOverworldWaypoint*> waypoint_updates;
    for (const auto* saved_world : savegame->m_overworlds) {
        auto* overworld = Find_Saved_Overworld(saved_world->m_name, saved_world->m_world_id);
        if (!overworld) {
            cerr << "Warning : Savegame " << save_slot << " : Overworld " << saved_world->m_name << " is missing or ambiguous" << endl;
            continue;
        }

        for (const auto* saved_waypoint : saved_world->m_waypoints) {
            auto* waypoint = saved_waypoint->m_reference.Find_Waypoint(*overworld);
            if (!waypoint) {
                cerr << "Warning : Savegame " << save_slot << " : Overworld " << saved_world->m_name
                     << " Waypoint " << saved_waypoint->m_reference.destination << " not found" << endl;
                continue;
            }

            const auto [update, inserted] = waypoint_updates.emplace(waypoint, saved_waypoint);
            if (!inserted && update->second &&
                (update->second->m_access != saved_waypoint->m_access ||
                 update->second->m_exit_locks != saved_waypoint->m_exit_locks)) {
                update->second = nullptr;
                cerr << "Warning : Savegame " << save_slot << " : Overworld " << saved_world->m_name
                     << " has conflicting records for waypoint " << saved_waypoint->m_reference.destination << endl;
            }
        }
    }

    for (const auto& [waypoint, saved_waypoint] : waypoint_updates) {
        if (!saved_waypoint)
            continue;
        waypoint->Set_Access(saved_waypoint->m_access);

        // Apply locks by exit index, even if a saved entry is missing.
        for (const auto& [index, locked] : saved_waypoint->m_exit_locks) {
            if (index < waypoint->m_exits.size())
                waypoint->m_exits[index].locked = locked;
        }
    }

    if (saved_active_world) {
        pOverworld_Manager->Set_Active(saved_active_world);
        int index = savegame->m_overworld_current_waypoint;
        if (const auto& reference = savegame->m_overworld_waypoint) {
            const auto* waypoint = reference->Find_Waypoint(*pActive_Overworld);
            const auto& waypoints = pActive_Overworld->m_waypoints;
            const auto found = std::find(waypoints.begin(), waypoints.end(), waypoint);
            index = found == waypoints.end() ? -1 : static_cast<int>(found - waypoints.begin());
        }
        if (!pOverworld_Player->Set_Waypoint(index)) {
            cerr << "Warning : Savegame " << save_slot << " : Overworld Current Waypoint is invalid" << endl;
            pOverworld_Player->Set_Waypoint(pActive_Overworld->m_player_start_waypoint);
        }
    }
    else if (has_saved_world) {
        cerr << "Warning : Savegame " << save_slot << " : Active overworld is missing or ambiguous; loading a standalone level" << endl;
    }

    // #### Level ####

    // default is world savegame
    unsigned int save_type = 2;
    SaveLevel* active_saved_level = nullptr;

    // load levels
    if (!savegame->m_levels.empty()) {
        auto prepared = prepared_levels.begin();
        for (auto* save_level : savegame->m_levels) {
            auto* level = prepared->scene;
            auto spawned = std::move(prepared->spawned);
            if (prepared->owned_level) {
                pLevel_Manager->Add(level);
                prepared->owned_level.release();
            }
            ++prepared;

            level->Restore_Flashlight_Config(save_level->m_flashlight_config);
            level->Restore_Runtime_Settings(std::move(save_level->m_runtime_settings));

            // active level
            if (save_level->m_player_position) {
                pLevel_Manager->Set_Active(level);
                level->Restore_Scene_Values(savegame->m_scene_values);
                level->Init(false);

                // if below version 9 : move y coordinate bottom to 0 and remove screen height adjustment
                if (savegame->m_version < 9) {
                    save_level->m_player_position->m_y -= 1200.0f;
                }

                // time
                gp_hud->Set_Elapsed_Time(savegame->m_level_time);

                // position
                pLevel_Player->Set_Runtime_Pos(save_level->m_player_position->m_x, save_level->m_player_position->m_y);

                // level savegame
                save_type = 1;
                active_saved_level = save_level;
            }

            // Match runtime state by the saved UID even if a collision requires a new live UID.
            std::map<int, Sprite*> spawned_by_saved_uid;
            for (const auto& [owned, state] : spawned) {
                auto* sprite = owned.get();
                if (sprite->m_uid <= 0)
                    continue;
                const auto [entry, inserted] = spawned_by_saved_uid.emplace(sprite->m_uid, sprite);
                if (!inserted)
                    entry->second = nullptr;
            }

            // Register sprites with unambiguous, free UIDs before allocating IDs for
            // the others. Script references can then resolve the original IDs.
            SpriteList restored;
            restored.reserve(spawned.size());
            auto& sprites = *level->Get_Sprite_Manager();
            std::vector<std::pair<Sprite*, SaveLevelObject*>> object_states;
            std::unordered_set<Sprite*> sprites_with_state;
            for (auto& [owned, state] : spawned) {
                auto* sprite = owned.get();
                restored.push_back(sprite);
                if (state) {
                    object_states.emplace_back(sprite, state);
                    sprites_with_state.insert(sprite);
                }
                sprite->Set_Sprite_Manager(&sprites);
                sprite->Set_Spawned(true);
                if (sprite->m_uid > 0 && spawned_by_saved_uid.at(sprite->m_uid) == sprite &&
                    !sprites.Get_by_UID(sprite->m_uid)) {
                    sprites.Add(sprite);
                    owned.release();
                }
                else {
                    sprite->m_uid = 0;
                }
            }
            // Keep ambiguous saved UIDs out of the allocator while assigning
            // replacement IDs so old references do not pick an arbitrary sprite.
            std::set<int> ambiguous_uids;
            for (const auto& [uid, sprite] : spawned_by_saved_uid) {
                if (!sprite && !sprites.Get_by_UID(uid))
                    ambiguous_uids.insert(uid);
            }
            sprites.Reserve_Loaded_UIDs(std::move(ambiguous_uids));
            for (auto& [owned, state] : spawned) {
                if (owned) {
                    sprites.Add(owned.get());
                    owned.release();
                }
            }

            sprites.Clear_Loaded_UID_Reservations();

            // Resolve links in the restored scene before applying saved progress.
            for (auto* sprite : restored)
                sprite->Init_Links();

            spawned.clear();

            std::optional<AuthoredObjectIndex> authored;
            if (save_level->Get_Snapshot())
                authored = Index_Authored_Objects(sprites);

            for (const auto& object : save_level->m_level_objects) {
                SaveLevelObject* save_object = object.get();

                Sprite* level_object = nullptr;
                if (save_object->exists("spawned_uid")) {
                    const auto found = spawned_by_saved_uid.find(save_object->Read_Int("spawned_uid").value_or(0));
                    if (found != spawned_by_saved_uid.end() && found->second && save_object->Matches_Type(*found->second))
                        level_object = found->second;
                }
                else {
                    level_object = save_object->Find_Sprite(sprites, authored ? &*authored : nullptr);
                }

                // if not anymore available
                if (!level_object) {
                    cerr << "Warning : Savegame object type " << save_object->m_type << " on x '" << save_object->Get_Value("posx") << "', y '"
                         << save_object->Get_Value("posy") << "' not available" << endl;
                    continue;
                }

                // A nested spawned record was already matched directly to
                // its definition. A legacy record must not replace it.
                if (sprites_with_state.insert(level_object).second)
                    object_states.emplace_back(level_object, save_object);
            }

            const auto restore_object = [](Sprite& sprite, SaveLevelObject& state) {
                sprite.Load_From_Savegame(&state);
                if (const auto pose = SavedCinematicPose::Read(state.m_properties))
                    pose->Restore(sprite);
            };

            // Restore paths before applying follower state.
            for (const auto& [level_object, save_object] : object_states) {
                if (dynamic_cast<Path*>(level_object))
                    restore_object(*level_object, *save_object);
            }
            for (const auto& [level_object, save_object] : object_states) {
                if (dynamic_cast<Path*>(level_object))
                    continue;
                restore_object(*level_object, *save_object);
                // Only the active level can restore an item to the primary player.
                if (auto* army = dynamic_cast<Army*>(level_object);
                    save_level->m_player_position && army && !army->m_dead && army->m_state == STA_OBJ_LINKED)
                    pLevel_Player->Carry_Shell(*army);
            }

            // Find supports only after all restored objects have their saved positions.
            for (const auto& [level_object, save_object] : object_states) {
                const auto grounded = save_object->Read_Int("actor_on_ground");
                if (auto* moving = dynamic_cast<MovingSprite*>(level_object);
                    moving && grounded && (*grounded == 0 || *grounded == 1))
                    moving->Restore_Ground_Contact(*grounded == 1);
            }

            // Suspended sublevels apply their saved scripts on entry.
            if (!save_level->m_player_position)
                level->Restore_Script_State(std::move(save_level->m_script_datas), true);
        }
    }

    // #### Player ####
    //Note: Some of these steps (ie invincibility) have to be done after level -> Init() is called above.
    //Otherwise, it will wipe them out.

    // below version 8 the state was the type
    if (savegame->m_version < 8) {
        pLevel_Player->Set_Type(static_cast<AlexType>(savegame->m_player_state), false, false);
    }
    else {
        /*Set the player's power up type.
        For ghost alex, we first set the ghost power up as the type and then set the other power up as the type,
        marking a flag for the temporary ghost power up.  Logic for both fields is not included above in the version
        8 code because version 8 save files did not have the temporary power up field saved*/
        if (savegame -> m_player_type == ALEX_GHOST) {
            pLevel_Player->Set_Type(static_cast<AlexType>(savegame->m_player_type), false, false);
            pLevel_Player->Set_Type(static_cast<AlexType>(savegame->m_player_type_temp_power), false, false, true);
        }
        else {
            pLevel_Player->Set_Type(static_cast<AlexType>(savegame->m_player_type), false, false);
        }
        if (save_type == 1 && savegame->m_player_gravity)
            pLevel_Player->Set_Gravity_Direction(*savegame->m_player_gravity);
        if (save_type == 1 && savegame->m_player_direction)
            pLevel_Player->Set_Direction(*savegame->m_player_direction);
        pLevel_Player -> Set_Moving_State(static_cast<MovingSpriteState>(savegame->m_player_state));
        if (save_type == 1 && savegame->m_player_velocity) {
            pLevel_Player->m_velx = savegame->m_player_velocity->m_x;
            pLevel_Player->m_vely = savegame->m_player_velocity->m_y;
        }
    }

    if (save_type == 1 && savegame->m_player_gravity_tuning) {
        const auto& tuning = *savegame->m_player_gravity_tuning;
        pLevel_Player->Parachute(tuning.parachute);
        pLevel_Player->Set_Gravity_Scale(tuning.scale);
        pLevel_Player->m_gravity_max = tuning.terminal_velocity;
    }
    else {
        pLevel_Player->Reset_Gravity_Tuning();
    }

    if (active_saved_level) {
        // Restoring the form or held-item images can shift the player's sprite origin.
        const auto& position = *active_saved_level->m_player_position;
        pLevel_Player->Set_Runtime_Pos(position.m_x, position.m_y);
    }

    if (save_type == 1 && savegame->m_player_cinematic_pose)
        savegame->m_player_cinematic_pose->Restore(*pLevel_Player);

    // Platforms and other surfaces have their saved positions by this point.
    if (save_type == 1 && savegame->m_player_on_ground)
        pLevel_Player->Restore_Ground_Contact(*savegame->m_player_on_ground);
    if (save_type == 1 && !savegame->m_blocked_warp_exits.empty())
        pLevel_Player->Restore_Blocked_Warp_Exits(savegame->m_blocked_warp_exits);

    //Set invincibility time and lemon time for player
    pLevel_Player -> m_invincible = savegame->m_invincible;
    pLevel_Player -> m_invincible_lemon = savegame->m_invincible_lemon;

    //If the player had less than a second of invincibility or was not invincible (value of 0), give them a
    //second of invincibility.  This is only applicable if a level save state was loaded (not a world map save state).
    if (save_type == 1 && pLevel_Player->m_invincible < speedfactor_fps) {
        pLevel_Player->m_invincible = speedfactor_fps;
    }

    pLevel_Player -> m_ghost_time = savegame->m_ghost_time;
    pLevel_Player -> m_ghost_time_mod = savegame->m_ghost_time_mod;
    pLevel_Player->Set_Scuba_Gear(savegame->m_scuba_gear);
    if (save_type == 1) {
        pLevel_Player->m_water_submerged = savegame->m_water_submerged;
        pLevel_Player->m_quicksand_submerged = savegame->m_quicksand_submerged;
    }
    else {
        pLevel_Player->Refill_Air();
    }

    pAudio->Reset_Music();
    if (save_type == 2) {
        if (!pActive_Overworld->m_musicfile.empty())
            pAudio->Play_Music(pActive_Overworld->m_musicfile, true, true, 1000);
    }
    else if (!Is_Float_Equal(pLevel_Player->m_invincible_lemon, 0.0f)) {
        // Queue the level music to resume after the invincibility track.
        pAudio->Play_Music("game/star.ogg", false, true, 500);
        pActive_Level->Play_Music(false);
    }
    else {
        pActive_Level->Play_Music(true, 1000);
    }

    gp_hud->Set_Points(savegame->m_points);
    pLevel_Manager->m_course_clear = save_type == 1 ? savegame->m_course_clear : CourseClearRun{};
    gp_hud->Set_Jewels(savegame->m_jewels);
    gp_hud->Set_Lives(savegame->m_lives);
    gp_hud->Set_Item(savegame->m_itembox_item, false);
    gp_hud->Set_Text(_("Savegame ") + int_to_string(save_slot) + _(" loaded"));

    // #### Return stack ####

    pLevel_Player->Clear_Return();
    if (!savegame->m_return_entries.empty()) {
        std::vector<SavePlayerReturnEntry>::const_iterator return_iter;
        for (return_iter = savegame->m_return_entries.begin(); return_iter != savegame->m_return_entries.end(); return_iter++) {
            pLevel_Player->Push_Return(return_iter->m_level, return_iter->m_entry);
        }
    }

    // The active level callback can now read the restored player, HUD and return stack.
    if (active_saved_level)
        pActive_Level->Restore_Script_State(std::move(active_saved_level->m_script_datas), false);

    if (save_type > 0)
        pPreferences->m_last_save_slot = static_cast<int>(save_slot);

    return save_type;
}

bool Save::Save_Game(unsigned int save_slot, std::string description)
{
    if (pLevel_Player->m_alex_type == ALEX_DEAD || gp_hud->Get_Lives() < 0) {
        cerr << "Error : Couldn't save savegame " << description << " because of invalid game state" << endl;
        return false;
    }

    if (pActive_Camera)
        pActive_Camera->Stop_Editor_Path_Preview();

    auto savegame = std::make_unique<Save>();

    // General stuff
    savegame->m_version = SAVEGAME_VERSION;
    savegame->m_level_engine_version = level_engine_version;
    savegame->m_save_time = time(NULL);
    savegame->m_description = description;
    savegame->m_jewels = gp_hud->Get_Jewels();

    savegame->m_lives = gp_hud->Get_Lives();
    savegame->m_points = gp_hud->Get_Points();
    savegame->m_player_type = pLevel_Player->m_alex_type;
    savegame->m_player_type_temp_power = pLevel_Player->m_alex_type_temp_power;
    savegame->m_invincible = pLevel_Player->m_invincible;
    savegame->m_invincible_lemon = pLevel_Player->m_invincible_lemon;
    savegame->m_ghost_time = pLevel_Player -> m_ghost_time;
    savegame->m_ghost_time_mod = pLevel_Player -> m_ghost_time_mod;
    savegame->m_scuba_gear = pLevel_Player->Has_Scuba_Gear();
    savegame->m_water_submerged = pLevel_Player->m_water_submerged;
    savegame->m_quicksand_submerged = pLevel_Player->m_quicksand_submerged;

    savegame->m_player_state = pLevel_Player->m_state;
    savegame->m_player_velocity = GLPoint(pLevel_Player->m_velx, pLevel_Player->m_vely);
    savegame->m_player_on_ground = pLevel_Player->m_ground_object != nullptr;
    savegame->m_player_gravity = pLevel_Player->Get_Gravity_Direction();
    savegame->m_player_gravity_tuning = PlayerGravityTuning{
        pLevel_Player->Get_Gravity_Scale(), pLevel_Player->m_gravity_max, pLevel_Player->m_parachute
    };
    savegame->m_player_direction = pLevel_Player->m_direction;
    savegame->m_player_cinematic_pose = SavedCinematicPose::Capture(*pLevel_Player);
    savegame->m_itembox_item = gp_hud->Get_Item();

    // player return stack
    for (std::vector<LevelPlayerReturnEntry>::const_iterator itr = pLevel_Player->m_return_stack.begin(); itr != pLevel_Player->m_return_stack.end(); itr++) {
        savegame->m_return_entries.push_back(SavePlayerReturnEntry(itr->level, itr->entry));
    }

    // if in a level
    if (pActive_Level && pActive_Level->Is_Loaded()) {
        // General info relating to all loaded levels
        savegame->m_level_time = gp_hud->Get_Elapsed_Time();
        savegame->m_course_clear = pLevel_Manager->m_course_clear;

        // Create save data for all loaded levels. Note that if a user entered
        // a sublevel, multiple levels can be loaded.
        for (vector<Level*>::iterator itr = pLevel_Manager->objects.begin(); itr != pLevel_Manager->objects.end(); ++itr) {
            Level* level = (*itr);

            if (!level->Is_Loaded()) {
                continue;
            }

            std::optional<SaveLevel::Snapshot> snapshot;
            if (!level->Get_Authored_Source().empty()) {
                const auto& filename = level->Get_Filename();
                snapshot = SaveLevel::Snapshot{path_to_utf8(filename.filename()), level->Get_Authored_Source(),
                    filename.parent_path() == pResource_Manager->Get_User_Level_Directory()};
            }
            auto* save_level = new SaveLevel(level->Get_Level_Name(), std::move(snapshot));

            // Special treatment of the active level
            if (pActive_Level == level) {
                // Preserve the live position so repeated saves do not move the player.
                save_level->m_player_position.emplace(pLevel_Player->m_pos_x, pLevel_Player->m_pos_y);
                savegame->m_blocked_warp_exits = pLevel_Player->Capture_Blocked_Warp_Exits();
            }

            // Custom data for every loaded level, including suspended sublevels.
            save_level->m_script_datas = level->Save_Script_State();
            save_level->m_flashlight_config = level->Get_Flashlight_Config();
            save_level->m_runtime_settings = level->Get_Runtime_Settings();

            save_level->m_removed_authored_objects = level->Get_Authored_Object_Keys();

            // All the sprites in the level.
            for (SpriteList::iterator itr = level->Get_Sprite_Manager()->objects.begin(); itr != level->Get_Sprite_Manager()->objects.end(); ++itr) {
                Sprite* p_obj = (*itr);

                /* Spawned objects. These cannot be in the level XML
                 * by definition, e.g. they can be generated by level
                 * script or C++ code. */
                if (p_obj->m_spawned) {
                    if (p_obj->m_suppress_save || p_obj->m_auto_destroy)
                        continue;
                    save_level->m_spawned_objects.push_back(p_obj);
                }
                else {
                    const auto key = std::make_pair(p_obj->m_authored_tag, p_obj->m_authored_part);
                    if (p_obj->m_auto_destroy && save_level->m_removed_authored_objects.count(key))
                        continue;
                    save_level->m_removed_authored_objects.erase(key);
                    save_level->m_authored_objects.push_back(p_obj);
                }
            }

            savegame->m_levels.push_back(save_level);
        }
    }

    // save overworld progress
    for (vector<Overworld*>::iterator itr = pOverworld_Manager->objects.begin(); itr != pOverworld_Manager->objects.end(); ++itr) {
        // Get Overworld
        Overworld* overworld = (*itr);

        // create Overworld
        SaveOverworld* save_overworld = new SaveOverworld();
        save_overworld->m_name = overworld->Get_Name();
        save_overworld->m_world_id = path_to_utf8(overworld->Get_Path().filename());

        // Waypoints
        for (SpriteList::iterator wp_itr = overworld->m_sprite_manager->objects.begin(); wp_itr != overworld->m_sprite_manager->objects.end(); ++wp_itr) {
            // get waypoint
            const auto* waypoint = dynamic_cast<const Waypoint*>(*wp_itr);
            if (!waypoint) {
                continue;
            }

            // create savegame waypoint
            SaveOverworldWaypoint* save_waypoint = new SaveOverworldWaypoint();

            // destination
            save_waypoint->m_reference.destination = waypoint->Get_Destination();
            save_waypoint->m_reference.uid = waypoint->m_uid;
            // set access
            save_waypoint->m_access = waypoint->m_access;
            // waypoint exits and their (un)lock state
            for (std::size_t i = 0; i < waypoint->m_exits.size(); ++i)
                save_waypoint->m_exit_locks.emplace(i, waypoint->m_exits[i].locked);
            // save
            save_overworld->m_waypoints.push_back(save_waypoint);
        }

        savegame->m_overworlds.push_back(save_overworld);
    }

    // if an overworld is active and not custom level mode
    if (pActive_Overworld && Game_Mode_Type != MODE_TYPE_LEVEL_CUSTOM) {
        // set overworld name
        savegame->m_overworld_active = pActive_Overworld->Get_Name();
        savegame->m_overworld_active_id = path_to_utf8(pActive_Overworld->Get_Path().filename());

        const int position = pOverworld_Player->Get_Waypoint_For_Save();
        const auto index = position >= 0 ? static_cast<unsigned int>(position) : pActive_Overworld->m_player_start_waypoint;
        if (const auto* waypoint = pActive_Overworld->Get_Waypoint(index)) {
            savegame->m_overworld_current_waypoint = static_cast<int>(index);
            savegame->m_overworld_waypoint = SavedWaypointReference{waypoint->Get_Destination(), waypoint->m_uid};
        }
    }

    savegame->m_game_values = pLevel_Manager->m_game_values;
    if (pActive_Level && pActive_Level->Is_Loaded())
        savegame->m_scene_values = pActive_Level->Get_Scene_Values();

    fs::path save_dir = pResource_Manager->Get_User_Savegame_Directory();
    fs::path filename = save_dir / utf8_to_path(int_to_string(save_slot) + ".tscsav");
    try {
        savegame->Write_To_File(filename);
    }
    catch (const std::exception& e) {
        cerr << "Failed to save savegame '" << filename << "': " << e.what() << endl
             << "Is the file read-only?" << endl;
        gp_hud->Set_Text(_("Couldn't save savegame ") + path_to_utf8(filename));
        return false;
    }

    // A legacy save is still the recovery copy until its replacement is published.
    for (const char* extension : {".save", ".smcsav"}) {
        const auto legacy = save_dir / utf8_to_path(int_to_string(save_slot) + extension);
        boost::system::error_code error;
        if (fs::is_regular_file(legacy, error))
            fs::remove(legacy, error);
    }

    pPreferences->m_last_save_slot = static_cast<int>(save_slot);
    gp_hud->Set_Text(_("Saved to Slot ") + int_to_string(save_slot));


    return true;
}

Save* Save::Load(unsigned int save_slot)
{
    fs::path save_dir = pResource_Manager->Get_User_Savegame_Directory();
    fs::path filename = save_dir / utf8_to_path(int_to_string(save_slot) + ".tscsav");

    Save* savegame = NULL; //The save game object read from the save state file

    //First try to load the game using the newer format
    if (File_Exists(filename)) {
        savegame = Save::Load_From_File(filename);
    }
    else {
        //If it is not in the newer tscsav format, try the older .smcsav format
        fs::path filename_smc = save_dir / utf8_to_path(int_to_string(save_slot) + ".smcsav");
        if (File_Exists(filename_smc)) {
            savegame = Save::Load_From_File(filename_smc);
        }
        else {
            //If it is not in the other two formats, try the very old .save format
            fs::path filename_old = save_dir / utf8_to_path(int_to_string(save_slot) + ".save");
            if (File_Exists(filename_old)) {
                savegame = Save::Load_From_File(filename_old);
            }
            else {
                //There is not a file in any useful format -- throw an exception
                std::stringstream ss;
                ss << "No savegame found at slot " << save_slot << " (filename '" << filename << "' or '" << filename_old << "')!";
                throw(InvalidSavegameError(save_slot, ss.str()));
            }
        }
    }

    std::unique_ptr<Save> loaded(savegame);

    // Legacy records need a separate level file. Embedded sources carry their own geometry.
    if (!savegame->m_levels.empty()) {
        for (SaveLevelList::iterator itr = savegame->m_levels.begin(); itr != savegame->m_levels.end(); ++itr) {
            SaveLevel* save_level = (*itr);
            if (save_level->Get_Snapshot())
                continue;

            fs::path filename = pLevel_Manager->Get_Path(save_level->Get_Name());
            if (filename.empty()) {
                throw(InvalidLevelError("Empty level filename!"));
            }
            if (!File_Exists(filename)) {
                std::string msg = "Level file not found: " + path_to_utf8(filename);
                throw (InvalidLevelError(msg));
            }
        }

    }

    return loaded.release();
}

std::string Save::Get_Description(unsigned int save_slot, bool only_description /* = false */)
{
    std::string str_description;

    if (!Is_Valid(save_slot)) {
        // TRANS: %u is replaced by the number of the save slot, starting with 1.
        return string_format(_("%u. Free Save"), save_slot);
    }

    // Raises exceptions if fails; caller must take care of them.
    std::unique_ptr<Save> savegame(Load(save_slot));

    // complete description
    if (!only_description) {
        str_description = int_to_string(save_slot) + ". " + savegame->m_description;

        if (savegame->m_levels.empty()) {
            str_description += " - " + savegame->m_overworld_active;
        }
        else {
            bool found_active = false;

            for (SaveLevelList::iterator itr = savegame->m_levels.begin(); itr != savegame->m_levels.end(); ++itr) {
                SaveLevel* level = (*itr);

                // if active level
                if (level->m_player_position) {
                    str_description += _(" -  Level ") + level->Get_Name();
                    found_active = true;
                    break;
                }
            }

            if (!found_active) {
                str_description += _(" -  Unknown");
            }
        }

        str_description += _(" - Date ") + Time_to_String(savegame->m_save_time, "%Y-%m-%d  %H:%M:%S");
    }
    // only the user description
    else {
        str_description = savegame->m_description;
    }

    return str_description;
}

bool Save::Is_Valid(unsigned int save_slot) const
{
    fs::path save_dir = pResource_Manager->Get_User_Savegame_Directory();
    return (File_Exists(save_dir / utf8_to_path(int_to_string(save_slot) + ".tscsav")) || File_Exists(save_dir / utf8_to_path(int_to_string(save_slot) + ".smcsav")) ||
            File_Exists(save_dir / utf8_to_path(int_to_string(save_slot) + ".save")));
}

TSC::Save* TSC::pSavegame = nullptr;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */
