/***************************************************************************
 * spinbox.cpp  -  spinning box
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

#include <algorithm>

#include "../level/object_factory.hpp"
#include "../objects/spinbox.hpp"
#include "jewel.hpp"
#include "../objects/powerups/powerup.hpp"
#include "../enemies/enemy.hpp"
#include "../level/level_player.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../audio/audio.hpp"
#include "../video/animation.hpp"
#include "../core/sprite_manager.hpp"
#include "../user/savegame/save.hpp"

namespace TSC {

/* *** *** *** *** *** *** *** *** SpinBox *** *** *** *** *** *** *** *** *** */

SpinBox::SpinBox(SpriteManager* sprite_manager)
    : BaseBox(sprite_manager)
{
    SpinBox::Init();
}

SpinBox::SpinBox(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : BaseBox(sprite_manager)
{
    SpinBox::Init();
    Load_Box_Properties(attributes);
    Set_Breakable(attributes.fetch<bool>("breakable", false));
}

SpinBox::~SpinBox(void)
{

}

void SpinBox::Init(void)
{
    m_type = TYPE_SPIN_BOX;
    box_type = m_type;
    m_name = _("Spinbox");
    m_camera_range = 5000;
    m_can_be_on_ground = false;

    m_spin_counter = 0.0f;
    m_spin = false;

    // default is infinite times activate-able
    Set_Useable_Count(-1, true);
    // Spinbox Animation
    Set_Animation_Type("Spin");

    // editor image
    m_item_image = pVideo->Get_Surface("game/arrow/small/white/up.png");
}

SpinBox* SpinBox::Create_Copy() const
{
    SpinBox* spinbox = new SpinBox(m_sprite_manager);
    spinbox->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    spinbox->Set_Invisible(m_box_invisible);
    spinbox->Set_Useable_Count(m_start_useable_count, true);
    spinbox->Set_Breakable(m_breakable);
    return spinbox;
}

xmlpp::Element* SpinBox::Save_To_XML_Node(xmlpp::Element* p_element)
{
    auto* box = BaseBox::Save_To_XML_Node(p_element);
    if (m_breakable)
        Add_Property(box, "breakable", 1);
    return box;
}

void SpinBox::Load_From_Savegame(SaveLevelObject* save_object)
{
    BaseBox::Load_From_Savegame(save_object);

    if (m_breakable) {
        if (save_object->exists("broken") && string_to_int(save_object->Get_Value("broken")))
            Set_Broken();
        return;
    }
    if (save_object->exists("spin_counter")) {
        // Restore the spin without firing the activation event or using another charge.
        Start_Spinning();
        m_spin_counter = std::max(0.0f, save_object->Read_Float("spin_counter").value_or(0.0f));
        const int frame = save_object->Read_Int("spin_frame").value_or(0);
        if (frame >= 0 && frame <= m_anim_img_end - m_anim_img_start) {
            Set_Image_Num(m_anim_img_start + frame);
            m_anim_counter = std::max(0, save_object->Read_Int("spin_frame_elapsed").value_or(0));
        }
    }
    else if (m_spin) {
        Stop();
    }
    else if (m_useable_count == 0) {
        Set_Image_Set("disabled");
    }
}

bool SpinBox::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    BaseBox::Save_To_Savegame_XML_Node(p_element);

    if (m_broken)
        Add_Property(p_element, "broken", 1);

    // spin counter
    if (m_spin) {
        SaveLevelObject::Write_Float(p_element, "spin_counter", m_spin_counter);
        if (m_curr_img >= m_anim_img_start && m_curr_img <= m_anim_img_end) {
            Add_Property(p_element, "spin_frame", m_curr_img - m_anim_img_start);
            Add_Property(p_element, "spin_frame_elapsed", m_anim_counter);
        }
    }

    return true;
}

void SpinBox::Set_Breakable(bool enabled)
{
    m_breakable = enabled;
    if (m_breakable) {
        m_name = _("Breakable Box");
        Set_Animation_Type("Default");
    }
}

void SpinBox::Set_Broken()
{
    m_broken = true;
    m_massive_type = MASS_PASSIVE;
    Set_Active(false);
}

void SpinBox::Activate(void)
{
    if (m_breakable) {
        if (m_broken || m_activation_in_progress)
            return;
        Set_Broken();
        Run_Activation();

        pAudio->Play_Sound("stomp_1.ogg");
        auto debris = std::make_unique<ParticleEmitter>(m_sprite_manager);
        debris->Set_Image(pVideo->Get_Surface("animation/particles/axis.png"));
        debris->Set_Emitter_Rect(m_col_rect);
        debris->Set_Quota(12);
        debris->Set_Pos_Z(m_pos_z);
        debris->Set_Color(orange);
        debris->Set_Scale(0.35f, 0.1f);
        debris->Set_Speed(3.0f, 2.0f);
        debris->Set_Vertical_Gravity(1.0f, 0.5f);
        debris->Set_Time_to_Live(0.5f, 0.3f);
        debris->Emit();
        if (m_sprite_manager)
            m_sprite_manager->Add_Animation(std::move(debris));
        return;
    }

    // An exhausted box cannot start spinning again.
    if (m_spin || m_useable_count == 0)
        return;

    const auto source_id = Get_Collision_Id();
    if (Run_Activation() && Get_Collision_Id() == source_id)
        Start_Spinning();
}

void SpinBox::Start_Spinning()
{
    m_spin = true;
    Update_Valid_Update();
    // passive box for spinning
    m_massive_type = MASS_PASSIVE;

    m_spin_counter = 0.0f;
    // enable animation
    Set_Image_Set("spin");
}

void SpinBox::Stop(void)
{
    // already stopped spinning
    if (!m_spin) {
        return;
    }

    // disabled image
    if (!m_useable_count) {
        Set_Image_Set("disabled");
    }
    // default image
    else {
        Set_Image_Set("main");
    }
    // reset
    m_spin = false;
    Update_Valid_Update();
    m_spin_counter = 0.0f;

    // back to a massive box
    m_massive_type = MASS_MASSIVE;
}

void SpinBox::Update(void)
{
    if (!Can_Update_In_Range()) {
        return;
    }

    BaseBox::Update();

    if (m_spin) {
        m_spin_counter += pFramerate->m_speed_factor;

        // spinning animation finished
        if (m_curr_img == m_anim_img_start) {
            // spinning time finished
            if (m_spin_counter > speedfactor_fps * 5) {
                // reset spin counter
                m_spin_counter = 0.0f;
                // set to massive for collision check
                m_massive_type = MASS_MASSIVE;
                // Passive powerups can still get trapped when the box becomes solid.
                SpriteList overlaps;
                if (m_sprite_manager)
                    m_sprite_manager->Get_Colliding_Objects(overlaps, m_col_rect, true, this);
                const bool spin_again = std::any_of(overlaps.begin(), overlaps.end(), [this](Sprite* sprite) {
                    if (!sprite->m_active || sprite->m_auto_destroy)
                        return false;
                    if (dynamic_cast<PowerUp*>(sprite) || dynamic_cast<FallingJewel*>(sprite))
                        return true;
                    const auto* enemy = dynamic_cast<const Enemy*>(sprite);
                    return ((enemy && !enemy->m_dead) || dynamic_cast<LevelPlayer*>(sprite)) &&
                        Validate_Collision(sprite) == COL_VTYPE_BLOCKING;
                });

                // continue spinning
                if (spin_again) {
                    // spin some time again
                    m_spin_counter = speedfactor_fps * 2;
                    // passive for spinning
                    m_massive_type = MASS_PASSIVE;
                }
                // finished spinning
                else {
                    Stop();
                }
            }
        }
    }
}

bool SpinBox::Is_Update_Valid(void)
{
    if (m_spin) {
        return true;
    }

    return BaseBox::Is_Update_Valid();
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

const bool registered_spin = Register_Level_Object<SpinBox>("box", "spin");

} // namespace
} // namespace TSC
