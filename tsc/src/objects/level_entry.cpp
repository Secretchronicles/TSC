/***************************************************************************
 * level_entry.cpp  -  entry point to enter a level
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
#include "../objects/level_entry.hpp"
#include "../level/level_player.hpp"
#include "../core/game_core.hpp"
#include "../audio/audio.hpp"
#include "../core/framerate.hpp"
#include "../core/main.hpp"
#include "../video/gl_surface.hpp"
#include "../video/renderer.hpp"
#include "../level/level.hpp"
#include "../core/i18n.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "../scripting/events/enter_event.hpp"

namespace TSC {

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

LevelEntry::LevelEntry(SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "level_entry")
{
    LevelEntry::Init();
}

LevelEntry::LevelEntry(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "level_entry")
{
    LevelEntry::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);
    // type
    Set_Type(static_cast<Level_Entry_type>(attributes.fetch<int>("type", m_entry_type)));
    // name
    Set_Name(attributes["name"]);
    // direction
    Set_Direction(Get_Direction_Id(attributes.fetch("direction", Get_Direction_Name(m_start_direction))));
}

LevelEntry::~LevelEntry(void)
{
}

void LevelEntry::Init(void)
{
    m_sprite_array = ARRAY_ACTIVE;
    m_type = TYPE_LEVEL_ENTRY;
    m_massive_type = MASS_PASSIVE;
    m_name = "Level Entry";
    m_editor_pos_z = 0.112f;
    m_camera_range = 1000;

    // size
    m_rect.m_w = 10;
    m_rect.m_h = 20;
    m_col_rect.m_w = m_rect.m_w;
    m_col_rect.m_h = m_rect.m_h;
    m_start_rect.m_w = m_rect.m_w;
    m_start_rect.m_h = m_rect.m_h;

    m_entry_type = LEVEL_ENTRY_WARP;
    Set_Direction(DIR_UP);

    m_editor_color = lightblue;
    m_editor_color.alpha = 128;
}

LevelEntry* LevelEntry::Create_Copy() const
{
    LevelEntry* level_entry = new LevelEntry(m_sprite_manager);
    level_entry->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    level_entry->Set_Type(m_entry_type);
    level_entry->Set_Direction(m_start_direction);
    level_entry->Set_Name(m_entry_name);
    return level_entry;
}

std::string LevelEntry::Get_XML_Type_Name()
{
    return int_to_string(m_entry_type);
}

xmlpp::Element* LevelEntry::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = MovingSprite::Save_To_XML_Node(p_element);

    // direction
    if (m_entry_type == LEVEL_ENTRY_WARP)
        Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));
    // name
    if (!m_entry_name.empty())
        Add_Property(p_node, "name", m_entry_name);

    return p_node;
}

void LevelEntry::Set_Direction(const ObjectDirection dir)
{
    // already set
    if (m_direction == dir) {
        return;
    }

    MovingSprite::Set_Direction(dir, true);
}

std::string LevelEntry::Create_Name(void) const
{
    std::string name = m_name; // Dup

    if (m_entry_type == LEVEL_ENTRY_BEAM) {
        name += _(" Beam");
    }
    else if (m_entry_type == LEVEL_ENTRY_WARP) {
        name += _(" Warp");

        if (m_direction == DIR_UP) {
            name += " U";
        }
        else if (m_direction == DIR_LEFT) {
            name += " L";
        }
        else if (m_direction == DIR_DOWN) {
            name += " D";
        }
        else if (m_direction == DIR_RIGHT) {
            name += " R";
        }
    }

    return name;
}

void LevelEntry::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // draw color rect
    pVideo->Draw_Rect(m_col_rect.m_x - pActive_Camera->m_x, m_col_rect.m_y - pActive_Camera->m_y, m_col_rect.m_w, m_col_rect.m_h, m_editor_pos_z, &m_editor_color);
}

void LevelEntry::Activate(void)
{
    pLevel_Player->Clear_Blocked_Warp_Exits();

    // warp player in
    if (m_entry_type == LEVEL_ENTRY_WARP) {
        const bool was_warping = pLevel_Player->Get_Warping();
        pLevel_Player->Set_Warping(true);
        pAudio->Play_Sound("leave_pipe.ogg");

        // set state to linked to stop checking for on ground objects which sometimes changes the position
        MovingSpriteState player_state = pLevel_Player->m_state;
        pLevel_Player->m_state = STA_OBJ_LINKED;

        pLevel_Player->Stop_Ducking();
        pLevel_Player->Reset_On_Ground();

        // set position
        pLevel_Player->Set_Pos(Get_Player_Pos_X(), Get_Player_Pos_Y());

        // set image
        if (m_direction == DIR_UP || m_direction == DIR_DOWN) {
            pLevel_Player->Set_Image_Num(ALEX_IMG_FALL + pLevel_Player->m_direction);
        }
        else if (m_direction == DIR_LEFT || m_direction == DIR_RIGHT) {
            pLevel_Player->Set_Image_Num(pLevel_Player->m_direction);

            // set rotation
            if (m_direction == DIR_RIGHT) {
                pLevel_Player->Set_Rotation_Z(90);
            }
            else if (m_direction == DIR_LEFT) {
                pLevel_Player->Set_Rotation_Z(270);
            }
        }

        // change position z to be behind massive for the animation
        float player_posz = pLevel_Player->m_pos_z;
        pLevel_Player->m_pos_z = 0.0799f;

        // move slowly out
        while (true) {
            if (m_direction == DIR_DOWN) {
                pLevel_Player->Move(0.0f, 2.8f);

                if (pLevel_Player->m_pos_y > m_rect.m_y + m_rect.m_h) {
                    break;
                }
            }
            else if (m_direction == DIR_UP) {
                pLevel_Player->Move(0.0f, -2.8f);

                if (pLevel_Player->m_col_rect.m_y + pLevel_Player->m_col_rect.m_h < m_rect.m_y) {
                    break;
                }
            }
            else if (m_direction == DIR_RIGHT) {
                pLevel_Player->Move(2.0f, 0.0f);

                if (pLevel_Player->m_pos_x > m_rect.m_x + m_rect.m_w) {
                    break;
                }
            }
            else if (m_direction == DIR_LEFT) {
                pLevel_Player->Move(-2.0f, 0.0f);

                if (pLevel_Player->m_col_rect.m_x + pLevel_Player->m_col_rect.m_w < m_rect.m_x) {
                    break;
                }
            }
            else {
                break;
            }

            // update audio
            pAudio->Update();
            // center camera
            pActive_Camera->Center();
            // keep particles on screen
            for (cSprite_List::iterator itr = m_sprite_manager->objects.begin(); itr != m_sprite_manager->objects.end(); ++itr) {
                Sprite* obj = (*itr);

                if (auto* emitter = dynamic_cast<ParticleEmitter*>(obj)) {
                    emitter->Update_Position();
                }
            }
            // draw
            Draw_Game();

            pVideo->Render();
            pFramerate->Update();
        }

        // set position z back
        pLevel_Player->m_pos_z = player_posz;
        // set state back
        pLevel_Player->m_state = player_state;
        pLevel_Player->Set_Warping(was_warping);
        pLevel_Player->Block_Overlapping_Warp_Exits();

        if (m_direction == DIR_RIGHT || m_direction == DIR_LEFT) {
            pLevel_Player->Set_Rotation_Z(0);
        }
    }
    // beam player in
    else if (m_entry_type == LEVEL_ENTRY_BEAM) {
        // set position
        pLevel_Player->Set_Pos(Get_Player_Pos_X(), Get_Player_Pos_Y());
    }

    pLevel_Player->Clear_Collisions();

    // Fire entry event
    Scripting::EnterEvent evt;
    evt.Fire(pActive_Level->m_mruby, this);
}

void LevelEntry::Set_Type(Level_Entry_type new_type)
{
    m_entry_type = new_type;
}

float LevelEntry::Get_Player_Pos_X(void) const
{
    if (m_entry_type == LEVEL_ENTRY_WARP) {
        // left
        if (m_direction == DIR_LEFT) {
            return m_col_rect.m_x - pLevel_Player->m_col_pos.m_y + m_col_rect.m_w;
        }
        // right
        else if (m_direction == DIR_RIGHT) {
            return m_col_rect.m_x - pLevel_Player->m_col_pos.m_y - m_col_rect.m_w - pLevel_Player->m_col_rect.m_w;
        }

        // up/down
        return m_col_rect.m_x - pLevel_Player->m_col_pos.m_x + (m_col_rect.m_w * 0.5f) - (pLevel_Player->m_col_rect.m_w * 0.5f);
    }
    else if (m_entry_type == LEVEL_ENTRY_BEAM) {
        return m_col_rect.m_x + (m_col_rect.m_w * 0.5f) - pLevel_Player->m_col_pos.m_y - (pLevel_Player->m_col_rect.m_w * 0.5f);
    }

    return 0;
}

float LevelEntry::Get_Player_Pos_Y(void) const
{
    if (m_entry_type == LEVEL_ENTRY_WARP) {
        // up
        if (m_direction == DIR_UP) {
            return m_col_rect.m_y - pLevel_Player->m_col_pos.m_y + m_col_rect.m_h;
        }
        // down
        else if (m_direction == DIR_DOWN) {
            return m_col_rect.m_y - pLevel_Player->m_col_pos.m_y - 5 - pLevel_Player->m_rect.m_h;
        }

        // left/right
        return m_col_rect.m_y - pLevel_Player->m_col_pos.m_y + (m_col_rect.m_h * 0.5f) - (pLevel_Player->m_col_rect.m_h * 0.5f);
    }
    else if (m_entry_type == LEVEL_ENTRY_BEAM) {
        return m_col_rect.m_y + m_col_rect.m_h - pLevel_Player->m_col_pos.m_y - pLevel_Player->m_col_rect.m_h;
    }

    return 0;
}

void LevelEntry::Set_Name(const std::string& str_name)
{
    // Set new name
    m_entry_name = str_name;

    // if empty don't create editor image
    if (m_entry_name.empty()) {
        return;
    }
}

bool LevelEntry::Is_Draw_Valid(void)
{
    // if editor not enabled
    if (!editor_enabled) {
        return false;
    }

    // if not active or not visible on the screen
    if (!m_active || !Is_Visible_On_Screen()) {
        return false;
    }

    return true;
}

void LevelEntry::Editor_Activate(void)
{
    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // warp
    if (m_entry_type == LEVEL_ENTRY_WARP) {
        // direction
        CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "level_entry_direction"));

        combobox->addItem(new CEGUI::ListboxTextItem("up"));
        combobox->addItem(new CEGUI::ListboxTextItem("down"));
        combobox->addItem(new CEGUI::ListboxTextItem("right"));
        combobox->addItem(new CEGUI::ListboxTextItem("left"));
        combobox->setText(Get_Direction_Name(m_start_direction));

        combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&LevelEntry::Editor_Direction_Select, this));
        pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("The direction to come out"), combobox);
    }

    // destination entry
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "level_entry_name"));
    pLevel_Editor->Add_Config_Widget(reinterpret_cast<const CEGUI::utf8*>(C_("level", "Name")), UTF8_("Name for identification"), editbox);

    editbox->setText(m_entry_name.c_str());
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&LevelEntry::Editor_Name_Text_Changed, this));

    // init
    Editor_Init();
}

bool LevelEntry::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    Set_Direction(Get_Direction_Id(item->getText().c_str()));

    return true;
}

bool LevelEntry::Editor_Name_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Name(str_text);

    return true;
}

void LevelEntry::Set_Massive_Type(MassiveType type)
{
    // Ignore to prevent "m" toggling in level editor
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

std::vector<Sprite*> Create_Level_Entries_From_XML(XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // If V1.9 and lower: Move Y coordinate bottom to 0
    if (engine_version < 35 && attributes.count("posy") > 0)
        attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);

    result.push_back(new LevelEntry(attributes, p_sprite_manager));
    return result;
}

const bool registered_level_entry = Register_Level_Object("level_entry", "", Create_Level_Entries_From_XML);

} // namespace
} // namespace TSC
