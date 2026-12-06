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

#include "../objects/spinbox.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../audio/audio.hpp"
#include "../video/animation.hpp"
#include "../user/savegame/savegame.hpp"

namespace TSC {

/* *** *** *** *** *** *** *** *** cSpinBox *** *** *** *** *** *** *** *** *** */

cSpinBox::cSpinBox(cSprite_Manager* sprite_manager)
    : cBaseBox(sprite_manager)
{
    cSpinBox::Init();
}

cSpinBox::cSpinBox(XmlAttributes& attributes, cSprite_Manager* sprite_manager)
    : cBaseBox(sprite_manager)
{
    cSpinBox::Init();
    cSpinBox::Load_From_XML(attributes);
}

cSpinBox::~cSpinBox(void)
{

}

void cSpinBox::Init(void)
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

cSpinBox* cSpinBox::Create_Copy() const
{
    cSpinBox* spinbox = new cSpinBox(m_sprite_manager);
    spinbox->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    spinbox->Set_Invisible(m_box_invisible);
    spinbox->Set_Useable_Count(m_start_useable_count, true);
    spinbox->Set_Breakable(m_breakable);
    return spinbox;
}

void cSpinBox::Load_From_XML(XmlAttributes& attributes)
{
    cBaseBox::Load_From_XML(attributes);
    Set_Breakable(attributes.fetch<bool>("breakable", false));
}

xmlpp::Element* cSpinBox::Save_To_XML_Node(xmlpp::Element* p_element)
{
    auto* box = cBaseBox::Save_To_XML_Node(p_element);
    if (m_breakable)
        Add_Property(box, "breakable", 1);
    return box;
}

void cSpinBox::Load_From_Savegame(cSave_Level_Object* save_object)
{
    if (m_breakable) {
        cBaseBox::Load_From_Savegame(save_object);
        if (save_object->exists("broken") && string_to_int(save_object->Get_Value("broken")))
            Set_Broken();
        return;
    }
    if(save_object->exists("spin_counter")) {
    // Let Activate do the work, then just set the counter
        Activate();
        m_spin_counter = string_to_float(save_object->Get_Value("spin_counter"));
    }
}

bool cSpinBox::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    cBaseBox::Save_To_Savegame_XML_Node(p_element);

    if (m_broken)
        Add_Property(p_element, "broken", 1);

    // spin counter
    if (m_spin) {
        Add_Property(p_element, "spin_counter", float_to_string(m_spin_counter));
    }

    return true;
}

void cSpinBox::Set_Breakable(bool enabled)
{
    m_breakable = enabled;
    if (m_breakable) {
        m_name = _("Breakable Box");
        Set_Animation_Type("Default");
    }
}

void cSpinBox::Set_Broken()
{
    m_broken = true;
    m_massive_type = MASS_PASSIVE;
    Set_Active(false);
}

void cSpinBox::Activate(void)
{
    if (m_breakable) {
        if (m_broken)
            return;
        Set_Broken();
        cBaseBox::Activate();

        pAudio->Play_Sound("stomp_1.ogg");
        auto* debris = new cParticle_Emitter(m_sprite_manager);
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
        pActive_Animation_Manager->Add(debris);
        return;
    }

    // already spinning
    if (m_spin) {
        return;
    }

    cBaseBox::Activate();

    m_spin = true;
    Update_Valid_Update();
    // passive box for spinning
    m_massive_type = MASS_PASSIVE;

    m_spin_counter = 0.0f;
    // enable animation
    Set_Image_Set("spin");
}

void cSpinBox::Stop(void)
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

void cSpinBox::Update(void)
{
    if (!Can_Update_In_Range()) {
        return;
    }

    cBaseBox::Update();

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
                // collision data
                cObjectCollisionType* col_list = Collision_Check(&m_col_rect, COLLIDE_ONLY_BLOCKING);

                // check if spinning should continue
                bool spin_again = false;

                // colliding with player or enemy
                if (col_list->Is_Included(TYPE_PLAYER) || col_list->Is_Included(ARRAY_ENEMY)) {
                    spin_again = true;
                }
                // colliding with an active object
                else if (col_list->Is_Included(ARRAY_ACTIVE)) {
                    cSprite* col_obj = col_list->Find_First(ARRAY_ACTIVE)->m_obj;

                    // check for items
                    if (col_obj->m_type == TYPE_MUSHROOM_LIVE_1 || col_obj->m_type == TYPE_MUSHROOM_DEFAULT ||
                            col_obj->m_type == TYPE_MUSHROOM_POISON || col_obj->m_type == TYPE_MUSHROOM_BLUE || col_obj->m_type == TYPE_MUSHROOM_GHOST ||
                            col_obj->m_type == TYPE_FIREPLANT || col_obj->m_type == TYPE_LEMON || col_obj->m_type == TYPE_FALLING_JEWEL) {
                        // found blocking active object
                        spin_again = true;
                    }
                }

                delete col_list;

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

bool cSpinBox::Is_Update_Valid(void)
{
    if (m_spin) {
        return true;
    }

    return cBaseBox::Is_Update_Valid();
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
