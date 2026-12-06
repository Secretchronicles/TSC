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

#include "../video/renderer.hpp"
#include "lava.hpp"
#include "../level/level_player.hpp"
#include "../enemies/enemy.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"

using namespace TSC;

cLava::cLava(cSprite_Manager* p_sprite_manager, bool full_tile)
    : cMovingSprite(p_sprite_manager, "lava"), m_full_tile(full_tile)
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

cLava::cLava(XmlAttributes& attributes, cSprite_Manager* p_sprite_manager)
    : cMovingSprite(p_sprite_manager, "lava"),
      m_full_tile(attributes.fetch<bool>("full_tile", false)),
      m_layer(Lava_Layer(attributes))
{
    Init();
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

cLava* cLava::Create_Copy() const
{
    XmlAttributes attrs;
    attrs["posx"] = float_to_string(m_start_pos_x);
    attrs["posy"] = float_to_string(m_start_pos_y);
    attrs["full_tile"] = m_full_tile ? "1" : "0";
    attrs["layer"] = m_layer;
    return new cLava(attrs, m_sprite_manager);
}

cLava::~cLava()
{
    //
}

void cLava::Init()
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

void cLava::Set_Image(cGL_Surface* image, bool new_start_image, bool delete_image)
{
    cMovingSprite::Set_Image(image, new_start_image, delete_image);
    if ((m_full_tile || !m_layer.empty()) && image) {
        m_col_pos = GL_point(0, 0);
        m_col_rect.m_w = m_rect.m_w;
        m_col_rect.m_h = m_rect.m_h;
        Update_Position_Rect();
    }
}

void cLava::Update()
{
    Update_Animation();
}

void cLava::Draw(cSurface_Request* p_request /* = NULL */)
{
    if (!m_valid_draw)
        return;

    if (!m_full_tile || !m_layer.empty()) {
        cMovingSprite::Draw(p_request);
        return;
    }

    auto* request = p_request ? p_request : new cSurface_Request();
    cMovingSprite::Draw(request);
    // The bottom of each surface frame is opaque. Mirror it so both ends
    // of the fill meet the bottom edge of the surface or another fill tile.
    request->m_texture_top = 1.0f;
    request->m_texture_bottom = 0.8f;
    request->m_mirror_texture_vertically = true;
    if (!p_request) {
        pRenderer->Add(request);
    }
}

void cLava::Handle_Collision_Player(cObjectCollision* p_collision)
{
    if (pLevel_Player->m_omega_mode)
        pLevel_Player->m_vely = -35.0f; // Same as in cLevel_Player::Handle_out_of_Level()
    else {
        // Lava collision means instant death, even for invincible Alex
        // (i.e. star or hurt short-term invincibility).
        pLevel_Player->DownGrade_Player(true, true, true);
    }
}

void cLava::Handle_Collision_Enemy(cObjectCollision* p_collision)
{
    cEnemy* p_enemy = static_cast<cEnemy*>(p_collision->m_obj);

    // Lava collision means instant death.
    p_enemy->DownGrade(true);
}

xmlpp::Element* cLava::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = cMovingSprite::Save_To_XML_Node(p_element);

    if (!m_layer.empty())
        Add_Property(p_node, "layer", m_layer);
    else if (m_full_tile)
        Add_Property(p_node, "full_tile", true);

    return p_node;
}

std::string cLava::Get_XML_Type_Name()
{
    return "lava";
}

void cLava::Set_Massive_Type(MassiveType type)
{
    // Ignore to prevent "m" toggling in level editor
}
