/***************************************************************************
 * lava.cpp  -  class for lava blocks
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
#include "../video/renderer.hpp"
#include "lava.hpp"
#include "../level/level_player.hpp"
#include "../enemies/enemy.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"

using namespace TSC;

Lava::Lava(SpriteManager* p_sprite_manager, bool full_tile)
    : MovingSprite(p_sprite_manager, "lava"), m_full_tile(full_tile)
{
    Init();
}

namespace {
std::string Lava_Layer(XmlAttributes& attributes)
{
    const auto layer = attributes.fetch<std::string>("layer", "");
    return layer == "middle" || layer == "bottom" ? layer : "";
}
}

Lava::Lava(XmlAttributes& attributes, SpriteManager* p_sprite_manager)
    : MovingSprite(p_sprite_manager, "lava"),
      m_full_tile(attributes.fetch<bool>("full_tile", false)),
      m_layer(Lava_Layer(attributes))
{
    Init();
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

Lava* Lava::Create_Copy() const
{
    XmlAttributes attrs;
    attrs["posx"] = float_to_string(m_start_pos_x);
    attrs["posy"] = float_to_string(m_start_pos_y);
    attrs["full_tile"] = m_full_tile ? "1" : "0";
    attrs["layer"] = m_layer;
    return new Lava(attrs, m_sprite_manager);
}

Lava::~Lava()
{
    //
}

void Lava::Init()
{
    m_type = TYPE_ACTIVE_SPRITE;
    m_sprite_array = ARRAY_LAVA;
    m_massive_type = MASS_MASSIVE;
    m_pos_z = m_pos_z_massive_start;
    if (m_layer == "middle")
        m_name = _("Lava middle");
    else if (m_layer == "bottom")
        m_name = _("Lava bottom");
    else
        m_name = m_full_tile ? _("Lava fill") : _("Lava");

    m_can_be_ground = true;
    Set_Scale_Directions(true, true, true, true);

    Add_Image_Set("main", "lava/red/" + (m_layer.empty() ? std::string("red") : m_layer) + ".imgset");
    Set_Image_Set("main", true);
}

void Lava::Set_Image(GLSurface* image, bool new_start_image, bool delete_image)
{
    MovingSprite::Set_Image(image, new_start_image, delete_image);
    if ((m_full_tile || !m_layer.empty()) && image) {
        m_col_pos = GLPoint(0, 0);
        m_col_rect.m_w = m_rect.m_w;
        m_col_rect.m_h = m_rect.m_h;
        Update_Position_Rect();
    }
}

void Lava::Update()
{
    Update_Animation();
}

void Lava::Draw(SurfaceRequest* p_request /* = NULL */)
{
    if (!m_valid_draw)
        return;

    if (!m_full_tile || !m_layer.empty()) {
        MovingSprite::Draw(p_request);
        return;
    }

    auto* request = p_request ? p_request : new SurfaceRequest();
    MovingSprite::Draw(request);
    // The bottom of each surface frame is opaque. Mirror it so both ends
    // of the fill meet the bottom edge of the surface or another fill tile.
    request->m_texture_top = 1.0f;
    request->m_texture_bottom = 0.8f;
    request->m_mirror_texture_vertically = true;
    if (!p_request) {
        pRenderer->Add(request);
    }
}

void Lava::Handle_Collision_Player(ObjectCollision* p_collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(p_collision->m_obj);
    if (!player)
        return;

    if (player->m_omega_mode)
        player->m_vely = -35.0f; // Same as in LevelPlayer::Handle_out_of_Level()
    else {
        // Lava collision means instant death, even for invincible Alex
        // (i.e. star or hurt short-term invincibility).
        player->DownGrade_Player(true, true, true);
    }
}

void Lava::Handle_Collision_Enemy(ObjectCollision* p_collision)
{
    // Lava collision means instant death.
    if (auto* enemy = dynamic_cast<Enemy*>(p_collision->m_obj))
        enemy->DownGrade(true);
}

xmlpp::Element* Lava::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = MovingSprite::Save_To_XML_Node(p_element);

    if (!m_layer.empty())
        Add_Property(p_node, "layer", m_layer);
    else if (m_full_tile)
        Add_Property(p_node, "full_tile", true);

    return p_node;
}

std::string Lava::Get_XML_Type_Name()
{
    return "lava";
}

void Lava::Set_Massive_Type(MassiveType type)
{
    // Ignore to prevent "m" toggling in level editor
}

namespace TSC {
namespace {

const bool registered_lava = Register_Level_Object<Lava>("lava");

} // namespace
} // namespace TSC
