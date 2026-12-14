/***************************************************************************
 * jewel.cpp  -  jewel class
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

#include "../core/math/random.hpp"
#include "../level/object_factory.hpp"
#include "../level/collection_records.hpp"
#include "../level/level_manager.hpp"
#include "../objects/ball.hpp"
#include "../objects/jewel.hpp"
#include "../core/game_core.hpp"
#include "../level/level_player.hpp"
#include "../audio/audio.hpp"
#include "../core/framerate.hpp"
#include "../video/animation.hpp"
#include "../core/sprite_manager.hpp"
#include "../gui/hud.hpp"
#include "../user/savegame/save.hpp"
#include "../core/math/utilities.hpp"
#include "../core/i18n.hpp"
#include "../level/level.hpp"
#include "../scripting/events/activate_event.hpp"

#include <algorithm>

namespace TSC {

/* *** *** *** *** *** *** Jewel *** *** *** *** *** *** *** *** *** *** *** */

Jewel::Jewel(SpriteManager* sprite_manager, DefaultColor color /* = COL_BLUE */)
    : MovingSprite(sprite_manager, "item")
{
    Jewel::Init(color);
}

Jewel::Jewel(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "item")
{
    Jewel::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);
    // jewel color
    Set_Jewel_Color(Get_Color_Id(attributes.fetch("color", Get_Color_Name(m_color_type))));
}

Jewel::~Jewel(void)
{
    //
}

void Jewel::Init(DefaultColor color /* = COL_BLUE */)
{
    m_sprite_array = ARRAY_ACTIVE;
    m_massive_type = MASS_PASSIVE;
    m_type = TYPE_JEWEL;
    m_pos_z = 0.041f;
    m_can_be_on_ground = false;

    Set_Jewel_Color(color);
}

Jewel* Jewel::Create_Copy() const
{
    Jewel* jewel = new Jewel(m_sprite_manager);
    jewel->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    jewel->Set_Jewel_Color(m_color_type);
    return jewel;
}

std::string Jewel::Get_XML_Type_Name()
{
    return "jewel";
}

xmlpp::Element* Jewel::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = MovingSprite::Save_To_XML_Node(p_element);

    // color
    Add_Property(p_node, "color", Get_Color_Name(m_color_type));

    return p_node;
}

void Jewel::Load_From_Savegame(SaveLevelObject* save_object)
{
    MovingSprite::Load_From_Savegame(save_object);
}

void Jewel::Set_Jewel_Color(DefaultColor color)
{
    m_color_type = color == COL_RED ? COL_RED : COL_BLUE;

    // clear images
    Clear_Images();

    const bool falling = dynamic_cast<const FallingJewel*>(this) != nullptr;
    if (falling) {
        if (m_color_type == COL_RED) {
            Add_Image_Set("main", "game/items/goldpiece/red/falling.imgset");

            m_name = _("Red Falling Jewel");
        }
        // default is blue
        else {
            Add_Image_Set("main", "game/items/goldpiece/yellow/falling.imgset");

            m_name = _("Falling Jewel");
        }
    }
    else {
        if (m_color_type == COL_RED) {
            Add_Image_Set("main", "game/items/goldpiece/red/jewel.imgset");

            m_name = _("Red Jewel");
        }
        // default is blue
        else {
            Add_Image_Set("main", "game/items/goldpiece/yellow/jewel.imgset");

            m_name = _("Jewel");
        }
    }

    Set_Image_Set("main", true);
    if (falling || dynamic_cast<const JumpingJewel*>(this)) {
        Set_Animation_Speed(1.143);
    }
    else {
        Set_Animation_Speed(1.0);
    }
}

void Jewel::Activate()
{
    auto* player = m_sprite_manager ? m_sprite_manager->Get_Scene_Player() : nullptr;
    Activate(dynamic_cast<LevelPlayer*>(player));
}

void Jewel::Activate(LevelPlayer* player)
{
    if (!m_active) {
        return;
    }

    // animation
    auto anim = std::make_unique<AnimationJewel>(
        m_sprite_manager, m_pos_x + (m_col_rect.m_w / 10), m_pos_y + (m_col_rect.m_h / 10));

    // gold
    unsigned int points = 0;

    if (m_color_type == COL_RED) {
        if (!m_spawned && typeid(*this) == typeid(Jewel) && pLevel_Manager &&
            pLevel_Manager->m_course_clear.entry_points)
            Collection::Add(pLevel_Manager->m_game_values.level, Collection::run_red_jewels, 1);
        gp_hud->Add_Jewels(5, player);
        points = 100;

        anim->Set_Scale(1.2f, true);
    }
    else {
        gp_hud->Add_Jewels(1, player);
        points = 5;
    }

    if (m_sprite_manager)
        m_sprite_manager->Add_Animation(std::move(anim));

    // if jumping double the points
    if (dynamic_cast<const JumpingJewel*>(this)) {
        points *= 2;
    }
    else {
        if (m_color_type == COL_RED) {
            pAudio->Play_Sound("item/jewel_2.ogg");
        }
        else {
            pAudio->Play_Sound("item/jewel_1.ogg");
        }
    }

    gp_hud->Add_Points(points, m_pos_x + m_col_rect.m_w / 2, m_pos_y + 2);

    Scripting::ActivateEvent evt;
    evt.Fire(*this);

    // if spawned destroy
    if (m_spawned) {
        Destroy();
    }
    // hide
    else {
        Set_Active(false);
    }
}

void Jewel::Update(void)
{
    if (!m_valid_update || !Is_Visible_On_Screen()) {
        return;
    }

    Update_Animation();
}

void Jewel::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // don't draw in leveleditor if spawned ingame
    if (editor_level_enabled && m_spawned) {
        return;
    }

    MovingSprite::Draw(request);
}

bool Jewel::Is_Update_Valid()
{
    // if not visible
    if (!m_active) {
        return false;
    }

    return true;
}

void Jewel::Handle_Collision_Player(ObjectCollision* collision)
{
    // invalid
    if (collision->m_direction == DIR_UNDEFINED) {
        return;
    }

    if (auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj))
        Activate(player);
}

void Jewel::Handle_Collision_Lava(ObjectCollision* collision)
{
    Set_Active(false);
}

/* *** *** *** *** *** *** JumpingJewel *** *** *** *** *** *** *** *** *** *** *** */

JumpingJewel::JumpingJewel(SpriteManager* sprite_manager, DefaultColor color, LevelPlayer* player)
        : Jewel(sprite_manager, color)
{
    m_type = TYPE_JUMPING_JEWEL;
    Set_Jewel_Color(color);
    Set_Spawned(true);

    if (player && sprite_manager && player->m_sprite_manager == sprite_manager) {
        const int index = player == sprite_manager->Get_Scene_Player() ? -1 : sprite_manager->Get_Array_Num(player);
        m_credit.Set_Target(*player, index);
    }

    m_vely = -18.0f;
}

JumpingJewel::JumpingJewel(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : JumpingJewel(sprite_manager, Get_Color_Id(attributes.fetch("color", "blue")))
{
    Set_Pos(attributes.fetch<float>("posx", 0.0f), attributes.fetch<float>("posy", 0.0f), true);
    // The runtime record supplies velocity when the jewel is moving.
    m_velx = 0.0f;
    m_vely = 0.0f;
}

std::string JumpingJewel::Get_XML_Type_Name()
{
    return "jumping_jewel";
}

JumpingJewel::~JumpingJewel(void)
{
    //
}

void JumpingJewel::Update(void)
{
    if (!m_active) {
        return;
    }

    Update_Animation();

    // add velocity downwards
    if (m_vely < 8.0f) {
        Add_Velocity_Y_Max(1.62f, 8.0f);
    }
    // Scripted or restored jewels without recorded credit use the usual fallback.
    else if (!m_credit.m_target_id) {
        Activate();
    }
    else {
        // If the original player is gone, award the shared jewel without an actor callback.
        auto* player = m_credit.Resolve_Target(m_sprite_manager)
            ? dynamic_cast<LevelPlayer*>(m_credit.m_obj) : nullptr;
        Activate(player);
    }
}

CollisionValidType JumpingJewel::Validate_Collision(Sprite* obj)
{
    return COL_VTYPE_NOT_VALID;
}

/* *** *** *** *** *** *** FallingJewel *** *** *** *** *** *** *** *** *** *** *** */

FallingJewel::FallingJewel(SpriteManager* sprite_manager, ObjectDirection dir /* = DIR_NOTHING */, DefaultColor color /* = COL_BLUE */)
        : Jewel(sprite_manager, color)
{
    m_type = TYPE_FALLING_JEWEL;
    Set_Jewel_Color(color);
    m_camera_range = 2000;
    m_gravity_max = 25.0f;
    m_can_be_on_ground = true;

    // direction set
    if (dir == DIR_LEFT || dir == DIR_RIGHT) {
        m_direction = dir;
    }
    // set a random direction
    else {
        if (Gameplay_Random(2) != 1) {
            m_direction = DIR_LEFT;
        }
        else {
            m_direction = DIR_RIGHT;
        }
    }

    if (m_direction == DIR_RIGHT) {
        m_velx = 5.0f;
    }
    else {
        m_velx = -5.0f;
    }
}

FallingJewel::FallingJewel(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : FallingJewel(sprite_manager, DIR_LEFT, Get_Color_Id(attributes.fetch("color", "blue")))
{
    Set_Pos(attributes.fetch<float>("posx", 0.0f), attributes.fetch<float>("posy", 0.0f), true);
    // The runtime record supplies velocity when the jewel is moving.
    m_velx = 0.0f;
    m_vely = 0.0f;
}

std::string FallingJewel::Get_XML_Type_Name()
{
    return "falling_jewel";
}

FallingJewel::~FallingJewel(void)
{
    //
}

void FallingJewel::Update(void)
{
    if (!Can_Update_In_Range()) {
        return;
    }

    Update_Animation();

    // Add Gravitation
    if (!m_ground_object) {
        Apply_Gravity(1.2f);
    }
}

CollisionValidType FallingJewel::Validate_Collision(Sprite* obj)
{
    // basic validation checking
    CollisionValidType basic_valid = Validate_Collision_Ghost(obj);

    // found valid collision
    if (basic_valid != COL_VTYPE_NOT_POSSIBLE) {
        return basic_valid;
    }

    if (dynamic_cast<LevelPlayer*>(obj))
        return COL_VTYPE_INTERNAL;
    if (dynamic_cast<Ball*>(obj))
        return COL_VTYPE_NOT_VALID;

    if (obj->m_massive_type == MASS_MASSIVE) {
        if (obj->m_sprite_array == ARRAY_ENEMY) {
            return COL_VTYPE_NOT_VALID;
        }

        return COL_VTYPE_BLOCKING;
    }
    if (obj->m_massive_type == MASS_HALFMASSIVE) {
        // if moving downwards and the object is on bottom
        if (m_vely >= 0.0f && Is_On_Top(obj)) {
            return COL_VTYPE_BLOCKING;
        }
    }

    return COL_VTYPE_NOT_VALID;
}

void FallingJewel::Handle_Collision_Massive(ObjectCollision* collision)
{
    if (collision->m_direction == DIR_RIGHT || collision->m_direction == DIR_LEFT) {
        Turn_Around(collision->m_direction);
    }
    else if (collision->m_direction == DIR_UP) {
        m_vely = -(m_vely * 0.3f);
    }
    else if (collision->m_direction == DIR_DOWN) {
        // minimal value for a jump
        if (m_vely > 0.5f) {
            // Upward velocity is negative. Cap the rebound speed at ten.
            m_vely = std::max(-10.0f, -m_vely * 0.5f);
        }
        else {
            m_vely = 0.0f;
        }
    }
}

void FallingJewel::Handle_Collision_Box(ObjectDirection cdirection, GLRect* r2, LevelPlayer*)
{
    // if unsupported collision direction
    if (cdirection != DIR_DOWN && cdirection != DIR_LEFT && cdirection != DIR_RIGHT) {
        return;
    }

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

    Reset_On_Ground();
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

const bool registered_jewel = Register_Level_Object<Jewel>("item", "jewel");
const bool registered_jumping_jewel = Register_Level_Object<JumpingJewel>("item", "jumping_jewel");
const bool registered_falling_jewel = Register_Level_Object<FallingJewel>("item", "falling_jewel");

const bool registered_goldpiece = Register_Level_Object<Jewel>("item", "goldpiece");

} // namespace
} // namespace TSC
