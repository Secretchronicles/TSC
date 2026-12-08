/***************************************************************************
 * beetle_barrage.cpp - It spits out beetles!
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
#include "beetle_barrage.hpp"
#include "../core/errors.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/game_core.hpp"
#include "../core/math/circle.hpp"
#include "../core/i18n.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level_player.hpp"
#include "beetle.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "../scripting/events/spit_event.hpp"
#include "../user/savegame/save_level.hpp"

#include <algorithm>

using namespace TSC;

BeetleBarrage::BeetleBarrage(SpriteManager* p_sprite_manager)
    : Enemy(p_sprite_manager)
{
    Init();
}

BeetleBarrage::BeetleBarrage(XmlAttributes& attributes, SpriteManager* p_sprite_manager)
    : Enemy(p_sprite_manager)
{
    Init();

    // position
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);

    Set_Active_Range(attributes.fetch<float>("active_range", 0.0f));
    Set_Beetle_Interval(attributes.fetch<float>("interval", 100.0f));
    Set_Beetle_Spit_Count(attributes.fetch<int>("spit_count", 1));
    Set_Beetle_Fly_Distance(attributes.fetch<float>("fly_distance", 0.0f));
}

BeetleBarrage::~BeetleBarrage()
{
    //
}

void BeetleBarrage::Init()
{
    m_type = TYPE_BEETLE_BARRAGE;
    m_pos_z = 0.093f; // Ensure this is in front of Beetle
    m_gravity_max = 24.0f;
    m_editor_pos_z = 0.089f;
    m_name = "Beetle Barrage";
    m_beetle_interval = 100.0f;
    m_beetle_interval_counter = 0.0f;
    m_spitting_beetles_counter = 0.0f;
    m_is_spitting_out_beetles = false;
    m_beetle_fly_distance = 35.0f;
    m_beetle_spit_count = 5;

    Add_Image_Set("still", utf8_to_path("enemy/beetle_barrage/still.imgset"));
    Add_Image_Set("active", utf8_to_path("enemy/beetle_barrage/active.imgset"));
    Set_Image_Set("still");

    Set_Active_Range(200);
    Set_Moving_State(STA_STAY);
    Set_Direction(DIR_UP);

    // TODO: Own die sound
    m_kill_sound = "enemy/eato/die.ogg";
    m_kill_points = 100;
}

BeetleBarrage* BeetleBarrage::Create_Copy() const
{
    BeetleBarrage* p_bb = new BeetleBarrage(m_sprite_manager);
    p_bb->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    p_bb->Set_Direction(m_start_direction);
    return p_bb;
}

std::string BeetleBarrage::Get_XML_Type_Name()
{
    return "beetle_barrage";
}

xmlpp::Element* BeetleBarrage::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Enemy::Save_To_XML_Node(p_element);

    Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));
    Add_Property(p_node, "active_range", m_active_range);
    Add_Property(p_node, "interval", m_beetle_interval);
    Add_Property(p_node, "spit_count", m_beetle_spit_count);
    Add_Property(p_node, "fly_distance", m_beetle_fly_distance);

    return p_node;
}

void BeetleBarrage::Load_From_Savegame(SaveLevelObject* save)
{
    Enemy::Load_From_Savegame(save);

    m_beetle_interval_counter = std::max(0.0f, save->Read_Float("barrage_interval_elapsed").value_or(0.0f));
    const auto remaining = save->Read_Float("barrage_spit_remaining");
    m_is_spitting_out_beetles = !m_dead && remaining && *remaining >= 0.0f;
    m_spitting_beetles_counter = m_is_spitting_out_beetles ? *remaining : 0.0f;
    Set_Image_Set(m_is_spitting_out_beetles ? "active" : "still");
}

bool BeetleBarrage::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    Enemy::Save_To_Savegame_XML_Node(element);

    if (!m_dead) {
        if (m_beetle_interval_counter > 0.0f)
            SaveLevelObject::Write_Float(element, "barrage_interval_elapsed", m_beetle_interval_counter);
        if (m_is_spitting_out_beetles)
            SaveLevelObject::Write_Float(element, "barrage_spit_remaining", std::max(0.0f, m_spitting_beetles_counter));
    }
    return true;
}

void BeetleBarrage::DownGrade(bool force /* = false */)
{
    if (force) // Falling/lava death
        Set_Rotation_Z(180.0f);

    Set_Dead(true);
    m_massive_type = MASS_PASSIVE;
    m_velx = 0.0f;
    m_vely = 0.0f;
}

void BeetleBarrage::Update()
{
    Enemy::Update();

    if (!Can_Update_In_Range())
        return;

    // Check if the player is in our range
    Calculate_Active_Area(m_pos_x, m_pos_y);
    if (Has_Player_In_Region(m_active_area, true)) {
        // Step through the action interval
        m_beetle_interval_counter += pFramerate->m_speed_factor;

        // When the counter reaches the target, spit out beetles.
        if (m_beetle_interval_counter >= m_beetle_interval) {
            m_beetle_interval_counter = 0.0f;
            m_spitting_beetles_counter = 20.0f;

            m_is_spitting_out_beetles = true;
            Set_Image_Set("active");
        }
    }

    if (m_is_spitting_out_beetles) {
        if (m_spitting_beetles_counter <= 0.0f) {
            m_spitting_beetles_counter = 0.0f;
            Set_Image_Set("still");

            Generate_Beetles();

            m_is_spitting_out_beetles = false;
        }
        else
            m_spitting_beetles_counter -= pFramerate->m_speed_factor;
    }

    Update_Velocity();
    Update_Animation();
}

void BeetleBarrage::Draw(SurfaceRequest* p_request /* = NULL */)
{
    if (!m_valid_draw)
        return;

    if (editor_level_enabled) {
        // Draw the action area
        Calculate_Active_Area(m_start_pos_x, m_start_pos_y);
        pVideo->Draw_Circle(m_active_area.Get_X() - pActive_Camera->m_x,
                            m_active_area.Get_Y() - pActive_Camera->m_y,
                            m_active_area.Get_Radius(),
                            m_editor_pos_z - m_pos_z_delta,
                            &whitealpha128);


        // Draw the distance the beetles fly before distributing
        Beetle temp_beetle(m_sprite_manager); // Only for rect width!
        float x, y;
        Calculate_Fly_Start(&temp_beetle, x, y);
        pVideo->Draw_Rect(x + temp_beetle.m_rect.m_w / 2.0 - 5.0f - pActive_Camera->m_x,
                          y + temp_beetle.m_rect.m_h - pActive_Camera->m_y,
                          10.0f,
                          -m_beetle_fly_distance,
                          m_editor_pos_z - 0.000002f,
                          &whitealpha128);
    }

    Enemy::Draw(p_request);
}

CollisionValidType BeetleBarrage::Validate_Collision(Sprite* p_obj)
{
    CollisionValidType basic_valid = Validate_Collision_Ghost(p_obj);

    // found valid collision
    if (basic_valid != COL_VTYPE_NOT_POSSIBLE)
        return basic_valid;

    if (p_obj->m_massive_type == MASS_MASSIVE) {
        switch (p_obj->m_type) {
        case TYPE_FLYON:
        case TYPE_ROKKO: // fallthru
        case TYPE_GEE:   // fallthru
            return COL_VTYPE_NOT_VALID;
        default:
            return COL_VTYPE_BLOCKING;
        }
    }
    else if (p_obj->m_massive_type == MASS_HALFMASSIVE) {
        // If moving downwards and the object is on bottom
        if (m_vely >= 0.0f && Is_On_Top(p_obj))
            return COL_VTYPE_BLOCKING;
    }
    else if (p_obj->m_massive_type == MASS_PASSIVE) {
        if (p_obj->m_type == TYPE_ENEMY_STOPPER)
            return COL_VTYPE_BLOCKING;
    }

    return COL_VTYPE_NOT_VALID;
}

void BeetleBarrage::Handle_Collision_Player(ObjectCollision* p_collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(p_collision->m_obj);
    if (!player || p_collision->m_direction == DIR_UNDEFINED)
        return;

    // Ignore invincible players.
    if (player->m_invincible <= 0.0f) {
        // If player is big and does not come from the bottom
        if (player->m_alex_type != ALEX_SMALL && p_collision->m_direction != DIR_BOTTOM)
            player->Action_Jump(true);

        player->DownGrade_Player();
    }
}

void BeetleBarrage::Handle_Collision_Enemy(ObjectCollision* p_collision)
{
    Send_Collision(p_collision);
}

void BeetleBarrage::Handle_Collision_Massive(ObjectCollision* p_collision)
{
    if (m_state == STA_OBJ_LINKED)
        return;

    Sprite* p_colobj = m_sprite_manager->Get_Pointer(p_collision->m_number);
    if (p_colobj->m_type == TYPE_CRATE && p_collision->m_direction == DIR_TOP) {
        // Ouch. Crate from above
        DownGrade(true);
        static_cast<MovingSprite*>(p_colobj)->Reset_On_Ground();
    }
}

void BeetleBarrage::Set_Moving_State(MovingSpriteState new_state)
{
    if (new_state == m_state)
        return;

    if (new_state == STA_STAY)
        Set_Animation(false);
    else if (new_state == STA_RUN)
        Set_Animation(true);
    else if (new_state == STA_FALL) {
        /* Ignore */
    }
    else
        throw (InvalidMovingStateError(new_state));

    Reset_Animation();
    Set_Image_Num(0);
    m_state = new_state;
}

void BeetleBarrage::Set_Active_Range(float range)
{
    m_active_range = range;
}

float BeetleBarrage::Get_Active_Range()
{
    return m_active_range;
}

void BeetleBarrage::Calculate_Active_Area(const float& x, const float& y)
{
    m_active_area.Set_X(x + m_rect.m_w / 2.0);
    m_active_area.Set_Y(y + m_rect.m_h / 2.0);
    m_active_area.Set_Radius(m_active_range);
}

void BeetleBarrage::Set_Beetle_Interval(float time)
{
    m_beetle_interval = time;
}

float BeetleBarrage::Get_Beetle_Interval()
{
    return m_beetle_interval;
}

void BeetleBarrage::Set_Beetle_Spit_Count(int count)
{
    m_beetle_spit_count = count;
}

int BeetleBarrage::Get_Beetle_Spit_Count()
{
    return m_beetle_spit_count;
}

void BeetleBarrage::Generate_Beetles()
{
    Scripting::SpitEvent evt;
    evt.Fire(*this);

    for (int i=0; i < m_beetle_spit_count; i++) {
        Beetle* p_beetle = new Beetle(m_sprite_manager);
        float x, y;
        Calculate_Fly_Start(p_beetle, x, y);

        p_beetle->Set_Spawned(true);
        p_beetle->Set_Pos(x, y, true);
        p_beetle->Do_Beetle_Barrage_Generation(m_beetle_fly_distance);
        p_beetle->Set_Active(true);

        m_sprite_manager->Add(p_beetle);
    }
}

void BeetleBarrage::Set_Beetle_Fly_Distance(float distance)
{
    m_beetle_fly_distance = distance;
}

float BeetleBarrage::Get_Beetle_Fly_Distance()
{
    return m_beetle_fly_distance;
}

void BeetleBarrage::Calculate_Fly_Start(const Beetle* p_beetle, float& x, float& y)
{
    x = m_pos_x + m_rect.m_w / 2.0f - p_beetle->m_rect.m_w / 2.0f;
    y = m_pos_y + m_rect.m_h / 2.0f - p_beetle->m_rect.m_h / 2.0f - 5.0f;
}

void BeetleBarrage::Editor_Activate()
{
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // range
    CEGUI::Editbox* p_editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_beetlebarrage_fly_distance"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Fly distance"), _("Initial beetle flying distance"), p_editbox);
    // p_editbox->setValidationString("^\\d+$");
    p_editbox->setText(int_to_string(static_cast<int>(m_beetle_fly_distance)));
    p_editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&BeetleBarrage::Editor_Fly_Distance_Text_Changed, this));

    // action area
    p_editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_beetlebarrage_range"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Action range"), _("Radius in which it reacts on Alex"), p_editbox);
    // p_editbox->setValidationString("^\\d+$");
    p_editbox->setText(int_to_string(static_cast<int>(m_active_range)));
    p_editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&BeetleBarrage::Editor_Range_Text_Changed, this));

    p_editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_beetlebarrage_count"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Count"), _("Number of beetles spit out at a time"), p_editbox);
    // p_editbox->setValidationString("^\\d+$");
    p_editbox->setText(int_to_string(m_beetle_spit_count));
    p_editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&BeetleBarrage::Editor_Spit_Count_Text_Changed, this));

    Editor_Init();
}

bool BeetleBarrage::Editor_Fly_Distance_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& args = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(args.window)->getText().c_str();

    Set_Beetle_Fly_Distance(string_to_float(str_text));
    return true;
}


bool BeetleBarrage::Editor_Range_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& args = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(args.window)->getText().c_str();

    Set_Active_Range(string_to_float(str_text));
    return true;
}

bool BeetleBarrage::Editor_Spit_Count_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& args = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(args.window)->getText().c_str();

    Set_Beetle_Spit_Count(string_to_int(str_text));
    return true;
}

namespace TSC {
namespace {

const bool registered_beetle_barrage = Register_Level_Object<BeetleBarrage>("enemy", "beetle_barrage");

} // namespace
} // namespace TSC
