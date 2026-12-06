/***************************************************************************
 * mushroom.cpp  -  powerup classes
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/

#include "mushroom.hpp"
#include "../../gui/hud.hpp"
#include "../../core/game_core.hpp"
#include "../../level/level_player.hpp"
#include "../../core/framerate.hpp"
#include "../../video/animation.hpp"
#include "../../core/math/utilities.hpp"
#include "../../core/i18n.hpp"

namespace TSC {

cMushroom::cMushroom(cSprite_Manager* sprite_manager)
    : cPowerUp(sprite_manager)
{
    cMushroom::Init();
}

cMushroom::cMushroom(XmlAttributes& attributes, cSprite_Manager* sprite_manager)
    : cPowerUp(sprite_manager)
{
    cMushroom::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);
    // type
    Set_Type(static_cast<SpriteType>(attributes.fetch<int>("mushroom_type", TYPE_MUSHROOM_DEFAULT)));
}


cMushroom::~cMushroom(void)
{
    //
}

void cMushroom::Init(void)
{
    m_velx = 3.0f;
    m_direction = DIR_RIGHT;
    m_camera_range = 5000;

    m_type = TYPE_UNDEFINED;
    Set_Type(TYPE_MUSHROOM_DEFAULT);

    m_glim_mod = true;
}

cMushroom* cMushroom::Create_Copy() const
{
    cMushroom* mushroom = new cMushroom(m_sprite_manager);
    mushroom->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    mushroom->Set_Type(m_type);
    return mushroom;
}

std::string cMushroom::Get_XML_Type_Name()
{
    return "mushroom";
}

xmlpp::Element* cMushroom::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = cPowerUp::Save_To_XML_Node(p_element);

    Add_Property(p_node, "mushroom_type", m_type);

    return p_node;
}

void cMushroom::Set_Type(SpriteType new_type)
{
    // already set
    if (m_type == new_type) {
        return;
    }

    Set_Color_Combine(0, 0, 0, 0);
    Clear_Images();

    if (new_type == TYPE_MUSHROOM_DEFAULT) {
        Add_Image_Set("main", "game/items/berry_big.imgset");
        m_name = _("Berry");
    }
    else if (new_type == TYPE_MUSHROOM_LIVE_1) {
        Add_Image_Set("main", "game/items/berry_life.imgset");
        m_name = _("Life berry");
    }
    else if (new_type == TYPE_MUSHROOM_POISON) {
        Add_Image_Set("main", "game/items/berry_poison.imgset");
        m_name = _("Poisonous berry");
    }
    else if (new_type == TYPE_MUSHROOM_BLUE) {
        Add_Image_Set("main", "game/items/berry_ice.imgset");
        m_name = _("Ice berry");
    }
    else if (new_type == TYPE_MUSHROOM_GHOST) {
        Add_Image_Set("main", "game/items/berry_ghost.imgset");
        m_name = _("Ghost berry");
    }
    else {
        cerr << "Warning Unknown Mushroom type : " << new_type << endl;
        return;
    }

    m_type = new_type;
    Set_Image_Set("main", true);
}

void cMushroom::Activate(void)
{
    if (!m_active) {
        return;
    }

    cPowerUp::Activate();

    pLevel_Player->Get_Item(m_type);

    if (m_type == TYPE_MUSHROOM_DEFAULT) {
        gp_hud->Add_Points(500, m_pos_x + (m_rect.m_w * 0.5f), m_pos_y + 3);
    }
    else if (m_type == TYPE_MUSHROOM_LIVE_1) {
        gp_hud->Add_Points(1000, m_pos_x + (m_rect.m_w * 0.5f), m_pos_y + 3);
    }
    else if (m_type == TYPE_MUSHROOM_POISON) {
        // nothing
    }
    else if (m_type == TYPE_MUSHROOM_BLUE) {
        gp_hud->Add_Points(700, m_pos_x + (m_rect.m_w * 0.5f), m_pos_y + 3);
    }
    else if (m_type == TYPE_MUSHROOM_GHOST) {
        gp_hud->Add_Points(800, m_pos_x + (m_rect.m_w * 0.5f), m_pos_y + 3);
    }

    // if spawned destroy
    if (m_spawned) {
        Destroy();
    }
    // hide
    else {
        Set_Active(false);
    }
}

void cMushroom::Update(void)
{
    if (!Can_Update_In_Range()) {
        return;
    }
    Update_Animation();

    if (!m_ground_object) {
        if (m_vely < m_gravity_max) {
            Add_Velocity_Y_Max(1.5f, m_gravity_max);
        }
    }
    else {
        m_vely = 0.0f;
    }

    // particles
    if (m_type == TYPE_MUSHROOM_LIVE_1 || m_type == TYPE_MUSHROOM_BLUE) {
        m_counter += pFramerate->m_speed_factor * 0.8f;

        if (m_counter > 1.0f) {
            cParticle_Emitter* anim = new cParticle_Emitter(m_sprite_manager);
            anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
            anim->Set_Emitter_Rect(m_col_rect.m_x, m_col_rect.m_y, m_col_rect.m_w, m_col_rect.m_h);
            anim->Set_Quota(static_cast<int>(m_counter));
            anim->Set_Pos_Z(m_pos_z - m_pos_z_delta);
            anim->Set_Direction_Range(180, 180);
            anim->Set_Scale(0.4f, 0.1f);
            // 1-UP
            if (m_type ==  TYPE_MUSHROOM_LIVE_1) {
                anim->Set_Time_to_Live(0.4f);
                anim->Set_Color(Color(static_cast<uint8_t>(0), 100, 0), Color(static_cast<uint8_t>(30), 150, 30, 0));
                anim->Set_Speed(0.5f, 0.5f);
                anim->Set_Blending(BLEND_ADD);
            }
            // Ice
            else if (m_type == TYPE_MUSHROOM_BLUE) {
                anim->Set_Time_to_Live(0.6f);
                anim->Set_Color(Color(static_cast<uint8_t>(180), 180, 255, 128), Color(static_cast<uint8_t>(50), 50, 0, 0));
                anim->Set_Speed(0.2f, 0.1f);
            }

            anim->Emit();
            pActive_Animation_Manager->Add(anim);

            m_counter -= static_cast<int>(m_counter);
        }

        if (m_type == TYPE_MUSHROOM_BLUE) {
            // glimming
            // TODO: using image sets, we could perhaps do this as separate frames.
            float new_glim = m_combine_color[2];

            if (m_glim_mod) {
                new_glim += pFramerate->m_speed_factor * 0.02f;

                if (new_glim > 0.5f) {
                    new_glim = 1.0f;
                    m_glim_mod = false;
                }
            }
            else {
                new_glim -= pFramerate->m_speed_factor * 0.02f;

                if (new_glim < 0.0f) {
                    new_glim = 0.0f;
                    m_glim_mod = true;
                }
            }

            Set_Color_Combine(new_glim * 0.1f, new_glim * 0.1f, new_glim, GL_ADD);
        }
    }
    // Poison
    else if (m_type == TYPE_MUSHROOM_POISON) {
        // animation only if on ground
        if (m_ground_object) {
            m_counter += pFramerate->m_speed_factor * 0.7f;

            if (m_counter > 1.0f) {
                cParticle_Emitter* anim = new cParticle_Emitter(m_sprite_manager);
                anim->Set_Emitter_Rect(m_col_rect.m_x + (m_col_rect.m_w * 0.3f), m_col_rect.m_y + (m_col_rect.m_h * 0.91f), m_col_rect.m_w * 0.4f, 0);
                anim->Set_Quota(static_cast<int>(m_counter));
                anim->Set_Pos_Z(m_pos_z - m_pos_z_delta);
                anim->Set_Time_to_Live(1.4f, 0.4f);
                anim->Set_Scale(0.7f, 0.2f);
                anim->Set_Color(Color(static_cast<uint8_t>(120), 190, 0), Color(static_cast<uint8_t>(40), 60, 10, 0));
                anim->Set_Blending(BLEND_ADD);
                anim->Set_Speed(0.0f, 0.0f);
                anim->Set_Image(pVideo->Get_Surface("animation/particles/slime_1.png"));
                anim->Emit();
                pActive_Animation_Manager->Add(anim);

                m_counter -= static_cast<int>(m_counter);
            }
        }
    }
}

void cMushroom::Handle_Collision_Massive(cObjectCollision* collision)
{
    Turn_Around(collision->m_direction);
}

void cMushroom::Handle_Collision_Box(ObjectDirection cdirection, GL_rect* r2)
{
    if (cdirection == DIR_DOWN) {
        m_vely = -30.0f;

        // left
        if (m_pos_x > r2->m_x && m_velx < 0.0f) {
            Turn_Around(DIR_LEFT);
        }
        // right
        else if (m_pos_x < r2->m_x && m_velx > 0.0f) {
            Turn_Around(DIR_RIGHT);
        }
    }
    else if (cdirection == DIR_LEFT || cdirection == DIR_RIGHT) {
        m_vely = -13.0f;
        Turn_Around(cdirection);
    }
    // unsupported collision direction
    else {
        return;
    }

    Reset_On_Ground();
}

} // namespace TSC
