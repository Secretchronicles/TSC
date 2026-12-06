/***************************************************************************
 * worlds.cpp  -  class for handling worlds data
 *
 * Copyright © 2004 - 2011 Florian Richter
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

#include "../overworld/world_manager.hpp"
#include "../core/game_core.hpp"
#include "../overworld/overworld.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../overworld/world_editor.hpp"
#include "../input/mouse.hpp"
#include "../video/animation.hpp"
#include "../core/global_basic.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** *** OverworldManager *** *** *** *** *** *** *** *** *** */

OverworldManager::OverworldManager(SpriteManager* sprite_manager)
    : ObjectManager<Overworld>()
{
    m_debug_mode = false;
    m_draw_layer = true;
    m_camera_mode = false;

    m_camera = new Camera(sprite_manager);

    Init();
}

OverworldManager::~OverworldManager(void)
{
    Delete_All();

    delete m_camera;
}

bool OverworldManager::New(std::string name)
{
    string_trim(name, ' ');

    // no name given
    if (name.empty()) {
        return false;
    }

    // name already exists
    if (Get(name)) {
        return false;
    }

    objects.push_back(new Overworld(name));

    return true;
}

void OverworldManager::Init(void)
{
    // if already loaded
    if (!objects.empty()) {
        Delete_All();
    }

    // Load Worlds
    Load_Dir(pResource_Manager->Get_User_World_Directory(), true);
    Load_Dir(pResource_Manager->Get_Game_Overworld_Directory());
}

void OverworldManager::Load_Dir(const fs::path& dir, bool user_dir /* = false */)
{
    // A standalone XML file takes precedence over a legacy directory with
    // the same name. Keep the world list sorted by the shared world ID.
    auto entries = Get_Directory_Files(dir, ".xml", true, false);
    std::vector<std::pair<fs::path, fs::path>> worlds;
    for (const auto& entry : entries) {
        if (File_Exists(entry / "world.xml"))
            worlds.emplace_back(entry.filename(), entry);
        else if (entry.extension() == ".xml" && File_Exists(entry))
            worlds.emplace_back(entry.stem(), entry);
    }
    std::sort(worlds.begin(), worlds.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.first != rhs.first)
            return lhs.first < rhs.first;
        return lhs.second > rhs.second;
    });

    for (const auto& [id, path] : worlds) {
        try {
            if (auto* existing = Get_from_Path(id)) {
                if (existing->m_description->m_user != static_cast<int>(user_dir))
                    existing->m_description->m_user = 2;
                continue;
            }

            objects.push_back(Overworld::Load_From_Path(path, user_dir));
        }
        catch (const std::exception& ex) {
            cerr << path_to_utf8(path) << " " << ex.what() << endl;
        }
    }
}

bool OverworldManager::Set_Active(const std::string& str)
{
    return Set_Active(Get(str));
}

bool OverworldManager::Set_Active(Overworld* world)
{
    if (!world) {
        return false;
    }

    pActive_Overworld = world;

    pWorld_Editor->Set_World(world);

    m_camera->Set_Sprite_Manager(world->m_sprite_manager);
    pOverworld_Player->Set_Sprite_Manager(world->m_sprite_manager);
    pOverworld_Player->Set_Overworld(world);
    pOverworld_Player->Reset();

    // pre-update animations
    for (cSprite_List::iterator itr = world->m_sprite_manager->objects.begin(); itr != world->m_sprite_manager->objects.end(); ++itr) {
        Sprite* obj = (*itr);

        if (obj->m_type == TYPE_PARTICLE_EMITTER) {
            ParticleEmitter* emitter = static_cast<ParticleEmitter*>(obj);
            emitter->Pre_Update();
        }
    }

    return true;
}

void OverworldManager::Reset(void)
{
    // FIXME: Do not assume any specific overworld!
    // default Overworld
    Set_Active("World 1");

    // Set Player to first Waypoint
    pOverworld_Player->Set_Waypoint(pActive_Overworld->m_player_start_waypoint);

    // Reset all Waypoints
    for (vector<Overworld*>::iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        (*itr)->Reset_Waypoints();
    }
}

Overworld* OverworldManager::Get(const std::string& str)
{
    Overworld* world = Get_from_Name(str);

    if (world) {
        return world;
    }

    return Get_from_Path(utf8_to_path(str));
}

Overworld* OverworldManager::Get_from_Path(const fs::path& path)
{
    for (vector<Overworld*>::const_iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        Overworld* obj = (*itr);

        if (obj->m_description->m_path == path || obj->m_description->m_path.filename() == path) {
            return obj;
        }
    }

    return NULL;
}

Overworld* OverworldManager::Get_from_Name(const std::string& name)
{
    for (vector<Overworld*>::iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        Overworld* obj = (*itr);

        if (obj->m_description->m_name.compare(name) == 0) {
            return obj;
        }
    }

    return NULL;
}

int OverworldManager::Get_Array_Num(const std::string& path) const
{
    for (unsigned int i = 0; i < objects.size(); i++) {
        if (objects[i]->m_description->m_path.compare(path) == 0) {
            return i;
        }
    }

    return -1;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

OverworldManager* pOverworld_Manager = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
