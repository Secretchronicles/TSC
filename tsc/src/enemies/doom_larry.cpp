/***************************************************************************
 * doom_larry.cpp - Run or die.
 *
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

#include "../level/object_factory.hpp"
#include "doom_larry.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/game_core.hpp"
#include "../core/framerate.hpp"
#include "../core/property_helper.hpp"
#include "../audio/audio.hpp"
#include "../gui/hud.hpp"
#include "../scripting/events/downgrade_event.hpp"
#include "../user/savegame/save_level.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/i18n.hpp"
#include "../level/level_player.hpp"
#include "../level/level.hpp"
#include "../video/animation.hpp"
#include "../objects/box.hpp"
#include "../objects/crate.hpp"

using namespace TSC;

DoomLarry::DoomLarry(SpriteManager* p_sprite_manager)
    : Larry(p_sprite_manager)
{
    Init();
}

DoomLarry::DoomLarry(XmlAttributes& attributes, SpriteManager* p_sprite_manager)
    : Larry(p_sprite_manager)
{
    Init();

    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
    Set_Direction(Get_Direction_Id(attributes.fetch("direction", Get_Direction_Name(m_start_direction))));
}

DoomLarry::~DoomLarry()
{
    //
}

void DoomLarry::Init()
{
    //The Doom_Larry constructor will have called the Larry constructor, creating an image set full of grey Larry
    //images that we do not want
    //Remove them so that they can be replaced with Doom Larry images.  If Init() is called again, this clear will
    //also be needed again.
    Clear_Images(true, true);

    m_type = TYPE_DOOM_LARRY;
    m_name = "Doom Larry";
    m_pos_z = 0.09f;
    m_gravity_max = 29.0f;

    m_kill_points = 300;
    m_fire_resistant = false;
    m_ice_resistance = 1.0f;
    m_can_be_hit_from_shell = true;
    m_explosion_counter = 0.0f;
    m_kill_sound = "enemy/larry/red/die.ogg";

    Add_Image_Set("walk", "enemy/larry/red/walk.imgset");
    Add_Image_Set("walk_turn", "enemy/larry/red/walk_turn.imgset", 0, &m_walk_turn_start, &m_walk_turn_end);
    Add_Image_Set("run", "enemy/larry/red/run.imgset");
    Add_Image_Set("run_turn", "enemy/larry/red/run_turn.imgset", 0, &m_run_turn_start, &m_run_turn_end);
    Add_Image_Set("action", "enemy/larry/red/action.imgset", 0, &m_action_start, &m_action_end);

    m_state = STA_STAY;         //This triggers logic in method Set_Moving_State to reset the start image after having called method Clear_Images above
    Set_Moving_State(STA_WALK);
    Set_Direction(DIR_RIGHT);
}

DoomLarry* DoomLarry::Create_Copy() const
{
    DoomLarry* p_dl = new DoomLarry(m_sprite_manager);
    p_dl->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    p_dl->Set_Direction(m_start_direction);
    return p_dl;
}

std::string DoomLarry::Get_XML_Type_Name()
{
    return "doom_larry";
}

void DoomLarry::Kill_Objects_in_Explosion_Range()
{
    GLCircle explosion_radius(m_pos_x + m_rect.m_w / 2.0,
                               m_pos_y + m_rect.m_h / 2.0,
                               200.0f);

    // Find all objects we can destroy (note that if another
    // Larry is inside this radius, he will explode likewise
    // and check himself for further destructions in his radius)
    SpriteList objects;
    pActive_Level->m_sprite_manager->Get_Colliding_Objects(objects, explosion_radius, true, this);

    // DESTROY ’EM ALL.
    // Alex WILL be killed instantly.
    SpriteList::iterator iter;
    for (iter=objects.begin(); iter != objects.end(); iter++) {
        Sprite* p_obj = *iter;
        Enemy* p_enemy = NULL;
        BaseBox* p_box = NULL;
        Crate* p_crate = NULL;

        if (p_obj == pLevel_Player)
            pLevel_Player->DownGrade_Player(true, true);
        else if ((p_enemy = dynamic_cast<Enemy*>(p_obj)))
            p_enemy->DownGrade(true);
        else if ((p_box = dynamic_cast<BaseBox*>(p_obj)))
            p_box->Activate();
        else if ((p_crate = dynamic_cast<Crate*>(p_obj)))
            p_crate->Smash();
    }
}

MegaLarry::MegaLarry(SpriteManager* manager) : DoomLarry(manager)
{
    Init();
}

MegaLarry::MegaLarry(XmlAttributes& attributes, SpriteManager* manager) : DoomLarry(attributes, manager)
{
    Init();
}

void MegaLarry::Init()
{
    m_type = TYPE_MEGA_LARRY;
    m_name = "Mega Larry";
    m_kill_points = 750;
    Set_Custom_Scale(1.75f);
}

MegaLarry* MegaLarry::Create_Copy() const
{
    auto* copy = new MegaLarry(m_sprite_manager);
    copy->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    copy->Set_Direction(m_start_direction);
    return copy;
}

std::string MegaLarry::Get_XML_Type_Name()
{
    return "mega_larry";
}

void MegaLarry::Update_Health_Meter() const
{
    if (pActive_Level && pActive_Level->m_sprite_manager == m_sprite_manager && Game_Mode == MODE_LEVEL) {
        const auto health = m_hits > 0
            ? std::optional<float>(static_cast<float>(m_hits) / max_hits) : std::nullopt;
        if (pActive_Level->m_boss_health != health) {
            pActive_Level->m_boss_health = health;
            gp_hud->Set_Boss_Health(health);
        }
    }
}

void MegaLarry::Update()
{
    m_hit_cooldown = std::max(0.0f, m_hit_cooldown - pFramerate->m_speed_factor);
    if (m_dead) {
        Enemy::Update();
        return;
    }
    if (Can_Update_In_Range())
        Update_Health_Meter();
    Larry::Update();
}

void MegaLarry::DownGrade(bool)
{
    if (m_dead || m_hits == 0 || m_hit_cooldown > 0.0f)
        return;

    --m_hits;
    m_hit_cooldown = 30.0f;
    Update_Health_Meter();
    Scripting::DowngradeEvent event(max_hits - m_hits, max_hits);
    event.Fire(pActive_Level->m_mruby, this);

    if (m_hits == 0) {
        Larry::DownGrade(true);
    }
    else if (m_state != STA_RUN) {
        m_explosion_counter = 0.0f;
        Fuse();
    }
}

void MegaLarry::On_Fuse_Expired()
{
    pAudio->Play_Sound(m_kill_sound);
    Explosion_Animation();
    m_explosion_counter = 0.0f;
    Set_Moving_State(STA_WALK);
    Kill_Objects_in_Explosion_Range();
}

void MegaLarry::Kill_Objects_in_Explosion_Range()
{
    // Use Larry's normal blast so surviving Alex can still finish the fight.
    Larry::Kill_Objects_in_Explosion_Range();
}

void MegaLarry::Load_From_Savegame(SaveLevelObject* save)
{
    if (save->exists("boss_hits"))
        m_hits = std::clamp(string_to_int(save->Get_Value("boss_hits")), 0, max_hits);
    DoomLarry::Load_From_Savegame(save);
    if (m_dead || m_hits == 0) {
        m_hits = 0;
        Set_Active(false);
    }
    else if (m_state == STA_RUN) {
        // The base loader restores the raw state, so reselect the running images.
        m_state = STA_STAY;
        Set_Moving_State(STA_RUN);
        m_velx_max = 3.0f;
        m_explosion_counter = std::max(0.0f, string_to_float(save->Get_Value("boss_fuse")));
    }
}

bool MegaLarry::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    if (!DoomLarry::Save_To_Savegame_XML_Node(element))
        return false;
    Add_Property(element, "boss_hits", m_hits);
    if (!m_dead && m_state == STA_RUN)
        Add_Property(element, "boss_fuse", m_explosion_counter);
    return true;
}

namespace TSC {
namespace {

const bool registered_doom_larry = Register_Level_Object<DoomLarry>("enemy", "doom_larry");
const bool registered_mega_larry = Register_Level_Object<MegaLarry>("enemy", "mega_larry");

} // namespace
} // namespace TSC
