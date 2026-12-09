/***************************************************************************
 * rescue_item.hpp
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

#include "../objects/powerups/powerup.hpp"
#include "../core/game_core.hpp"
#include "../level/level_player.hpp"
#include "../gui/hud.hpp"
#include "../core/framerate.hpp"
#include "../video/animation.hpp"
#include "../video/gl_surface.hpp"
#include "../user/savegame/save.hpp"
#include "../core/math/utilities.hpp"
#include "../core/i18n.hpp"
#include "../level/level.hpp"
#include "../level/object_factory.hpp"
#include "../core/xml_attributes.hpp"
#include "../scripting/events/activate_event.hpp"
#include "../core/global_basic.hpp"
#include "rescue_item.hpp"
#include "../user/savegame/save_level.hpp"

// Place it in front of most stuff
#define RESCUE_ITEM_Z_POS 0.1299f

using namespace TSC;

RescueItem::RescueItem(SpriteManager* p_sprite_manager)
    : MovingSprite(p_sprite_manager, "rescue_item")
{
    m_sprite_array = ARRAY_ACTIVE;
    m_massive_type = MASS_PASSIVE;
    m_type = TYPE_UNDEFINED;
    m_pos_z = RESCUE_ITEM_Z_POS;
    m_gravity_max = 5.0f;
    m_can_be_on_ground = false;
    m_color.alpha = 150;

    Set_Spawned(true); // These are always spawned
}

RescueItem::RescueItem(XmlAttributes& attributes, SpriteManager* manager)
    : RescueItem(manager)
{
    const int item = attributes.exists("reserve_type")
        ? SaveLevelObject::Read_Int(attributes, "reserve_type").value_or(TYPE_UNDEFINED)
        : TYPE_BERRY_GROWTH;
    // Validate the serialized value before converting it to the sprite enum.
    if (item == TYPE_BERRY_GROWTH || item == TYPE_BERRY_ICE || item == TYPE_FIREPLANT)
        Set_Item_Type(static_cast<SpriteType>(item));
    else
        Set_Item_Type(TYPE_UNDEFINED);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

xmlpp::Element* RescueItem::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = MovingSprite::Save_To_XML_Node(parent);
    Add_Property(node, "reserve_type", static_cast<int>(m_item_type));
    return node;
}

RescueItem::~RescueItem()
{
    //
}

void RescueItem::Draw(SurfaceRequest* request)
{
    if (!m_valid_draw)
        return;

    if (editor_level_enabled)
        return;

    MovingSprite::Draw(request);
}

bool RescueItem::Is_Update_Valid(void)
{
    // if not visible
    if (!m_active) {
        return false;
    }

    return true;
}

/**
 * A reserve item can only be collected by the primary player.
 */
CollisionValidType RescueItem::Validate_Collision(Sprite* obj)
{
    // basic validation checking
    CollisionValidType basic_valid = Validate_Collision_Ghost(obj);

    // found valid collision
    if (basic_valid != COL_VTYPE_NOT_POSSIBLE) {
        return basic_valid;
    }

    // The HUD reserve is available only to its owner in this scene.
    if (obj == pLevel_Player && obj->m_sprite_manager == m_sprite_manager)
        return COL_VTYPE_INTERNAL;
    else
        return COL_VTYPE_NOT_VALID;

}

void RescueItem::Handle_out_of_Level(ObjectDirection dir)
{
    Destroy();
}

void RescueItem::Handle_Collision_Player(ObjectCollision* collision)
{
    if (m_auto_destroy || !pLevel_Player || collision->m_obj != pLevel_Player ||
        pLevel_Player->m_sprite_manager != m_sprite_manager)
        return;

    pLevel_Player->Get_Item(m_item_type);
    Destroy();
}

void RescueItem::Set_Item_Type(SpriteType type)
{
    Set_Color_Combine(0, 0, 0, 0);
    Clear_Images();

    switch (type)
    {
    case TYPE_BERRY_GROWTH:
        Add_Image_Set("main", "game/items/berry_big.imgset");
        break;
    case TYPE_BERRY_ICE:
        Add_Image_Set("main", "game/items/berry_ice.imgset");
        break;
    case TYPE_FIREPLANT:
        Add_Image_Set("main", "game/items/berry_fire.imgset");
        break;
    default:
        std::cerr << "Warning: Invalid rescue item type set, using normal berry instead." << std::endl;
        type = TYPE_BERRY_GROWTH;
        Add_Image_Set("main", "game/items/berry_big.imgset");
    }

    m_item_type = type;
    // Keep the legacy type code used by saved object records.
    m_type = type;
    Set_Image_Set("main", true);
}

namespace {

const bool registered_rescue_item = Register_Level_Object<RescueItem>("rescue_item");

} // namespace
