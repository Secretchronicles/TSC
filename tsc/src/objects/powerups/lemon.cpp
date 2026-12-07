/***************************************************************************
 * lemon.cpp  -  jumping lemon class
 *
 * Copyright © 2006 - 2011 Florian Richter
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

#include "../../level/object_factory.hpp"
#include "lemon.hpp"
#include "../../core/xml_attributes.hpp"
#include "../../level/level_player.hpp"
#include "../../core/framerate.hpp"
#include "../../video/animation.hpp"
#include "../../core/sprite_manager.hpp"
#include "../../core/i18n.hpp"
#include "../../core/game_core.hpp"

namespace TSC {

/* *** *** *** *** *** *** Lemon *** *** *** *** *** *** *** *** *** *** *** */

Lemon::Lemon(SpriteManager* sprite_manager)
    : PowerUp(sprite_manager)
{
    Lemon::Init();
}

Lemon::Lemon(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : PowerUp(attributes, sprite_manager)
{
    Lemon::Init();

    // Position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);
}

Lemon::~Lemon(void)
{
    //
}

void Lemon::Init(void)
{
    m_type = TYPE_LEMON;
    m_pos_z = 0.053f;

    m_direction = DIR_RIGHT;
    m_anim_counter = 0;
    m_glim_mod = true;
    m_glim_counter = 0;

    m_velx = 5;

    Clear_Images();
    Add_Image_Set("main", "game/items/lemon.imgset");
    Set_Image_Set("main", true);

    m_name = _("Lemon");
}

Lemon* Lemon::Create_Copy() const
{
    Lemon* lemon = new Lemon(m_sprite_manager);
    lemon->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    lemon->Set_Wings(Has_Wings());
    return lemon;
}

void Lemon::Apply_To_Player(LevelPlayer& player)
{
    // animation
    Generate_Particles(m_pos_x + m_col_rect.m_w * 0.5f, m_pos_y + m_col_rect.m_h * 0.5f, true, 20);

    // activate lemon
    player.Get_Item(TYPE_LEMON);

    // if spawned destroy
    if (m_spawned) {
        Destroy();
    }
    // disable
    else {
        Set_Active(false);
    }
}

void Lemon::Update(void)
{
    if (!Can_Update_In_Range()) {
        return;
    }
    Update_Animation();

    // Add gravity only when the lemon is not hovering.
    if (!Has_Wings())
        Apply_Gravity(1.8f);

    // Update animation frames
    Update_Animation();

    // rotate
    if (m_vely < 0.0f) {
        Add_Rotation_Z((5 - (m_vely / 2.5f)) * pFramerate->m_speed_factor);
    }
    // rotate back to 0 if falling
    else {
        if (m_rotation > 5.0f && m_rotation <= 175.0f) {
            Add_Rotation_Z((5 - (m_vely / 1.2f)) * pFramerate->m_speed_factor);
        }
        else if (m_rotation < 355 && m_rotation > 185) {
            Add_Rotation_Z((-5 + (m_vely / 1.2f)) * pFramerate->m_speed_factor);
        }
    }

    // generate small particles
    m_anim_counter += 1.1f * pFramerate->m_speed_factor;

    if (m_anim_counter > 1.0f) {
        Generate_Particles(m_pos_x, m_pos_y, true, static_cast<int>(m_anim_counter));
        m_anim_counter -= static_cast<int>(m_anim_counter);
    }

    // glim animation
    if (m_glim_mod) {
        m_glim_counter += pFramerate->m_speed_factor * 0.2f;

        if (m_glim_counter > 1.0f) {
            m_glim_counter = 1.0f;
            m_glim_mod = false;
        }
    }
    else {
        m_glim_counter -= pFramerate->m_speed_factor * 0.2f;

        if (m_glim_counter < 0.0f) {
            m_glim_counter = 0.0f;
            m_glim_mod = true;
        }
    }
}

void Lemon::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    Set_Color_Combine(m_glim_counter / 0.8f, m_glim_counter / 0.9f, m_glim_counter, GL_ADD);

    PowerUp::Draw();
}

void Lemon::Generate_Particles(float x /* = 0.0f */, float y /* = 0.0f */, bool random /* = true */, unsigned int quota /* = 2 */) const
{
    if (Is_Float_Equal(x, 0.0f)) {
        x = m_pos_x;
    }

    if (Is_Float_Equal(y, 0.0f)) {
        y = m_pos_y;
    }

    // set particle color
    Color particle_color = green;
    particle_color.green += static_cast<uint8_t>(m_glim_counter / 5);
    particle_color.blue += static_cast<uint8_t>(m_glim_counter / 1.5f);

    // create emitter
    auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
    anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
    anim->Set_Pos_Z(m_pos_z + 0.0001f);

    if (random) {
        anim->Set_Emitter_Rect(x, y, m_col_rect.m_w * 0.9f, m_col_rect.m_h * 0.9f);
    }
    // no random position
    else {
        anim->Set_Emitter_Rect(x, y);
        // emit upwards
        anim->Set_Direction_Range(180, 180);
    }
    anim->Set_Quota(quota);
    anim->Set_Time_to_Live(0.4f);
    anim->Set_Fading_Alpha(true);
    anim->Set_Fading_Size(true);
    anim->Set_Speed(1.5f, 0.5f);
    anim->Set_Scale(0.15f);
    anim->Set_Color(particle_color);
    anim->Set_Blending(BLEND_ADD);
    anim->Set_Const_Rotation_Z(-5, 10);
    anim->Emit();
    if (m_sprite_manager)
        m_sprite_manager->Add_Animation(std::move(anim));
}

void Lemon::Handle_Collision_Massive(ObjectCollision* collision)
{
    if (collision->m_direction == DIR_RIGHT || collision->m_direction == DIR_LEFT) {
        Turn_Around(collision->m_direction);
    }
    else if (collision->m_direction == DIR_UP) {
        m_vely = -(m_vely * 0.3f);
    }
    else if (collision->m_direction == DIR_DOWN) {
        if (m_ground_object) {
            // clamp x to the ground object position
            const float clamped_x = Clamp(m_rect.m_x + (m_rect.m_w / 2), m_ground_object->m_col_rect.m_x, m_ground_object->m_col_rect.m_x + m_ground_object->m_col_rect.m_w);
            Generate_Particles(clamped_x, m_ground_object->m_col_rect.m_y, false, 5);
        }

        m_vely = -25.0f;
    }
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

const bool registered_lemon = Register_Level_Object<Lemon>("item", "lemon");

const bool registered_jstar = Register_Level_Object<Lemon>("item", "jstar");

} // namespace
} // namespace TSC
