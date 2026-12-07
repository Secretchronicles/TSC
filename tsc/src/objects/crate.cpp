/***************************************************************************
 * crate.cpp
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
#include "crate.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/i18n.hpp"
#include "../core/property_helper.hpp"
#include "../core/game_core.hpp"
#include "../audio/audio.hpp"
#include "../video/animation.hpp"
#include "../level/level_player.hpp"
#include "../user/savegame/save.hpp"
#include "../enemies/enemy.hpp"

using namespace TSC;

Crate::Crate(SpriteManager* p_sprite_manager)
    : MovingSprite(p_sprite_manager, "crate")
{
    Init();
}

Crate::Crate(XmlAttributes& attributes, SpriteManager* p_sprite_manager)
    : MovingSprite(p_sprite_manager, "crate")
{
    Init();
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

Crate* Crate::Create_Copy() const
{
    Crate* p_crate = new Crate(m_sprite_manager);
    p_crate->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    return p_crate;
}

Crate::~Crate()
{
    //
}

void Crate::Init()
{
    m_type = TYPE_CRATE;
    m_blowable = true;
    m_sprite_array = ARRAY_ACTIVE;
    m_massive_type = MASS_MASSIVE;
    m_pos_z = m_pos_z_massive_start;
    m_name = _("Crate");
    m_gravity_max = 22.0f;
    m_crate_state = CRATE_STAND;

    m_can_be_on_ground = true;
    m_can_be_ground = true;
    Set_Scale_Directions(true, true, true, true);

    Clear_Images();
    Add_Image_Set("main", "blocks/extra/crate.imgset");
    Set_Image_Set("main", true);
}

void Crate::Load_From_Savegame(SaveLevelObject* save_object)
{
    MovingSprite::Load_From_Savegame(save_object);

    if (!save_object->exists("crate_state"))
        return;

    const int state = string_to_int(save_object->Get_Value("crate_state"));
    if (state < CRATE_DEAD || state > CRATE_SLIDE)
        return;

    m_crate_state = static_cast<CrateState>(state);
    if (m_crate_state == CRATE_DEAD) {
        m_massive_type = MASS_PASSIVE;
        Set_Active(false);
    }
}

bool Crate::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    MovingSprite::Save_To_Savegame_XML_Node(element);
    Add_Property(element, "crate_state", static_cast<int>(m_crate_state));
    return true;
}

void Crate::Update()
{
    if (!Can_Update_In_Range())
        return;
    if (m_crate_state == CRATE_DEAD)
        return;

    MovingSprite::Update();

    // MovingSprite::Update does not call Sprite::Update, so update animation directly
    Update_Animation();

    // Slow down if moving
    if (m_crate_state == CRATE_SLIDE && !Is_Float_Equal(m_velx, 0.0f)) {
        Add_Velocity_X(-m_velx * 0.2f);

        // Stop tolerance
        if (m_velx > -0.3f && m_velx < 0.3f) {
            m_velx = 0.0f;
            m_crate_state = CRATE_STAND;
        }
    }
}

std::string Crate::Get_XML_Type_Name()
{
    return "crate";
}

xmlpp::Element* Crate::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = MovingSprite::Save_To_XML_Node(p_element);

    // No configuration currently

    return p_node;
}

void Crate::Handle_Collision_Player(ObjectCollision* p_collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(p_collision->m_obj);
    if (!player || m_crate_state == CRATE_DEAD)
        return;

    if (p_collision->m_direction == DIR_LEFT)
        m_velx = 20.0f;
    else if (p_collision->m_direction == DIR_RIGHT)
        m_velx = -20.0f;
    else if (p_collision->m_direction == DIR_BOTTOM) {
        // If the crate is moving down, it fell onto the player.
        if (m_vely > 0.5f)
            player->DownGrade_Player();
        return;
    }
    else // unsupported direction
        return;

    m_crate_state = CRATE_SLIDE;
    pAudio->Play_Sound("wood_1.ogg");
}

void Crate::Handle_out_of_Level(ObjectDirection dir)
{
    // abyss
    if (dir == DIR_BOTTOM) {
        m_crate_state = CRATE_DEAD;
        m_massive_type = MASS_PASSIVE;
        Set_Active(false);
    }

    // Don’t move it outside right/left level edge
    if (dir == DIR_LEFT)
        Set_Pos_X(pActive_Camera->m_limit_rect.m_x - m_col_pos.m_x);
    else if (dir == DIR_RIGHT)
        Set_Pos_X(pActive_Camera->m_limit_rect.m_x + pActive_Camera->m_limit_rect.m_w - m_col_pos.m_x - m_col_rect.m_w - 0.01f);

}

void Crate::Smash()
{
    m_crate_state = CRATE_DEAD;
    m_massive_type = MASS_PASSIVE;
    Set_Active(false);
    pAudio->Play_Sound("stomp_1.ogg");
    Smash_Animation();

    // Release actors supported by this crate, including those with sideways gravity.
    auto release_rider = [this](Sprite* sprite) {
        if (auto* rider = dynamic_cast<MovingSprite*>(sprite); rider && rider->Is_Supported_By(*this))
            rider->Reset_On_Ground();
    };

    for (auto* sprite : m_sprite_manager->objects)
        release_rider(sprite);
    release_rider(m_sprite_manager->Get_Scene_Player());
}

void Crate::Smash_Animation()
{
    auto p_em = std::make_unique<ParticleEmitter>(m_sprite_manager);
    p_em->Set_Emitter_Rect(m_col_rect);
    p_em->Set_Quota(4);
    p_em->Set_Pos_Z(Sprite::m_pos_z_front_passive_start + 0.01f);
    p_em->Set_Image(pVideo->Get_Surface("animation/particles/axis.png"));
    p_em->Set_Color(orange);
    p_em->Set_Time_to_Live(10.0f);
    p_em->Set_Scale(0.5f);
    p_em->Set_Const_Rotation_Z(20.0f, 5.0f);
    p_em->Set_Vertical_Gravity(2.5f, 0.5f);
    p_em->Set_Horizontal_Gravity(1.0f, 0.5f);
    p_em->Set_Emitter_Time_to_Live(0.0f); // Only emit exactly...
    p_em->Emit();                         // ...a single time.

    p_em->Set_Horizontal_Gravity(-1.0f, -0.5f);
    p_em->Emit();
    if (m_sprite_manager)
        m_sprite_manager->Add_Animation(std::move(p_em));
}

namespace TSC {
namespace {

const bool registered_crate = Register_Level_Object<Crate>("crate");

} // namespace
} // namespace TSC
