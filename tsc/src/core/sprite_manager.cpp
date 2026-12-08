/***************************************************************************
 * sprite_manager.cpp  -  Sprite Manager
 *
 * Copyright © 2005 - 2011 Florian Richter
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

#include "../core/sprite_manager.hpp"
#include "../core/game_core.hpp"
#include "../level/level_player.hpp"
#include "../input/mouse.hpp"
#include "../overworld/world_layer.hpp"
#include "../overworld/world_player.hpp"
#include "../video/animation.hpp"
#include "../enemies/enemy.hpp"
#include "../core/global_basic.hpp"
#include "../scripting/objects/mrb_uids.hpp"
#include "../scripting/scripting.hpp"

#include <algorithm>

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** SpriteManager *** *** *** *** *** *** *** *** *** *** *** */

SpriteManager::SpriteManager(unsigned int reserve_items /* = 2000 */, unsigned int zpos_items /* = 100 */)
    : ObjectManager<Sprite>()
{
    objects.reserve(reserve_items);

    m_max_uid_mark = 1; // UID 0 is reserved for the player
    m_z_pos_data.assign(zpos_items, 0.0f);
    m_z_pos_data_editor.assign(zpos_items,0.0f);
}

SpriteManager::~SpriteManager(void)
{
    Set_Scene_Player(nullptr);
    Delete_All();
}

void SpriteManager::Add_Animation(std::unique_ptr<Animation> animation)
{
    if (m_animation_manager) {
        m_animation_manager->Add(animation.get());
        animation.release();
    }
}

void SpriteManager::Add(Sprite* sprite)
{
    Add(sprite, true);
}

void SpriteManager::Add_Loaded(Sprite* sprite)
{
    Add(sprite, false);
}

void SpriteManager::Reserve_Loaded_UIDs(std::set<int> uids)
{
    m_loaded_uid_reservations = std::move(uids);
    for (const int uid : m_loaded_uid_reservations)
        m_uid_pool.erase(uid);
}

void SpriteManager::Clear_Loaded_UID_Reservations()
{
    for (const int uid : m_loaded_uid_reservations) {
        if (uid < m_max_uid_mark)
            m_uid_pool.insert(uid);
    }
    m_loaded_uid_reservations.clear();
}

void SpriteManager::Add(Sprite* sprite, bool replace_destroyed)
{
    // empty object
    if (!sprite) {
        return;
    }

    // Ensure sprites of the same layer get slightly different Z
    // coordinates. See method docs in sprite_manager.hpp for more
    //information.
    Ensure_Different_Z(sprite);

    /* If the sprite already has a UID set, we accept it as-is. This is
     * usually the case when loading a level from the XML file. Otherwise
     * we generate a unique id. */
    if (sprite->m_uid <= 0) { // No UID set
        sprite->m_uid = Generate_UID();
    }
    else { // UID set
        // A saved or authored UID may be far ahead of the generated range.
        if (sprite->m_uid >= m_max_uid_mark)
            m_sparse_uids.insert(sprite->m_uid);

        // Mark the sprite’s UID as taken
        m_uid_pool.erase(sprite->m_uid);
        m_loaded_uid_reservations.erase(sprite->m_uid);
    }

    // Runtime insertion can reuse a slot occupied by a destroyed sprite.
    if (replace_destroyed) {
        for (SpriteList::iterator itr = objects.begin(); itr != objects.end(); ++itr) {
            // get object pointer
            Sprite* obj = (*itr);

            // if destroy is set
            if (obj->m_auto_destroy && !obj->m_editor_undo_deleted) {
                // set new object
                *itr = sprite;

                Release_UID(obj);

                // delete old
                delete obj;

                return;
            }
        }
    }

    ObjectManager<Sprite>::Add(sprite);
}

void SpriteManager::Release_UID(Sprite* sprite)
{
    if (m_script_interpreter)
        Scripting::Invalidate_Cached_Sprite(m_script_interpreter->Get_MRuby_State(), sprite);
    // Legacy levels may assign the same UID to several objects.
    if (sprite->m_uid <= 0 || Get_by_UID(sprite->m_uid))
        return;

    if (sprite->m_uid >= m_max_uid_mark)
        m_sparse_uids.erase(sprite->m_uid);
    else if (!m_loaded_uid_reservations.count(sprite->m_uid))
        m_uid_pool.insert(sprite->m_uid);
}

bool SpriteManager::Delete(size_t array_num, bool delete_data)
{
    if (array_num >= objects.size())
        return false;
    auto* sprite = objects[array_num];
    sprite->Release_Riders();
    objects.erase(objects.begin() + array_num);
    Release_UID(sprite);
    if (m_scene_player == sprite)
        Set_Scene_Player(nullptr);
    if (delete_data) {
        delete sprite;
    }
    else {
        sprite->Invalidate_Collisions();
        if (auto* moving = dynamic_cast<MovingSprite*>(sprite))
            moving->Reset_On_Ground();
    }
    return true;
}

bool SpriteManager::Delete(Sprite* sprite, bool delete_data)
{
    const int array_num = Get_Array_Num(sprite);
    return array_num >= 0 && Delete(static_cast<size_t>(array_num), delete_data);
}

Sprite* SpriteManager::Copy(unsigned int identifier)
{
    if (identifier >= objects.size()) {
        return NULL;
    }

    return objects[identifier]->Copy();
}

void SpriteManager::Ensure_Different_Z(Sprite* sprite)
{
    /*The following sprites should never be placed over one another,
     * so they are excluded from the Z correction any may well have
     * equal Z coordinates. As the Z correction focuses on the
     * massivity, we would otherwise e.g. have the enemies (which are
     * mostly massive) given Z coordinates from the line of normal
     * massive tiles, causing for example flyons to appear over their
     * containing pipe (given that the flyon sprite was added after
     * the pipe sprite). */
    if (dynamic_cast<Enemy*>(sprite) ||
        dynamic_cast<ParticleEmitter*>(sprite) ||
        dynamic_cast<Waypoint*>(sprite) ||
        dynamic_cast<LayerLinePoint*>(sprite))
        return;

    // set new Z position if not higher than a prior Z of
    // the same massivity.
    if (sprite->m_pos_z <= m_z_pos_data[sprite->m_massive_type]) {
        sprite->m_pos_z = m_z_pos_data[sprite->m_massive_type] + Sprite::m_pos_z_delta;
    }
    // Same for editor
    if (sprite->m_editor_pos_z > 0.0f) {
        if (sprite->m_editor_pos_z <= m_z_pos_data_editor[sprite->m_massive_type]) {
            sprite->m_editor_pos_z = m_z_pos_data_editor[sprite->m_massive_type] + Sprite::m_pos_z_delta;
        }
    }


    // Update our Z memory for the next call of this method
    // (so this Z is not given out again!)
    if (sprite->m_pos_z > m_z_pos_data[sprite->m_massive_type]) {
        m_z_pos_data[sprite->m_massive_type] = sprite->m_pos_z;
    }

    // Same for editor Z memory
    if (sprite->m_editor_pos_z > 0.0f) {
        if (sprite->m_editor_pos_z > m_z_pos_data_editor[sprite->m_massive_type]) {
            m_z_pos_data_editor[sprite->m_massive_type] = sprite->m_editor_pos_z;
        }
    }
}

void SpriteManager::Move_To_Front(Sprite* sprite)
{
    // not needed
    if (objects.size() <= 1) {
        return;
    }

    Sprite* first = objects.front();

    // if already in front
    if (sprite == first) {
        return;
    }

    // get iterator
    SpriteList::iterator itr = std::find(objects.begin(), objects.end(), sprite);

    // not available
    if (itr == objects.end()) {
        // fixme : should not happen but it does
        return;
    }

    objects.erase(itr);
    objects.front() = sprite;
    objects.insert(objects.begin() + 1, first);

    // make it the first z position
    sprite->m_pos_z = Get_First(sprite->m_type)->m_pos_z - Sprite::m_pos_z_delta;
}

void SpriteManager::Move_To_Back(Sprite* sprite)
{
    // Sprites being configured before Add() have not received a UID yet.
    if (sprite->m_uid <= 0 || objects.size() <= 1) {
        return;
    }

    Sprite* last = objects.back();

    // if already in back
    if (sprite == last) {
        return;
    }

    // get iterator
    SpriteList::iterator itr = std::find(objects.begin(), objects.end(), sprite);

    // not available
    if (itr == objects.end()) {
        // fixme : should not happen but it does
        return;
    }

    objects.erase(itr);
    objects.back() = sprite;
    objects.insert(objects.end() - 1, last);

    // make it the last z position
    Ensure_Different_Z(sprite);
}

void SpriteManager::Delete_All(bool delayed /* = false */)
{
    // delayed
    if (delayed) {
        for (SpriteList::iterator itr = objects.begin(); itr != objects.end(); ++itr) {
            // get object pointer
            Sprite* obj = (*itr);

            obj->Destroy(); // Marks for autodestroy in SpriteManager::Add()
        }
    }
    // instant
    else {
        // remove objects that can not be auto-deleted
        for (SpriteList::iterator itr = objects.begin(); itr != objects.end();) {
            // get object pointer
            Sprite* obj = (*itr);
            if (m_script_interpreter)
                Scripting::Invalidate_Cached_Sprite(m_script_interpreter->Get_MRuby_State(), obj);

            if (obj->m_disallow_managed_delete) {
                obj->Release_Riders();
                itr = objects.erase(itr);
            }
            // increment
            else {
                ++itr;
            }
        }

        ObjectManager<Sprite>::Delete_All();
    }

    // Empty the UID pool, we have no sprites anymore
    m_uid_pool.clear();
    m_sparse_uids.clear();
    m_loaded_uid_reservations.clear();

    // clear z position data
    std::fill(m_z_pos_data.begin(), m_z_pos_data.end(), 0.0f);
    std::fill(m_z_pos_data_editor.begin(), m_z_pos_data_editor.end(), 0.0f);
}

Sprite* SpriteManager::Get_First(const SpriteType type) const
{
    Sprite* first = NULL;

    for (SpriteList::const_iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        // get object pointer
        Sprite* obj = (*itr);

        if (obj->m_type == type && (!first || obj->m_pos_z < first->m_pos_z)) {
            first = obj;
        }
    }

    // return result
    return first;
}

Sprite* SpriteManager::Get_Last(const SpriteType type) const
{
    Sprite* last = NULL;

    for (SpriteList::const_iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        // get object pointer
        Sprite* obj = (*itr);

        if (obj->m_type == type && (!last || obj->m_pos_z > last->m_pos_z)) {
            last = obj;
        }
    }

    // return result
    return last;
}

Sprite* SpriteManager::Get_from_Position(int start_pos_x, int start_pos_y, const SpriteType type /* = TYPE_UNDEFINED */, bool check_pos /* = false */) const
{
    for (SpriteList::const_iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        // get object pointer
        Sprite* obj = (*itr);

        if (static_cast<int>(obj->m_start_pos_x) != start_pos_x || static_cast<int>(obj->m_start_pos_y) != start_pos_y) {
            continue;
        }

        if (check_pos && (static_cast<int>(obj->m_pos_x) != start_pos_x || static_cast<int>(obj->m_pos_y) != start_pos_y)) {
            continue;
        }

        // if type is given
        if (type != TYPE_UNDEFINED) {
            // skip invalid type
            if (obj->m_type != type) {
                continue;
            }
        }

        // found
        return obj;
    }

    return NULL;
}

Sprite* SpriteManager::Get_by_UID(int uid) const
{
    for (SpriteList::const_iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        if ((*itr)->m_uid == uid)
            return *itr;
    }
    return NULL;
}

void SpriteManager::Set_Scene_Player(Sprite* player)
{
    if (m_scene_player == player)
        return;

    // A registered object must leave its original scene before it can move.
    if (player && player->m_sprite_manager && player->m_sprite_manager != this &&
        player->m_sprite_manager->Get_Array_Num(player) >= 0) {
        return;
    }

    if (m_scene_player) {
        const bool registered = Get_Array_Num(m_scene_player) >= 0;
        if (m_script_interpreter) {
            auto* state = m_script_interpreter->Get_MRuby_State();
            Scripting::Invalidate_Cached_Scene_Player(state);
            // The primary player keeps callbacks for returning to this level.
            if (m_scene_player != pLevel_Player && !registered)
                m_scene_player->clear_event_handlers(state);
        }
        m_scene_player->m_player_scene = nullptr;
        if (!registered && m_scene_player->m_sprite_manager == this)
            m_scene_player->Set_Sprite_Manager(nullptr);
    }

    m_scene_player = player;
    if (player) {
        if (player->m_player_scene)
            player->m_player_scene->Set_Scene_Player(nullptr);
        player->m_player_scene = this;
        player->Set_Sprite_Manager(this);
    }
}

Sprite* SpriteManager::Get_Scene_Player() const
{
    if (m_scene_player && m_scene_player->m_sprite_manager == this && !m_scene_player->m_auto_destroy)
        return m_scene_player;
    return nullptr;
}

bool SpriteManager::Has_Living_Player_In(const GLRect& region, bool include_ghosts) const
{
    const auto overlaps = [&](const Sprite* sprite) {
        const auto* player = dynamic_cast<const LevelPlayer*>(sprite);
        return player && player->m_sprite_manager == this && player->m_active && !player->m_auto_destroy &&
            player->m_alex_type != ALEX_DEAD && (include_ghosts || player->m_alex_type != ALEX_GHOST) &&
            region.Intersects(player->m_col_rect);
    };

    if (overlaps(Get_Scene_Player()))
        return true;
    return std::any_of(objects.begin(), objects.end(), [&](const Sprite* sprite) {
        return sprite->m_sprite_array == ARRAY_PLAYER && overlaps(sprite);
    });
}

bool SpriteManager::Has_Ghost_Player() const
{
    const auto is_ghost = [&](const Sprite* sprite) {
        const auto* player = dynamic_cast<const LevelPlayer*>(sprite);
        return player && player->m_sprite_manager == this && player->m_active && !player->m_auto_destroy &&
            player->m_alex_type == ALEX_GHOST;
    };

    return is_ghost(Get_Scene_Player()) || std::any_of(objects.begin(), objects.end(), [&](const Sprite* sprite) {
        return sprite->m_sprite_array == ARRAY_PLAYER && is_ghost(sprite);
    });
}

void SpriteManager::Get_Objects_sorted(SpriteList& new_objects, bool editor_sort /* = false */, bool with_player /* = false */) const
{
    new_objects = objects;

    if (auto* player = with_player ? Get_Scene_Player() : nullptr;
        player && std::find(objects.begin(), objects.end(), player) == objects.end()) {
        new_objects.push_back(player);
    }

    // z position sort
    if (!editor_sort) {
        // default
        std::sort(new_objects.begin(), new_objects.end(), ZposSort());
    }
    else {
        // Match the renderer's submission order for equal-depth sprites.
        std::stable_sort(new_objects.begin(), new_objects.end(), EditorZposSort());
    }
}

namespace {

template <typename Region>
void Append_Colliding_Objects(SpriteList& result, const SpriteList& objects, const Region& region,
                             Sprite* player, const Sprite* exclude_sprite)
{
    for (auto* object : objects) {
        if (object == exclude_sprite || object->m_auto_destroy || !region.Intersects(object->m_col_rect))
            continue;

        result.push_back(object);
        if (object == player)
            player = nullptr;
    }

    if (player && player != exclude_sprite && region.Intersects(player->m_col_rect))
        result.push_back(player);
}

} // namespace

void SpriteManager::Get_Colliding_Objects(SpriteList& col_objects, const GLRect& rect, bool with_player, const Sprite* exclude_sprite) const
{
    Append_Colliding_Objects(col_objects, objects, rect, with_player ? Get_Scene_Player() : nullptr, exclude_sprite);
}

void SpriteManager::Get_Colliding_Objects(SpriteList& col_objects, const GLCircle& circle, bool with_player, const Sprite* exclude_sprite) const
{
    Append_Colliding_Objects(col_objects, objects, circle, with_player ? Get_Scene_Player() : nullptr, exclude_sprite);
}

void SpriteManager::Handle_Collision_Items(void)
{
    for (SpriteList::iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        Sprite* obj = (*itr);

        // invalid
        if (obj->m_auto_destroy) {
            if (obj->m_collisions.size()) {
                TSC_DEBUG_LOG("Collision with a destroyed object (" << obj->Create_Name() << ")\n");
                obj->Clear_Collisions();
            }

            continue;
        }

        // collision and movement handling
        obj->Collide_Move();
        // handle found collisions
        obj->Handle_Collisions();
    }
}

unsigned int SpriteManager::Get_Size_Array(const ArrayType sprite_array)
{
    unsigned int count = 0;

    for (SpriteList::const_iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        if ((*itr)->m_sprite_array == sprite_array) {
            count++;
        }
    }

    return count;
}

/* The member m_uid_pool contains a list of all those UIDs that
 * are *not* currently in use, sorted from the smallest to
 * the greatest (not necessarily without gaps, as destroyed
 * sprites give their UID back into the pool). This allows
 * use to quickly find the next free UID without much searching
 * by just picking the very first element from m_uid_pool,
 * which, as said, is always sorted and stays so.
 *
 * However, at the level start this would mean that m_uid_pool
 * must contain infinitely many numbers reaching from 1 to ∞. Well,
 * OK, not ∞, because CEGUI’s XML handler can only handle the
 * bare `int' type and is hence limited to INT_MAX. As we don’t want
 * to allocate space for all those possible UIDs which we will likely
 * never need right from the start on, we instead just allocate the
 * next ten UIDs for the pool if it is empty, remembering the new
 * highest possible UID in m_max_uid_mark. */
int SpriteManager::Generate_UID()
{
    // Allocate 10 new UIDs if the pool is empty
    while (m_uid_pool.empty())
        Allocate_UIDs(static_cast<long>(m_max_uid_mark) + 10);

    // Pool is not empty, return the first available UID.
    std::set<int>::const_iterator iter = m_uid_pool.begin();
    int id = *iter;
    m_uid_pool.erase(iter);
    return id;
}

// We need `long', because we must check an `int' overflow (see below)
void SpriteManager::Allocate_UIDs(long new_max_uid_mark)
{
    // The pool can’t be shrinked
    if (new_max_uid_mark <= m_max_uid_mark)
        return;

    // int is the only type CEGUI’s XML handler can handle. Therefore, we
    // must refuse the generation of new UIDs beyond the maximum of what an
    // int can hold.
    if (new_max_uid_mark >= INT_MAX)
        throw(std::range_error("Too many sprites, unable to generate further UIDs!"));

    // Actually allocate the numbers for the UID pool
    for (int i = m_max_uid_mark; i < static_cast<int>(new_max_uid_mark); i++) { // new_max_uid_mark is guaranteed to be < INT_MAX
        if (!m_sparse_uids.erase(i) && !m_loaded_uid_reservations.count(i))
            m_uid_pool.insert(i);
    }

    // Remember the new maximum. Note that by checking INT_MAX, we have
    // ensured the values fits into an int.
    m_max_uid_mark = static_cast<int>(new_max_uid_mark);
}

bool SpriteManager::Is_UID_In_Use(int uid)
{
    // The "invalid UID" always is in use
    if (uid == 0)
        return true;

    if (uid >= m_max_uid_mark)
        return m_sparse_uids.count(uid) || m_loaded_uid_reservations.count(uid);

    if (m_uid_pool.find(uid) == m_uid_pool.end())
        return true;

    return false;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
