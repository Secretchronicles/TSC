/***************************************************************************
 * static.cpp  -  static enemy
 *
 * Copyright © 2007 - 2011 Florian Richter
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
#include "../enemies/static.hpp"
#include "../core/game_core.hpp"
#include "../level/level_player.hpp"
#include "../level/level.hpp"
#include "../gui/hud.hpp"
#include "../video/gl_surface.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/i18n.hpp"
#include "../objects/path.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/filesystem/relative.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "../user/savegame/save_level.hpp"
#include <cmath>

namespace TSC {

/* *** *** *** *** *** *** StaticEnemy *** *** *** *** *** *** *** *** *** *** *** */

StaticEnemy::StaticEnemy(SpriteManager* sprite_manager)
    : Enemy(sprite_manager), m_path_state(sprite_manager)
{
    StaticEnemy::Init();
}


StaticEnemy::StaticEnemy(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : Enemy(sprite_manager), m_path_state(sprite_manager)
{
    StaticEnemy::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    // rotation speed
    Set_Rotation_Speed(attributes.fetch<float>("rotation_speed", -7.5f));

    // image
    m_image_filename = attributes.fetch("image", m_image_filename); // Init sets m_image_filename default
    Clear_Images();
    Add_Image_Set("main", utf8_to_path(m_image_filename));
    Set_Image_Set("main", true);

    // path
    Set_Path_Identifier(attributes["path"]);

    // movement speed
    Set_Speed(attributes.fetch<float>("speed", m_speed));

    // fire resistant
    m_fire_resistant = attributes.fetch<bool>("fire_resistant", m_fire_resistant);

    // ice resistance
    m_ice_resistance = attributes.fetch<float>("ice_resistance", m_ice_resistance);
}

StaticEnemy::~StaticEnemy(void)
{
    //
}

void StaticEnemy::Init(void)
{
    m_type = TYPE_STATIC_ENEMY;
    m_name = "Static Enemy";
    m_pos_z = 0.094f;
    m_can_be_on_ground = false;
    m_can_be_hit_from_shell = false;

    Set_Rotation_Speed(0.0f);
    Set_Speed(0.0f);

    m_image_filename = "enemy/static/blocks/spike_1/2_grey.png";
    Clear_Images();
    Add_Image_Set("main", utf8_to_path(m_image_filename));
    Set_Image_Set("main", true);
}

void StaticEnemy::Init_Links(void)
{
    // link to parent path
    m_path_state.Set_Path_Identifier(m_path_state.m_path_identifier);
}

StaticEnemy* StaticEnemy::Create_Copy() const
{
    StaticEnemy* static_enemy = new StaticEnemy(m_sprite_manager);
    static_enemy->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    static_enemy->Clear_Images();
    static_enemy->m_image_filename = m_image_filename;
    static_enemy->Add_Image_Set("main", utf8_to_path(m_image_filename));
    static_enemy->Set_Image_Set("main", true);
    static_enemy->Set_Rotation_Speed(m_rotation_speed);
    static_enemy->Set_Path_Identifier(m_path_state.m_path_identifier);
    static_enemy->Set_Speed(m_speed);
    static_enemy->m_fire_resistant = m_fire_resistant;
    static_enemy->m_ice_resistance = m_ice_resistance;
    return static_enemy;
}

std::string StaticEnemy::Get_XML_Type_Name()
{
    return "static";
}

xmlpp::Element* StaticEnemy::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Enemy::Save_To_XML_Node(p_element);

    Replace_Property(p_node, "image", m_image_filename);
    Add_Property(p_node, "rotation_speed", m_rotation_speed);
    Add_Property(p_node, "path", m_path_state.m_path_identifier);
    Add_Property(p_node, "speed", m_speed);
    Add_Property(p_node, "fire_resistant", m_fire_resistant); // sic! fire_resistant!
    Add_Property(p_node, "ice_resistance", m_ice_resistance);

    return p_node;
}


void StaticEnemy::Set_Sprite_Manager(SpriteManager* sprite_manager)
{
    Sprite::Set_Sprite_Manager(sprite_manager);
    m_path_state.Set_Sprite_Manager(sprite_manager);
}

void StaticEnemy::Load_From_Savegame(SaveLevelObject* save_object)
{
    Enemy::Load_From_Savegame(save_object);
    if (save_object->exists("static_speed")) {
        const float speed = string_to_float(save_object->Get_Value("static_speed"));
        if (std::isfinite(speed))
            Set_Speed(speed);
    }
    if (save_object->exists("static_rotation_speed")) {
        const float speed = string_to_float(save_object->Get_Value("static_rotation_speed"));
        if (std::isfinite(speed))
            Set_Rotation_Speed(speed);
    }
    if (save_object->exists("static_rotation")) {
        const float rotation = string_to_float(save_object->Get_Value("static_rotation"));
        if (std::isfinite(rotation))
            Set_Rotation_Z(rotation);
    }
    m_path_state.Load_From_Savegame(save_object);
}

bool StaticEnemy::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    Enemy::Save_To_Savegame_XML_Node(p_element);

    Add_Property(p_element, "static_speed", m_speed);
    Add_Property(p_element, "static_rotation_speed", m_rotation_speed);
    Add_Property(p_element, "static_rotation", m_rotation);
    m_path_state.Save_To_Savegame_XML_Node(p_element);

    return true;
}

void StaticEnemy::Set_Rotation_Speed(float speed)
{
    m_rotation_speed = speed;
}

void StaticEnemy::Set_Path_Identifier(const std::string& path)
{
    m_path_state.Set_Path_Identifier(path);
    Set_Velocity(0.0f, 0.0f);
}

void StaticEnemy::Set_Speed(float speed)
{
    m_speed = speed;
}

void StaticEnemy::DownGrade(bool force /* = false */)
{
    Set_Dead(true);
    m_massive_type = MASS_PASSIVE;
    m_counter = 0.0f;
    m_velx = 0.0f;
    m_vely = 0.0f;
    Set_Scale_Directions(true, true, true, true);

    // falling death
    Set_Rotation_Z(180.0f);
}

void StaticEnemy::Update(void)
{
    Enemy::Update();
    if (!m_freeze_counter) {
        Update_Animation();
    }

    if (!Can_Update_In_Range()) {
        return;
    }

    if (m_rotation_speed) {
        // update rotation
        Add_Rotation_Z(m_rotation_speed * pFramerate->m_speed_factor);
    }

    if (m_path_state.m_path) {
        // move along path
        if (m_path_state.Path_Move(m_speed * pFramerate->m_speed_factor) == 0) {
            if (!m_path_state.m_path->m_rewind) {
                // if we can not move further along the path, reverse the direction
                m_path_state.Move_Toggle();
            }
        }

        // get difference
        float diff_x = (m_path_state.m_path->m_start_pos_x + m_path_state.m_pos_x) - m_pos_x;
        float diff_y = (m_path_state.m_path->m_start_pos_y + m_path_state.m_pos_y) - m_pos_y;

        // move to position
        Set_Velocity(diff_x, diff_y);
    }

}

void StaticEnemy::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // current path state position
    if (game_debug) {
        m_path_state.Draw();
    }

    // enemy
    Enemy::Draw(request);
}

CollisionValidType StaticEnemy::Validate_Collision(Sprite* obj)
{
    if (obj->m_massive_type == MASS_MASSIVE) {
        switch (obj->m_type) {
        case TYPE_ROKKO: {
            return COL_VTYPE_NOT_VALID;
        }
        case TYPE_GEE: {
            return COL_VTYPE_NOT_VALID;
        }
        case TYPE_ARMY_BOSS: {
            return COL_VTYPE_NOT_VALID;
        }
        case TYPE_FURBALL_BOSS: {
            return COL_VTYPE_NOT_VALID;
        }
        case TYPE_SPIKEBALL: {
            return COL_VTYPE_NOT_VALID;
        }
        case TYPE_PLAYER: {
            return COL_VTYPE_INTERNAL;
        }
        default: {
            break;
        }
        }

        if (obj->m_sprite_array == ARRAY_ENEMY) {
            return COL_VTYPE_INTERNAL;
        }

        return COL_VTYPE_NOT_VALID;
    }

    return COL_VTYPE_NOT_VALID;
}

void StaticEnemy::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (!player)
        return;

    if (player->m_invincible)
        DownGrade(true);
    else
        player->DownGrade_Player();
}

void StaticEnemy::Handle_Collision_Enemy(ObjectCollision* collision)
{
    auto* enemy = dynamic_cast<Enemy*>(collision->m_obj);
    // Ignore unavailable and already defeated enemies.
    if (!enemy || enemy->m_dead) {
        return;
    }

    // kill enemy
    pAudio->Play_Sound(enemy->m_kill_sound);
    gp_hud->Add_Points(enemy->m_kill_points, m_pos_x, m_pos_y - 5.0f, "", static_cast<uint8_t>(255), true);
    enemy->DownGrade(true);
}

void StaticEnemy::Editor_Activate(void)
{
    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // image
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_static_enemy_image"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Image"), UTF8_("Image filename"), editbox);

    editbox->setText(m_image_filename.c_str());
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&StaticEnemy::Editor_Image_Text_Changed, this));

    // rotation speed
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_static_enemy_rotation_speed"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Rotation Speed"), UTF8_("Rotation Speed"), editbox);

    // editbox->setValidationString("[-+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_rotation_speed, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&StaticEnemy::Editor_Rotation_Speed_Text_Changed, this));

    // path
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_static_enemy_path_identifier"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Path Identifier"), UTF8_("Name of the Path to move along."), editbox);

    editbox->setText(reinterpret_cast<const CEGUI::utf8*>(m_path_state.m_path_identifier.c_str()));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&StaticEnemy::Editor_Path_Identifier_Text_Changed, this));

    // speed
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_static_enemy_speed"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Speed"), UTF8_("Maximum speed"), editbox);

    // editbox->setValidationString("[-+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_speed, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&StaticEnemy::Editor_Speed_Text_Changed, this));

    // fire resistant
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_static_enemy_fire_resistant"));

    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Enabled")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Disabled")));

    if (m_fire_resistant) {
        combobox->setText(UTF8_("Enabled"));
    }
    else {
        combobox->setText(UTF8_("Disabled"));
    }

    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&StaticEnemy::Editor_Fire_Resistant_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Fire Resistant"), UTF8_("If it is resistant against fire"), combobox);

    // ice resistance
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_static_enemy_ice_resistance"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Ice Resistance"), UTF8_("Resistance against Ice (0.0-1.0)"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_ice_resistance, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&StaticEnemy::Editor_Ice_Resistance_Text_Changed, this));

    // init
    Editor_Init();
}

bool StaticEnemy::Editor_Image_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Clear_Images();
    m_image_filename = str_text;
    Add_Image_Set("main", utf8_to_path(m_image_filename));
    Set_Image_Set("main", true);

    return true;
}

bool StaticEnemy::Editor_Rotation_Speed_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Rotation_Speed(string_to_float(str_text));

    return true;
}

bool StaticEnemy::Editor_Path_Identifier_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Path_Identifier(str_text);

    return true;
}

bool StaticEnemy::Editor_Speed_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Speed(string_to_float(str_text));

    return true;
}

bool StaticEnemy::Editor_Fire_Resistant_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    if (item->getText().compare(UTF8_("Enabled")) == 0) {
        m_fire_resistant = true;
    }
    else {
        m_fire_resistant = false;
    }

    return true;
}

bool StaticEnemy::Editor_Ice_Resistance_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    m_ice_resistance = string_to_float(str_text);

    if (m_ice_resistance > 1.0f) {
        m_ice_resistance = 1.0f;
    }

    return true;
}

std::string StaticEnemy::Create_Name(void) const
{
    std::string name = m_name; // dup

    if (m_start_image && !m_start_image->m_name.empty()) {
        name += " " + m_start_image->m_name;
    }

    return name;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

const bool registered_static = Register_Level_Object<StaticEnemy>("enemy", "static");

} // namespace
} // namespace TSC
