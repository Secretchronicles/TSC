/***************************************************************************
 * secret_area.cpp - Where you find bonuses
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
#include "../core/global_game.hpp"
#include "secret_area.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "../video/renderer.hpp"
#include "../core/framerate.hpp"
#include "../user/savegame/save_level.hpp"
#include "../scripting/events/activate_event.hpp"

using namespace TSC;

SecretArea::SecretArea(SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "secretarea")
{
    SecretArea::Init();
}

SecretArea::SecretArea(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "secretarea")
{
    SecretArea::Init();

    // position and sizing
    GLRect r;
    r.m_x = string_to_float(attributes["posx"]);
    r.m_y = string_to_float(attributes["posy"]);
    r.m_w = string_to_float(attributes["width"]);
    r.m_h = string_to_float(attributes["height"]);
    Set_Rect(r, true);
}

SecretArea::~SecretArea(void)
{
    if (mp_msg_window) {
        CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->removeChild(mp_msg_window);
        CEGUI::WindowManager::getSingleton().destroyWindow(mp_msg_window);
        mp_msg_window = NULL;
    }
}

void SecretArea::Init()
{
    m_sprite_array = ARRAY_ACTIVE;
    m_type = TYPE_SECRET_AREA;
    m_name = _("Secret Area");
    m_massive_type = MASS_PASSIVE;
    m_editor_pos_z = 0.112f;
    m_camera_range = 1000;

    // size
    Set_Rect(GLRect(m_rect.m_x, m_rect.m_y, 100, 100), true);

    m_transparency_counter = 0.0f;
    m_move_counter = 0.0f;
    mp_msg_window = NULL;
    m_activated = false;
}

SecretArea* SecretArea::Create_Copy() const
{
    SecretArea* secarea = new SecretArea(m_sprite_manager);
    secarea->Set_Rect(m_rect, true);
    secarea->m_activated = m_activated;
    return secarea;
}

/**
 * Set the entire extends of the secret area at once, rather than
 * having to cater for all possible X/Y positions and rectangles
 * involved.
 */
void SecretArea::Set_Rect(GLRect rect, bool new_start_pos /* = false */)
{
    Set_Pos(rect.m_x, rect.m_y, new_start_pos);
    m_rect.m_w       = rect.m_w;
    m_rect.m_h       = rect.m_h;
    m_col_rect.m_w   = m_rect.m_w;
    m_col_rect.m_h   = m_rect.m_h;
    m_start_rect.m_w = m_rect.m_w;
    m_start_rect.m_h = m_rect.m_h;
}

void SecretArea::Update(void)
{
    if (mp_msg_window) {
        const static float alpha_max = 1.0f /* max alpha*/ / 100.0f /* max time */;
        if (m_transparency_counter >= 100.0f) {
            CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->removeChild(mp_msg_window);
            CEGUI::WindowManager::getSingleton().destroyWindow(mp_msg_window);
            mp_msg_window = NULL;
        }
        else {
            mp_msg_window->setAlpha(1.0f - m_transparency_counter * alpha_max);
            m_transparency_counter += pFramerate->m_speed_factor;

            if (m_move_counter >= 2.5f) {
                mp_msg_window->setYPosition(mp_msg_window->getYPosition() - CEGUI::UDim::px());
                m_move_counter = 0.0f;
            }
            else {
                m_move_counter += pFramerate->m_speed_factor;
            }
        }
    }

    // Award this shared discovery once when any player in this level enters.
    if (!m_activated && pActive_Level && pActive_Level->m_sprite_manager == m_sprite_manager &&
        Is_In_Range() && m_sprite_manager->Has_Living_Player_In(m_col_rect))
        Activate();
}

void SecretArea::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw)
        return;

    // draw rect
    RectRequest* req = new RectRequest();
    pVideo->Draw_Rect(m_col_rect.m_x - pActive_Camera->m_x, m_col_rect.m_y - pActive_Camera->m_y, m_col_rect.m_w, m_col_rect.m_h, m_editor_pos_z, &orange, req);
    req->m_filled = false;
    req->m_line_width = 6.0f;
    pRenderer->Add(req);
}

bool SecretArea::Is_Draw_Valid(void)
{
    // if editor not enabled
    if (!editor_enabled) {
        return false;
    }

    // if not visible on the screen
    if (!m_active || !Is_Visible_On_Screen()) {
        return false;
    }

    return true;
}

void SecretArea::Activate(void)
{
    if (m_activated)
        return;

    if (mp_msg_window) { // This should never happen, because m_activate is true in that case
        CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->removeChild(mp_msg_window);
        CEGUI::WindowManager::getSingleton().destroyWindow(mp_msg_window);
        mp_msg_window = NULL;
    }

    mp_msg_window = CEGUI::WindowManager::getSingleton().loadLayoutFromFile("secret_area_message.layout");
    mp_msg_window->getChild("message")->setText(UTF8_("You found a secret area!"));
    CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->addChild(mp_msg_window);

    m_transparency_counter = 0.0f;
    m_move_counter = 0.0f;
    m_activated = true;

    Scripting::ActivateEvent evt;
    evt.Fire(pActive_Level->m_mruby, this);
}

void SecretArea::Editor_Activate(void)
{
}

void SecretArea::Editor_Deactivate(void)
{
    MovingSprite::Editor_Deactivate();
}

void SecretArea::Editor_State_Update(void)
{
}

xmlpp::Element* SecretArea::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = MovingSprite::Save_To_XML_Node(p_element);
    Add_Property(p_node, "width", m_rect.m_w);
    Add_Property(p_node, "height", m_rect.m_h);

    return p_node;
}

bool SecretArea::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    MovingSprite::Save_To_Savegame_XML_Node(p_element);

    if (m_activated)
        Add_Property(p_element, "activated", m_activated);

    return true;
}

void SecretArea::Load_From_Savegame(SaveLevelObject* save_object)
{
    MovingSprite::Load_From_Savegame(save_object);

    if (save_object->exists("activated"))
        m_activated = string_to_bool(save_object->Get_Value("activated"));
}

std::string SecretArea::Get_XML_Type_Name()
{
    return "secretarea";
}

void SecretArea::Set_Massive_Type(MassiveType type)
{
    // Ignore to prevent "m" toggling in level editor
}

namespace TSC {
namespace {

const bool registered_secretarea = Register_Level_Object<SecretArea>("secretarea");

} // namespace
} // namespace TSC
