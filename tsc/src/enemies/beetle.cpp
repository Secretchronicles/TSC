/***************************************************************************
 * beetle.cpp - Small enemy that flies around and dies.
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

#include "../core/math/random.hpp"
#include "../level/object_factory.hpp"
#include "beetle.hpp"
#include "../core/errors.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/game_core.hpp"
#include "../core/math/circle.hpp"
#include "../core/global_game.hpp"
#include "../core/i18n.hpp"
#include "../level/level_player.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "../gui/hud.hpp"

#include "../user/savegame/save_level.hpp"

using namespace TSC;

namespace {

constexpr float beetle_behind_barrage = 0.092f;
constexpr float beetle_in_front_of_barrage = 0.094f;

}

Beetle::Beetle(SpriteManager* p_sprite_manager)
    : Enemy(p_sprite_manager)
{
    Init();
}

Beetle::Beetle(XmlAttributes& attributes, SpriteManager* p_sprite_manager)
    : Enemy(p_sprite_manager)
{
    Init();

    // position
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
    // color
    Set_Color(Get_Color_Id(attributes.fetch<std::string>("color", "blue")));
    // direction
    Set_Direction(Get_Direction_Id(attributes.fetch<std::string>("direction", "left")), true);

    Update_Rotation_Hor();
}

Beetle::~Beetle()
{
    //
}

void Beetle::Init()
{
    m_type = TYPE_BEETLE;
    m_pos_z = beetle_behind_barrage; // Ensure this is behind BeetleBarrage
    m_gravity_max = 0.0f;
    m_editor_pos_z = 0.089f;
    m_name = "Beetle";
    m_velx = -2.5;
    m_rest_living_time = Gameplay_Random_Float(150.0f, 250.0f);
    m_start_direction = m_direction = DIR_LEFT;
    m_generation_max_y = 0.0f;
    m_generation_in_progress = false;

    // Select random color
    DefaultColor ary[] = {COL_RED, COL_YELLOW, COL_GREEN, COL_BLUE, COL_VIOLET};
    Set_Color(ary[Presentation_Random(5)]);

    m_state = STA_FLY;
    Set_Direction(DIR_LEFT);

    // TODO: Own die sound
    m_kill_sound = "enemy/gee/die.ogg";
    m_kill_points = 100;
}

Beetle* Beetle::Create_Copy() const
{
    Beetle* p_beetle = new Beetle(m_sprite_manager);
    p_beetle->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    p_beetle->Set_Direction(m_start_direction);
    p_beetle->Set_Color(m_color);
    return p_beetle;
}

std::string Beetle::Get_XML_Type_Name()
{
    return "beetle";
}

xmlpp::Element* Beetle::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Enemy::Save_To_XML_Node(p_element);

    Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));
    Add_Property(p_node, "color", Get_Color_Name(m_color));

    return p_node;
}

void Beetle::Load_From_Savegame(SaveLevelObject* save)
{
    Enemy::Load_From_Savegame(save);

    m_pos_z = save->Get_Value("beetle_emerged") == "1"
        ? beetle_in_front_of_barrage : beetle_behind_barrage;
    if (m_dead)
        return;

    m_rest_living_time = save->Read_Float("beetle_life_remaining").value_or(m_rest_living_time);
    const auto emerge_y = save->Read_Float("beetle_emerge_y");
    m_generation_in_progress = emerge_y.has_value();
    m_generation_max_y = emerge_y.value_or(0.0f);
    Update_Rotation_Hor();
}

bool Beetle::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    Enemy::Save_To_Savegame_XML_Node(element);

    if (m_pos_z == beetle_in_front_of_barrage)
        Add_Property(element, "beetle_emerged", 1);
    if (!m_dead) {
        SaveLevelObject::Write_Float(element, "beetle_life_remaining", m_rest_living_time);
        if (m_generation_in_progress)
            SaveLevelObject::Write_Float(element, "beetle_emerge_y", m_generation_max_y);
        // The constructor supplies a nonzero horizontal velocity.
        if (m_velx == 0.0f && m_vely == 0.0f)
            SaveLevelObject::Write_Float(element, "velx", 0.0f);
    }
    return true;
}

void Beetle::DownGrade(bool force /* = false */)
{
    if (force) // Falling/lava death
        Set_Rotation_Z(180.0f);

    Set_Dead(true);
    m_massive_type = MASS_PASSIVE;
    m_velx = 0.0f;
    m_vely = 0.0f;
}

void Beetle::Update()
{
    Enemy::Update();

    if (!Can_Update_In_Range())
        return;

    // This will be true if the beetle is generated from a beetle barrage
    if (m_generation_in_progress) {
        // Let our beetle fly upwards until the requested position is reached.
        if (m_pos_y <= m_generation_max_y) {
            m_generation_in_progress = false;
            m_generation_max_y = 0.0f;
            m_vely = 0.0f;
            m_pos_z = beetle_in_front_of_barrage; // Ensure this is now in front of BeetleBarrage -- looks weird if they fly behind the plant
        }
    }
    else {
        // When living time is up, die.
        m_rest_living_time -= pFramerate->m_speed_factor;
        if (m_rest_living_time <= 0) {
            m_rest_living_time = 0;
            DownGrade(true);
        }

        // Make it go into random directions on random occasions
        if (Gameplay_Random(10) > 6) {
            m_velx = Gameplay_Random_Float(-10.0f, 10.0f);
            m_vely = Gameplay_Random_Float(-10.0f, 10.0f);

            // Can’t use Set_Direction, because we set m_velx ourselves.
            // Therefore we also need to call Update_Rotation_Hor() ourselves.
            if (m_velx < 0)
                m_direction = DIR_LEFT;
            else
                m_direction = DIR_RIGHT;

            Update_Rotation_Hor();
        }
    }

    // This enemy is immune to both gravity and air resistance.
    // We don’t update the velocity or gravity therefore.
    Update_Animation();
}

void Beetle::Draw(SurfaceRequest* p_request /* = NULL */)
{
    if (!m_valid_draw)
        return;

    Enemy::Draw(p_request);
}

CollisionValidType Beetle::Validate_Collision(Sprite* p_obj)
{
    if (p_obj->m_massive_type == MASS_MASSIVE) {
        switch (p_obj->m_type) {
        case TYPE_PLAYER:
        case TYPE_BALL: // fallthru
            return COL_VTYPE_INTERNAL;
        default:
            break;
        }
        return COL_VTYPE_NOT_VALID;
    }
    else
        return COL_VTYPE_NOT_VALID;
}

void Beetle::Handle_Collision_Player(ObjectCollision* p_collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(p_collision->m_obj);
    if (!player || p_collision->m_direction == DIR_UNDEFINED)
        return;

    if (player->m_invincible) {
        DownGrade(true);
        return;
    }

    // We will die only when hit from the top
    if (p_collision->m_direction == DIR_TOP && player->m_state != STA_FLY) {
        pAudio->Play_Sound(m_kill_sound);
        DownGrade();
        player->Action_Jump(true);
        gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y - 5.0f, "", static_cast<uint8_t>(255), true);
        player->Add_Kill_Multiplier();
    }
    else {
        if (p_collision->m_direction == DIR_LEFT) {
            player->m_velx = -7.0f;
            Turn_Around();
        }
        else if (p_collision->m_direction == DIR_RIGHT) {
            player->m_velx = 7.0f;
            Turn_Around();
        }

        player->DownGrade_Player();
    }
}

void Beetle::Handle_Collision_Massive(ObjectCollision* p_collision)
{
    if (m_state == STA_OBJ_LINKED)
        return;

    Send_Collision(p_collision);

    Sprite* p_colobj = m_sprite_manager->Get_Pointer(p_collision->m_number);
    if (p_colobj->m_type == TYPE_CRATE && p_collision->m_direction == DIR_TOP) {
        // Ouch. Crate from above
        DownGrade(true);
        static_cast<MovingSprite*>(p_colobj)->Reset_On_Ground();
    }
}

float Beetle::Get_Rest_Living_Time()
{
    return m_rest_living_time;
}

void Beetle::Set_Rest_Living_Time(float time)
{
    m_rest_living_time = time;
}

void Beetle::Set_Color(DefaultColor color)
{
    Clear_Images();
    Add_Image_Set("fly", utf8_to_path("enemy/beetle/" + Get_Color_Name(color) + "/fly.imgset"));
    Set_Image_Set("fly", true);

    m_color = color;
}

DefaultColor Beetle::Get_Color()
{
    return m_color;
}

void Beetle::Editor_Activate()
{
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // direction
    CEGUI::Combobox* p_combo = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_beetle_direction"));
    p_combo->addItem(new CEGUI::ListboxTextItem("left"));
    p_combo->addItem(new CEGUI::ListboxTextItem("right"));
    p_combo->setText(Get_Direction_Name(m_start_direction));
    p_combo->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Beetle::Editor_Direction_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Starting direction."), p_combo);

    // color
    p_combo = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_beetle_color"));
    p_combo->addItem(new CEGUI::ListboxTextItem("blue"));
    p_combo->addItem(new CEGUI::ListboxTextItem("green"));
    p_combo->addItem(new CEGUI::ListboxTextItem("red"));
    p_combo->addItem(new CEGUI::ListboxTextItem("violet"));
    p_combo->addItem(new CEGUI::ListboxTextItem("yellow"));
    p_combo->setText(Get_Color_Name(m_color));
    p_combo->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Beetle::Editor_Color_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Color"), UTF8_("Color."), p_combo);

    Editor_Init();
}

bool Beetle::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& args = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* p_item = static_cast<CEGUI::Combobox*>(args.window)->getSelectedItem();
    Set_Direction(Get_Direction_Id(p_item->getText().c_str()), true);

    Update_Rotation_Hor();
    return true;
}

bool Beetle::Editor_Color_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& args = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* p_item = static_cast<CEGUI::Combobox*>(args.window)->getSelectedItem();
    Set_Color(Get_Color_Id(p_item->getText().c_str()));

    return true;
}

bool Beetle::Is_Doing_Beetle_Barrage_Generation()
{
    return m_generation_in_progress;
}

void Beetle::Do_Beetle_Barrage_Generation(float distance)
{
    m_generation_max_y = m_pos_y - distance;
    m_generation_in_progress = true;
    // Slowly move up
    m_vely = -2.0f;
    m_velx = 0.0f;
}

namespace TSC {
namespace {

const bool registered_beetle = Register_Level_Object<Beetle>("enemy", "beetle");

} // namespace
} // namespace TSC
