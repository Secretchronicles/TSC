/***************************************************************************
 * level_exit.cpp  -  area to exit the current level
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

#include "../level/object_factory.hpp"
#include "../objects/level_exit.hpp"
#include "../level/level_player.hpp"
#include "../core/game_core.hpp"
#include "../user/preferences.hpp"
#include "../user/savegame/save_level.hpp"
#include "../audio/audio.hpp"
#include "../core/framerate.hpp"
#include "../core/main.hpp"
#include "../video/gl_surface.hpp"
#include "../video/renderer.hpp"
#include "../level/level.hpp"
#include "../core/i18n.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "../scripting/events/exit_event.hpp"

#include <algorithm>

namespace TSC {

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

LevelExit::LevelExit(SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "levelexit")
{
    LevelExit::Init();
}

LevelExit::LevelExit(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "levelexit")
{
    LevelExit::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    if (const auto type = SaveLevelObject::Read_Int(attributes, "type");
        type && *type >= LEVEL_EXIT_BEAM && *type <= LEVEL_EXIT_TELEPORT)
        Set_Type(static_cast<LevelExitType>(*type));

    if (const auto motion = SaveLevelObject::Read_Int(attributes, "camera_motion");
        motion && *motion >= CAMERA_MOVE_NONE && *motion <= CAMERA_MOVE_ALONG_PATH_BACKWARDS)
        Set_Camera_Motion(static_cast<CameraMovement>(*motion));

    // destination level
    Set_Level(attributes["level_name"]);

    // destination entry
    Set_Entry(attributes["entry"]);

    // return level
    Set_Return_Level(attributes["return_level_name"]);

    // return entry
    Set_Return_Entry(attributes["return_entry"]);

    // exit name
    Set_Exit_Name(attributes["exit_name"]);

    // path identifier
    if (m_exit_motion == CAMERA_MOVE_ALONG_PATH || m_exit_motion == CAMERA_MOVE_ALONG_PATH_BACKWARDS)
        Set_Path_Identifier(attributes["path_identifier"]);

    const char* default_direction = m_exit_type == LEVEL_EXIT_WARP ? "down" : "up";
    Set_Direction(Get_Direction_Id(attributes.fetch<std::string>("direction", default_direction)));
}

LevelExit::~LevelExit(void)
{
    if (m_activation_handle)
        *m_activation_handle = nullptr;
}

std::weak_ptr<LevelExit*> LevelExit::Get_Activation_Handle()
{
    if (!m_activation_handle)
        m_activation_handle = std::make_shared<LevelExit*>(this);
    return m_activation_handle;
}

void LevelExit::Init(void)
{
    m_sprite_array = ARRAY_ACTIVE;
    m_type = TYPE_LEVEL_EXIT;
    m_name = "Level Exit";
    m_massive_type = MASS_PASSIVE;
    m_editor_pos_z = 0.111f;
    m_camera_range = 1000;

    // size
    m_rect.m_w = 10;
    m_rect.m_h = 20;
    m_col_rect.m_w = m_rect.m_w;
    m_col_rect.m_h = m_rect.m_h;
    m_start_rect.m_w = m_rect.m_w;
    m_start_rect.m_h = m_rect.m_h;

    m_exit_type = LEVEL_EXIT_BEAM;
    m_exit_motion = CAMERA_MOVE_FLY;

    Set_Direction(DIR_UP);

    m_editor_color = red;
    m_editor_color.alpha = 128;

    mp_path_ident_box = NULL;
    mp_destination_level_box = NULL;
}

LevelExit* LevelExit::Create_Copy() const
{
    LevelExit* level_exit = new LevelExit(m_sprite_manager);
    level_exit->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    level_exit->Set_Type(m_exit_type);
    level_exit->Set_Camera_Motion(m_exit_motion);
    level_exit->Set_Path_Identifier(m_path_identifier);
    level_exit->Set_Direction(m_start_direction);
    level_exit->Set_Level(m_dest_level);
    level_exit->Set_Entry(m_dest_entry);
    level_exit->Set_Return_Level(m_return_level);
    level_exit->Set_Return_Entry(m_return_entry);
    return level_exit;
}

std::string LevelExit::Get_XML_Type_Name()
{
    return int_to_string(m_exit_type);
}

xmlpp::Element* LevelExit::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = MovingSprite::Save_To_XML_Node(p_element);

    // camera motion
    Add_Property(p_node, "camera_motion", m_exit_motion);

    // destination level
    if (!m_dest_level.empty())
        Add_Property(p_node, "level_name", m_dest_level);

    // destination entry name
    if (!m_dest_entry.empty())
        Add_Property(p_node, "entry", m_dest_entry);

    // return level name
    if (!m_return_level.empty())
        Add_Property(p_node, "return_level_name", m_return_level);

    // return entry
    if (!m_return_entry.empty())
        Add_Property(p_node, "return_entry", m_return_entry);

    // path identifier
    if (m_exit_motion == CAMERA_MOVE_ALONG_PATH || m_exit_motion == CAMERA_MOVE_ALONG_PATH_BACKWARDS) {
        if (!m_path_identifier.empty()) {
            Add_Property(p_node, "path_identifier", m_path_identifier);
        }
    }

    // exit name
    if (!m_exit_name.empty())
        Add_Property(p_node, "exit_name", m_exit_name);

    Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));

    return p_node;
}

void LevelExit::Set_Direction(const ObjectDirection dir, bool initial /* = true */)
{
    // already set
    if (m_direction == dir) {
        return;
    }

    MovingSprite::Set_Direction(dir, initial);
}

std::string LevelExit::Create_Name(void) const
{
    std::string name = m_name; // dup

    if (m_exit_type == LEVEL_EXIT_BEAM) {
        name += _(" Beam");
    }
    else if (m_exit_type == LEVEL_EXIT_TELEPORT) {
        name += _(" Teleport");
    }
    else if (m_exit_type == LEVEL_EXIT_WARP) {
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

void LevelExit::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // draw color rect
    pVideo->Draw_Rect(m_col_rect.m_x - pActive_Camera->m_x, m_col_rect.m_y - pActive_Camera->m_y, m_col_rect.m_w, m_col_rect.m_h, m_editor_pos_z, &m_editor_color);
}

void LevelExit::Play_Finish_Animation() const
{
    auto* image = pVideo->Get_Surface("game/finish/sigil.png");
    if (!image || game_exit || !pLevel_Player->m_active)
        return;

    constexpr float duration = 0.42f;
    const auto& player = pLevel_Player->m_col_rect;
    const float x = player.m_x + player.m_w * 0.5f;
    const float y = player.m_y;
    const sf::Clock clock;
    while (!game_exit) {
        const float elapsed = clock.getElapsedTime().asSeconds();
        if (elapsed >= duration)
            break;

        const float progress = elapsed / duration;
        const float rise = 24.0f * progress * (2.0f - progress);
        const float opacity = std::min(1.0f, std::min(progress * 7.0f, (1.0f - progress) * 4.0f));
        auto* seal = new SurfaceRequest();
        image->Blit_Data(seal);
        seal->m_pos_x = x - seal->m_w * 0.5f;
        seal->m_pos_y = y - seal->m_h - rise;
        seal->m_pos_z = pLevel_Player->m_pos_z + 0.023f;
        seal->m_color.alpha = static_cast<uint8_t>(255.0f * opacity);
        seal->m_no_camera = false;

        pAudio->Update();
        Draw_Game();
        pRenderer->Add(seal);
        pVideo->Render();
        sf::sleep(sf::milliseconds(8));
        pFramerate->Update();
    }
}

bool LevelExit::Can_Activate() const
{
    // A queued exit may be processed after another scene becomes active.
    return m_active && !m_auto_destroy && m_sprite_manager && Game_Mode == MODE_LEVEL &&
        pActive_Level && pActive_Level->m_sprite_manager == m_sprite_manager &&
        pLevel_Player && pLevel_Player->m_sprite_manager == m_sprite_manager;
}

void LevelExit::Activate(void)
{
    if (m_activation_in_progress || !Can_Activate())
        return;

    const auto activation = Get_Activation_Handle().lock();
    m_activation_in_progress = true;
    struct Reset_Activation_Flag {
        const std::shared_ptr<LevelExit*>& handle;
        ~Reset_Activation_Flag() {
            if (auto* exit = *handle)
                exit->m_activation_in_progress = false;
        }
    } reset{activation};
    const auto* source_level = pActive_Level;
    const auto* source_player = pLevel_Player;

    // Drop item (e.g., shell), as it can't be transported
    pLevel_Player->Release_Item();

    if (m_dest_level.empty() && m_dest_entry.empty() && pLevel_Player->m_return_stack.empty())
        Play_Finish_Animation();

    // warp player out
    if (m_exit_type == LEVEL_EXIT_WARP) {
        pAudio->Play_Sound("enter_pipe.ogg");

        pLevel_Player->Set_Moving_State(STA_FALL);
        pLevel_Player->Set_Image_Num(pLevel_Player->Get_Image() + pLevel_Player->m_direction);
        pLevel_Player->Stop_Ducking();
        pLevel_Player->Reset_On_Ground();
        pLevel_Player->Set_Warping(true); // Ensures we don’t get accidentally killed if below level X axis.

        // set position and image
        if (m_direction == DIR_UP || m_direction == DIR_DOWN) {
            pLevel_Player->Set_Pos_X(m_col_rect.m_x - pLevel_Player->m_col_pos.m_x + (m_col_rect.m_w * 0.5f) - (pLevel_Player->m_col_rect.m_w * 0.5f));
        }
        else if (m_direction == DIR_LEFT || m_direction == DIR_RIGHT) {
            pLevel_Player->Set_Pos_Y(m_col_rect.m_y - pLevel_Player->m_col_pos.m_y + (m_col_rect.m_h * 0.5f) - (pLevel_Player->m_col_rect.m_h * 0.5f));

            // set rotation
            if (m_direction == DIR_RIGHT) {
                pLevel_Player->Set_Rotation_Z(90.0f);
            }
            else if (m_direction == DIR_LEFT) {
                pLevel_Player->Set_Rotation_Z(270.0f);
            }
        }

        float player_posz = pLevel_Player->m_pos_z;
        // change position z to be behind massive for the animation
        pLevel_Player->m_pos_z = 0.0799f;

        // set the speed
        float speedx = 0.0f;
        float speedy = 0.0f;

        if (m_direction == DIR_DOWN) {
            speedy = 2.7f;
        }
        else if (m_direction == DIR_UP) {
            speedy = -2.7f;
        }
        else if (m_direction == DIR_RIGHT) {
            speedx = 2.7f;
        }
        else if (m_direction == DIR_LEFT) {
            speedx = -2.7f;
        }

        // size moved is the height
        float alex_size = pLevel_Player->m_col_rect.m_h;

        // move slowly in
        while (alex_size > 0.0f) {
            pLevel_Player->Move(speedx, speedy);

            // reduce size
            if (speedx > 0.0f) {
                alex_size -= speedx * pFramerate->m_speed_factor;
            }
            else if (speedx < 0.0f) {
                alex_size += speedx * pFramerate->m_speed_factor;
            }
            else if (speedy > 0.0f) {
                alex_size -= speedy * pFramerate->m_speed_factor;
            }
            else if (speedy < 0.0f) {
                alex_size += speedy * pFramerate->m_speed_factor;
            }
            else {
                break;
            }

            // update audio
            pAudio->Update();
            // draw
            Draw_Game();

            pVideo->Render();
            pFramerate->Update();
        }

        // set position z back
        pLevel_Player->m_pos_z = player_posz;
        // set invisible
        pLevel_Player->Set_Active(false);

        if (m_direction == DIR_RIGHT || m_direction == DIR_LEFT) {
            pLevel_Player->Set_Rotation_Z(0);
        }

        pLevel_Player->Set_Warping(false);
    }

    auto* animations = m_sprite_manager ? m_sprite_manager->Get_Animation_Manager() : nullptr;
    if (m_exit_type == LEVEL_EXIT_TELEPORT && animations) {
        auto burst = std::make_unique<ParticleEmitter>(m_sprite_manager);
        burst->Set_Image(pVideo->Get_Surface("animation/particles/star_2.png"));
        burst->Set_Emitter_Rect(pLevel_Player->m_col_rect);
        burst->Set_Quota(16);
        burst->Set_Pos_Z(pLevel_Player->m_pos_z);
        burst->Set_Speed(4.0f, 3.0f);
        burst->Set_Scale(0.35f, 0.15f);
        burst->Set_Time_to_Live(0.30f, 0.10f);
        burst->Set_Fading_Size(true);
        burst->Emit();
        animations->Add(burst.get());
        // The scene owns the emitter while the transition advances its particles.
        auto* transition_burst = burst.release();

        const bool was_active = pLevel_Player->m_active;
        pLevel_Player->Set_Active(false);
        const sf::Clock transition;
        while (!game_exit && transition.getElapsedTime() < sf::milliseconds(140)) {
            transition_burst->Update_Particles();
            pAudio->Update();
            Draw_Game();
            pVideo->Render();
            sf::sleep(sf::milliseconds(8));
            pFramerate->Update();
        }
        pLevel_Player->Set_Active(was_active);
    }

    pLevel_Player->Clear_Collisions();

    // Fire exit event
    Scripting::ExitEvent evt;
    evt.Fire(*this);
    if (!*activation || pActive_Level != source_level || pLevel_Player != source_player || !Can_Activate())
        return;

    // exit level
    if (m_dest_level.empty() && m_dest_entry.empty()) {
        // If there is no destionation, we ignore any return level/entry and do no push it onto the stack
        std::string return_level, return_entry;

        if (pLevel_Player->Pop_Return(return_level, return_entry)) {
            pLevel_Manager->Goto_Sub_Level(return_level, return_entry, m_exit_motion, m_path_identifier);
        }
        else {
            pLevel_Manager->Finish_Level(true, m_exit_name);
        }
    }
    // enter entry
    else {
        // Push return level/entry if any
        if (!m_return_level.empty() || !m_return_entry.empty()) {
            if (m_return_level.empty()) {
                // If user does not specify level, we need to push this level onto the stack
                // so when the exit is encountered in possbile another level, it will know
                // which level to return to.
                pLevel_Player->Push_Return(pActive_Level->Get_Level_Name(), m_return_entry);
            }
            else {
                pLevel_Player->Push_Return(m_return_level, m_return_entry);
            }
        }

        pLevel_Manager->Goto_Sub_Level(m_dest_level, m_dest_entry, m_exit_motion, m_path_identifier);
    }
}

void LevelExit::Set_Type(LevelExitType exit_type)
{
    m_exit_type = exit_type;
}

void LevelExit::Set_Camera_Motion(CameraMovement camera_motion)
{
    m_exit_motion = camera_motion;
}

/**
 * Reset the level's editor color according to its current properties.
 */
void LevelExit::Refresh_Color(void)
{
    if (m_dest_level.empty() && m_dest_entry.empty()) // Level finish
        m_editor_color = yellow;
    else if (!m_dest_level.empty() && !m_dest_entry.empty()) // Entry in sublevel
        m_editor_color = lila;
    else if (m_dest_level.empty() && !m_dest_entry.empty()) // Entry in current level
        m_editor_color = red;
    else if (!m_dest_level.empty() && m_dest_entry.empty()) // Default start pos in sublevel
        m_editor_color = lila;
    else // Not possible
        std::cerr << "Warning: Ignoring invalid level exit state in color determination" << std::endl;

    m_editor_color.alpha = 128;
}

void LevelExit::Set_Level(std::string filename)
{
    if (filename.empty() && m_dest_entry.empty()) {
        m_dest_level.clear();
        Refresh_Color();
        return;
    }

    m_dest_level = filename;
    Refresh_Color();
}

std::string LevelExit::Get_Level() const
{
    return m_dest_level;
}

fs::path LevelExit::Get_Level_Path()
{
    return pLevel_Manager->Get_Path(m_dest_level);
}

void LevelExit::Set_Entry(const std::string& entry_name)
{
    // Set new name
    m_dest_entry = entry_name;

    Refresh_Color();
}

void LevelExit::Set_Return_Level(const std::string& level)
{
    m_return_level = level;
}

void LevelExit::Set_Return_Entry(const std::string& entry)
{
    m_return_entry = entry;
}

void LevelExit::Set_Exit_Name(const std::string& name)
{
    m_exit_name = name;
}

void LevelExit::Set_Path_Identifier(const std::string& identifier)
{
    m_path_identifier = identifier;
}

void LevelExit::Update_Local_Path_Reference(const std::string& level, const std::string& previous,
                                           const std::string& identifier)
{
    // Camera paths are only used when the transition stays in this level.
    if ((m_dest_level.empty() || m_dest_level == level) && m_path_identifier == previous)
        Set_Path_Identifier(identifier);
}

bool LevelExit::Is_Draw_Valid(void)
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

void LevelExit::Editor_Activate(void)
{
    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    auto* type = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "level_exit_type"));
    type->setReadOnly(true);
    type->addItem(new CEGUI::ListboxTextItem(UTF8_("Beam"), LEVEL_EXIT_BEAM));
    type->addItem(new CEGUI::ListboxTextItem(UTF8_("Warp"), LEVEL_EXIT_WARP));
    type->addItem(new CEGUI::ListboxTextItem(UTF8_("Teleport"), LEVEL_EXIT_TELEPORT));
    if (m_exit_type == LEVEL_EXIT_TELEPORT)
        type->setText(UTF8_("Teleport"));
    else
        type->setText(m_exit_type == LEVEL_EXIT_WARP ? UTF8_("Warp") : UTF8_("Beam"));
    type->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&LevelExit::Editor_Type_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Type"), UTF8_("Whether the exit animates the player entering it"), type);

    auto* direction = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "level_exit_direction"));
    direction->setReadOnly(true);
    direction->addItem(new CEGUI::ListboxTextItem("up"));
    direction->addItem(new CEGUI::ListboxTextItem("down"));
    direction->addItem(new CEGUI::ListboxTextItem("right"));
    direction->addItem(new CEGUI::ListboxTextItem("left"));
    direction->setText(Get_Direction_Name(m_start_direction));
    direction->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&LevelExit::Editor_Direction_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Direction to press to use the exit"), direction);

    // motion
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "CAMERA_MOVEotion"));

    combobox->addItem(new CEGUI::ListboxTextItem("fly"));
    combobox->addItem(new CEGUI::ListboxTextItem("blink"));
    combobox->addItem(new CEGUI::ListboxTextItem("path"));
    combobox->addItem(new CEGUI::ListboxTextItem("path backwards"));

    if (m_exit_motion == CAMERA_MOVE_FLY) {
        combobox->setText("fly");
    }
    else if (m_exit_motion == CAMERA_MOVE_BLINK) {
        combobox->setText("blink");
    }
    else if (m_exit_motion == CAMERA_MOVE_ALONG_PATH_BACKWARDS) {
        combobox->setText("path backwards");
    }
    else {
        combobox->setText("path");
    }

    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&LevelExit::Editor_Motion_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Motion"), UTF8_("Camera Motion"), combobox);

    // destination level
    mp_destination_level_box = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "level_exit_destination_level"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Destination Level"), UTF8_("Name of the level that should be entered. If empty uses the current level."), mp_destination_level_box);

    mp_destination_level_box->setText(Get_Level());
    mp_destination_level_box->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&LevelExit::Editor_Destination_Level_Text_Changed, this));

    // destination entry
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "level_exit_destination_entry"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Destination Entry"), UTF8_("Name of the Entry in the destination level. If empty the entry point is the player start position."), editbox);

    editbox->setText(m_dest_entry.c_str());
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&LevelExit::Editor_Destination_Entry_Text_Changed, this));

    // return level
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "level_exit_return_level"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Return Level"), UTF8_("Name of the level that should be pushed onto return stack."), editbox);

    editbox->setText(m_return_level);
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&LevelExit::Editor_Return_Level_Text_Changed, this));

    // return entry
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "level_exit_return_entry"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Return Entry"), UTF8_("Name of the Entry in the return level."), editbox);

    editbox->setText(m_return_entry.c_str());
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&LevelExit::Editor_Return_Entry_Text_Changed, this));

    // exit name (for overworld path determination)
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "level_exit_name"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Exit Name"), UTF8_("Name of the Exit (use this in the overworld editor to set the path selected by this exit)."), editbox);

    editbox->setText(m_exit_name.c_str());
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&LevelExit::Editor_Exit_Name_Text_Changed, this));

    // path identifier
    mp_path_ident_box = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "level_exit_path_identifier"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Path Identifier"), UTF8_("Name of the Path to use for the camera movement."), mp_path_ident_box);

    mp_path_ident_box->setText(reinterpret_cast<const CEGUI::utf8*>(m_path_identifier.c_str()));
    mp_path_ident_box->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&LevelExit::Editor_Path_Identifier_Text_Changed, this));

    // init
    Editor_Init();
}

void LevelExit::Editor_Deactivate(void)
{
    MovingSprite::Editor_Deactivate();

    // Clear pointers for sake of sane debugging
    mp_path_ident_box        = NULL;
    mp_destination_level_box = NULL;
}


void LevelExit::Editor_State_Update(void)
{
    if (m_exit_motion == CAMERA_MOVE_ALONG_PATH || m_exit_motion == CAMERA_MOVE_ALONG_PATH_BACKWARDS) {
        mp_path_ident_box->setEnabled(true);
        mp_destination_level_box->setEnabled(false);
    }
    else if (m_exit_motion == CAMERA_MOVE_FLY) {
        mp_path_ident_box->setEnabled(false);
        mp_destination_level_box->setEnabled(false);
    }
    else {
        mp_path_ident_box->setEnabled(false);
        mp_destination_level_box->setEnabled(true);
    }
}

bool LevelExit::Editor_Type_Select(const CEGUI::EventArgs& event)
{
    const auto& args = static_cast<const CEGUI::WindowEventArgs&>(event);
    auto* item = static_cast<CEGUI::Combobox*>(args.window)->getSelectedItem();
    Set_Type(static_cast<LevelExitType>(item->getID()));
    return true;
}

bool LevelExit::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    Set_Direction(Get_Direction_Id(item->getText().c_str()));

    return true;
}

bool LevelExit::Editor_Motion_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();
    std::string str_text = item->getText().c_str();

    if (str_text.compare("fly") == 0) {
        Set_Camera_Motion(CAMERA_MOVE_FLY);
    }
    else if (str_text.compare("blink") == 0) {
        Set_Camera_Motion(CAMERA_MOVE_BLINK);
    }
    else if (str_text.compare("path backwards") == 0) {
        Set_Camera_Motion(CAMERA_MOVE_ALONG_PATH_BACKWARDS);
    }
    else {
        Set_Camera_Motion(CAMERA_MOVE_ALONG_PATH);
    }

    Editor_State_Update();

    return true;
}

bool LevelExit::Editor_Destination_Level_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Level(str_text);

    return true;
}

bool LevelExit::Editor_Destination_Entry_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Entry(str_text);

    return true;
}

bool LevelExit::Editor_Return_Level_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Return_Level(str_text);

    return true;
}

bool LevelExit::Editor_Return_Entry_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Return_Entry(str_text);

    return true;
}

bool LevelExit::Editor_Exit_Name_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Exit_Name(str_text);

    return true;
}

bool LevelExit::Editor_Path_Identifier_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Path_Identifier(str_text);

    return true;
}

void LevelExit::Set_Massive_Type(MassiveType type)
{
    // Ignore to prevent "m" toggling in level editor
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
void LevelExit::Upgrade_Camera_Motion(XmlAttributes& attributes, int engine_version)
{
    // If V1.9.x and lower: change "motion" to "camera_motion"
    if (engine_version < 36 && attributes.exists("motion")) {
        const auto motion = SaveLevelObject::Read_Int(attributes, "motion");
        if (motion && *motion >= CAMERA_MOVE_NONE - 1 && *motion <= CAMERA_MOVE_ALONG_PATH_BACKWARDS - 1)
            attributes["camera_motion"] = int_to_string(*motion + 1);
        attributes.erase("motion");
    }
}

namespace {

std::vector<Sprite*> Create_Level_Exits_From_XML(XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // If V1.9 and lower: Move Y coordinate bottom to 0
    attributes.Upgrade_Level_Y_Property(engine_version);

    LevelExit::Upgrade_Camera_Motion(attributes, engine_version);

    result.push_back(new LevelExit(attributes, p_sprite_manager));
    return result;
}

const bool registered_levelexit = Register_Level_Object("levelexit", "", Create_Level_Exits_From_XML);

} // namespace
} // namespace TSC
