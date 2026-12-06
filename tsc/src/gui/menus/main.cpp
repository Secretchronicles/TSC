/***************************************************************************
 * main.cpp
 *
 * Copyright © 2004 - 2011 Florian Richter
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

#include "../../core/global_basic.hpp"
#include "../../gui/menu_data.hpp"
#include "../../level/level.hpp"
#include "../../level/level_manager.hpp"
#include "../generic.hpp"
#include "../../core/game_core.hpp"
#include "../../core/framerate.hpp"
#include "../../core/i18n.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** *** cMenu_Main *** *** *** *** *** *** *** *** *** */

cMenu_Main::cMenu_Main(void)
    : cMenu_Base()
{
    mp_start_active     = NULL;
    mp_start_inactive   = NULL;
    mp_options_active   = NULL;
    mp_options_inactive = NULL;
    mp_load_active      = NULL;
    mp_load_inactive    = NULL;
    mp_save_active      = NULL;
    mp_save_inactive    = NULL;
    //mp_quit_active      = NULL;
    mp_quit_inactive    = NULL;

    mp_current_inactive_item = NULL;
    mp_current_active_item   = NULL;

    mp_credits_item = CEGUI::WindowManager::getSingleton().createWindow("TSCLook256/StaticText");
    mp_credits_item->subscribeEvent(CEGUI::Window::EventMouseClick, CEGUI::Event::Subscriber(&cMenu_Main::credits_item_clicked, this));
    mp_credits_item->subscribeEvent(CEGUI::Window::EventMouseEntersArea, CEGUI::Event::Subscriber(&cMenu_Main::credits_item_entered, this));

    m_start_index   = -1;
    m_options_index = -1;
    m_load_index    = -1;
    m_save_index    = -1;
    m_quit_index    = -1;
    m_credits_index = -1;

    m_active_item = 0;
    m_scaling_up = true;
}

cMenu_Main::~cMenu_Main(void)
{
    delete mp_start_active;
    delete mp_start_inactive;
    delete mp_options_active;
    delete mp_options_inactive;
    delete mp_load_active;
    delete mp_load_inactive;
    delete mp_save_active;
    delete mp_save_inactive;
    //delete mp_quit_active;
    delete mp_quit_inactive;

    CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->removeChild(mp_credits_item);
    CEGUI::WindowManager::getSingleton().destroyWindow(mp_credits_item);
}

void cMenu_Main::Init(void)
{
    cMenu_Base::Init();

    m_layout_file = "menu/main.layout";

    // Start
    mp_start_active   = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    mp_start_inactive = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    mp_start_active   ->Set_Image(pVideo->Get_Surface("menu/items/start.png"), true);
    mp_start_inactive ->Set_Image(pVideo->Get_Surface("menu/start.png"), true);

    mp_start_inactive->Set_Pos(game_res_w * 0.5f - (mp_start_inactive->m_col_rect.m_w * 0.5f),
                               m_menu_pos_y);
    mp_start_active->Set_Pos(mp_start_inactive->m_pos_x - mp_start_active->m_col_rect.m_w - 16,
                             mp_start_inactive->m_pos_y);

    m_start_index = pMenuCore
        ->m_handler
        ->Add_Menu_Item(sf::FloatRect(sf::Vector2f(mp_start_inactive->m_pos_x,
                                                  mp_start_inactive->m_pos_y),
                                      sf::Vector2f(mp_start_inactive->m_col_rect.m_w,
                                                  mp_start_inactive->m_col_rect.m_h)), NULL);

    // Options
    m_menu_pos_y += 60;
    mp_options_active   = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    mp_options_inactive = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    mp_options_active   ->Set_Image(pVideo->Get_Surface("menu/items/options.png"), true);
    mp_options_inactive ->Set_Image(pVideo->Get_Surface("menu/options.png"), true);

    mp_options_inactive->Set_Pos(game_res_w * 0.5f - (mp_options_inactive->m_col_rect.m_w * 0.5f),
                                 m_menu_pos_y);
    mp_options_active->Set_Pos(mp_options_inactive->m_pos_x + mp_options_inactive->m_col_rect.m_w + 16,
                               m_menu_pos_y);

    m_options_index = pMenuCore
        ->m_handler
        ->Add_Menu_Item(sf::FloatRect(sf::Vector2f(mp_options_inactive->m_pos_x,
                                                  mp_options_inactive->m_pos_y),
                                      sf::Vector2f(mp_options_inactive->m_col_rect.m_w,
                                                  mp_options_inactive->m_col_rect.m_h)), NULL);

    // Load
    m_menu_pos_y += 60;
    mp_load_active   = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    mp_load_inactive = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    mp_load_active   ->Set_Image(pVideo->Get_Surface("menu/items/load.png"), true);
    mp_load_inactive ->Set_Image(pVideo->Get_Surface("menu/load.png"), true);

    mp_load_inactive->Set_Pos(game_res_w * 0.5f - (mp_load_inactive->m_col_rect.m_w * 0.5f),
                              m_menu_pos_y);
    mp_load_active->Set_Pos(mp_load_inactive->m_pos_x - mp_load_active->m_col_rect.m_w - 16,
                            m_menu_pos_y);

    m_load_index = pMenuCore
        ->m_handler
        ->Add_Menu_Item(sf::FloatRect(sf::Vector2f(mp_load_inactive->m_pos_x,
                                                  mp_load_inactive->m_pos_y),
                                      sf::Vector2f(mp_load_inactive->m_col_rect.m_w,
                                                  mp_load_inactive->m_col_rect.m_h)), NULL);

    // Save
    m_menu_pos_y += 60;
    mp_save_active   = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    mp_save_inactive = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    mp_save_active   ->Set_Image(pVideo->Get_Surface("menu/items/save.png"), true);
    mp_save_inactive ->Set_Image(pVideo->Get_Surface("menu/save.png"), true);

    mp_save_inactive->Set_Pos(game_res_w * 0.5f - (mp_save_inactive->m_col_rect.m_w * 0.5f),
                              m_menu_pos_y);
    mp_save_active->Set_Pos(mp_save_inactive->m_pos_x + mp_save_inactive->m_col_rect.m_w + 16,
                            m_menu_pos_y);

    m_save_index = pMenuCore
        ->m_handler
        ->Add_Menu_Item(sf::FloatRect(sf::Vector2f(mp_save_inactive->m_pos_x,
                                                  mp_save_inactive->m_pos_y),
                                      sf::Vector2f(mp_save_inactive->m_col_rect.m_w,
                                                  mp_save_inactive->m_col_rect.m_h)), NULL);

    // Quit
    m_menu_pos_y += 60;
    //mp_quit_active   = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    mp_quit_inactive = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    //mp_quit_active   ->Set_Image(pVideo->Get_Surface("menu/items/quit.png"), 1);
    mp_quit_inactive ->Set_Image(pVideo->Get_Surface("menu/quit.png"), true);

    mp_quit_inactive->Set_Pos(game_res_w * 0.5f - (mp_quit_inactive->m_col_rect.m_w * 0.5f),
                              m_menu_pos_y);
    //mp_quit_active->Set_Pos(mp_quit_inactive->m_pos_x - mp_quit_active->m_col_rect.m_w - 16,
    //                        m_menu_pos_y);

    m_quit_index = pMenuCore
        ->m_handler
        ->Add_Menu_Item(sf::FloatRect(sf::Vector2f(mp_quit_inactive->m_pos_x,
                                                  mp_quit_inactive->m_pos_y),
                                      sf::Vector2f(mp_quit_inactive->m_col_rect.m_w,
                                                  mp_quit_inactive->m_col_rect.m_h)), NULL);

    // Only show the credit menu entry and the SFML logo on the title
    // screen, not in the in-game menu.
    if (m_exit_to_gamemode == MODE_NOTHING) {
        mp_credits_item->setText(UTF8_("Credits"));
        mp_credits_item->setProperty("TextColours", "tl:FFFFFF00 tr:FFFFFF00 bl:FFFFFF00 br:FFFFFF00");
        mp_credits_item->setProperty("FrameEnabled", "False");
        mp_credits_item->setProperty("BackgroundEnabled", "False");
        mp_credits_item->setPosition(CEGUI::UVector2(CEGUI::UDim(0.44, 0), CEGUI::UDim(0.95, 0)));
        mp_credits_item->setSize(CEGUI::USize(CEGUI::UDim(0.12, 0), CEGUI::UDim(0.05, 0)));
        CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->addChild(mp_credits_item);

        // Only to make the menu handler code happy. CEGUI does its own coordinate mapping
        // for mouse clicks.
        m_credits_index = pMenuCore->m_handler->Add_Menu_Item(sf::FloatRect(sf::Vector2f(0, 0), sf::Vector2f(0, 0)), NULL);

        // SFML logo
        cHudSprite* hud_sprite = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
        hud_sprite->Set_Image(pVideo->Get_Surface("menu/logo_sfml.png"));
        hud_sprite->Set_Pos(static_cast<float>(game_res_w) * 0.04f, static_cast<float>(game_res_h) * 0.935f);
        m_draw_list.push_back(hud_sprite);
    }

    Init_GUI();
}

void cMenu_Main::Init_GUI(void)
{
    cMenu_Base::Init_GUI();

    CEGUI::Window* text_version = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->getChild("menu_main/text_version");

#ifdef TSC_VERSION_POSTFIX
    text_version->setProperty("Text", int_to_string(TSC_VERSION_MAJOR) + "." + int_to_string(TSC_VERSION_MINOR) + "." + int_to_string(TSC_VERSION_PATCH) + "-" + TSC_VERSION_POSTFIX);
    text_version->setProperty("TextColours", "tl:FFFF0000 tr:FFFF0000 bl:FFFF0000 br:FFFF0000");
#else
    text_version->setProperty("Text", int_to_string(TSC_VERSION_MAJOR) + "." + int_to_string(TSC_VERSION_MINOR) + "." + int_to_string(TSC_VERSION_PATCH));
#endif

    // if in a level/world
    if (m_exit_to_gamemode != MODE_NOTHING) {
        CEGUI::Window* text_website = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->getChild("menu_main/text_website");
        text_website->hide();
    }

    if (m_exit_to_gamemode == MODE_LEVEL && pActive_Level->Is_Loaded()) {
        m_leave_level_index = pMenuCore->m_handler->Add_Menu_Item(sf::FloatRect(), nullptr);
        mp_leave_level = m_gui_window->getChild("leave_level");
        mp_leave_level->setText(UTF8_("Leave level"));
        mp_leave_level->setAlpha(0.75f);
        mp_leave_level->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&cMenu_Main::leave_level_clicked, this));
        mp_leave_level->subscribeEvent(CEGUI::Window::EventMouseEntersArea, CEGUI::Event::Subscriber(&cMenu_Main::leave_level_entered, this));
        mp_leave_level->show();
    }
}

void cMenu_Main::Exit(void)
{
    if (m_exit_to_gamemode == MODE_LEVEL) {
        Game_Action = GA_ENTER_LEVEL;
        Game_Action_Data_Middle.add("unload_menu", "1");
    }
    else if (m_exit_to_gamemode == MODE_OVERWORLD) {
        Game_Action = GA_ENTER_WORLD;
        Game_Action_Data_Middle.add("unload_menu", "1");
    }
}

void cMenu_Main::Selected_Item_Changed(int new_active_item)
{
    cMenu_Base::Selected_Item_Changed(new_active_item);
    if (mp_leave_level) {
        mp_leave_level->setAlpha(new_active_item == m_leave_level_index ? 1.0f : 0.75f);
    }
    mp_credits_item->setProperty("TextColours", "tl:FFFFFF00 tr:FFFFFF00 bl:FFFFFF00 br:FFFFFF00");

    if (mp_current_inactive_item) {
        mp_current_inactive_item->Set_Scale(1);
        mp_current_inactive_item->Set_Color_Combine(0, 0, 0, 0);
    }

    mp_current_active_item   = NULL;
    mp_current_inactive_item = NULL;

    if (new_active_item < 0)
        return;

    switch(new_active_item) {
    case 0:
        mp_current_active_item   = mp_start_active;
        mp_current_inactive_item = mp_start_inactive;
        break;
    case 1:
        mp_current_active_item   = mp_options_active;
        mp_current_inactive_item = mp_options_inactive;
        break;
    case 2:
        mp_current_active_item   = mp_load_active;
        mp_current_inactive_item = mp_load_inactive;
        break;
    case 3:
        mp_current_active_item   = mp_save_active;
        mp_current_inactive_item = mp_save_inactive;
        break;
    case 4:
        // TODO: No quit active icon yet
        mp_current_active_item   = NULL; //mp_quit_active;
        mp_current_inactive_item = mp_quit_inactive;
        break;
    case 5:
        // credits item has no icon
        mp_current_active_item   = NULL;
        mp_current_inactive_item = NULL;
        break;
    default:
        // ignore
        mp_current_active_item   = NULL;
        mp_current_inactive_item = NULL;
        break;
    }
}

// Translate the CEGUI event into something the menu handler understands
// by imitating the results of a mouse input event on the menu handler.
bool cMenu_Main::credits_item_clicked(const CEGUI::EventArgs& event)
{
    pMenuCore->m_handler->Set_Active(m_credits_index);
    Item_Activated(m_credits_index);
    return true;
}

// Similar for mouse enter.
bool cMenu_Main::credits_item_entered(const CEGUI::EventArgs& event)
{
    pMenuCore->m_handler->Set_Active(m_credits_index);
    return true;
}

bool cMenu_Main::leave_level_clicked(const CEGUI::EventArgs& event)
{
    pMenuCore->m_handler->Set_Active(m_leave_level_index);
    Item_Activated(m_leave_level_index);
    return true;
}

bool cMenu_Main::leave_level_entered(const CEGUI::EventArgs& event)
{
    pMenuCore->m_handler->Set_Active(m_leave_level_index);
    return true;
}

void cMenu_Main::Update(void)
{
    cMenu_Base::Update();

    if (!m_action) {
        return;
    }

    m_action = false;

    if (m_leave_level_index >= 0 && pMenuCore->m_handler->m_active == m_leave_level_index) {
        if (Box_Question(_("Leave this level and abandon the current attempt?"))) {
            pLevel_Manager->Abandon_Level();
        }
        return;
    }

    // Start
    if (pMenuCore->m_handler->m_active == 0) {
        Game_Action = GA_ENTER_MENU;
        Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_START));
    }
    // Options
    else if (pMenuCore->m_handler->m_active == 1) {
        Game_Action = GA_ENTER_MENU;
        Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_OPTIONS));
    }
    // Load
    else if (pMenuCore->m_handler->m_active == 2) {
        Game_Action = GA_ENTER_MENU;
        Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_LOAD));
    }
    // Save
    else if (pMenuCore->m_handler->m_active == 3) {
        Game_Action = GA_ENTER_MENU;
        Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_SAVE));
    }
    // Quit
    else if (pMenuCore->m_handler->m_active == 4) {
        game_exit = true;
    }
    // Credits
    else if (pMenuCore->m_handler->m_active == 5) {
        Game_Action = GA_ENTER_MENU;
        Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_CREDITS));
        Game_Action_Data_Start.add("music_fadeout", "500");
    }

    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }
}

void cMenu_Main::Draw(void)
{
    cMenu_Base::Draw();

    // Make the current item's text scale up and down and colour it
    // depending on its scale so it is recognised by the user.
    if (mp_current_inactive_item) {
        if (m_scaling_up)
            mp_current_inactive_item->Add_Scale(1.2f / mp_current_inactive_item->m_col_rect.m_w * pFramerate->m_speed_factor);
        else
            mp_current_inactive_item->Add_Scale(-(1.2f / mp_current_inactive_item->m_col_rect.m_w) * pFramerate->m_speed_factor);

        // Scale limits
        if (mp_current_inactive_item->m_scale_x > 1.1f)
            m_scaling_up = false;
        else if (mp_current_inactive_item->m_scale_x < 1.0f)
            m_scaling_up = true;

        // Colourisation
        float strength = mp_current_inactive_item->m_col_rect.m_w * (mp_current_inactive_item->m_scale_x - 1);
        mp_current_inactive_item->Set_Color_Combine(strength / 40, strength / 40, 0, GL_ADD);
    }

    if (pMenuCore->m_handler->m_active == m_credits_index)
        mp_credits_item->setProperty("TextColours", "tl:FFFF0000 tr:FFFF0000 bl:FFFF0000 br:FFFF0000");

    mp_start_inactive->Draw();
    mp_options_inactive->Draw();
    mp_load_inactive->Draw();
    mp_save_inactive->Draw();
    mp_quit_inactive->Draw();

    if (mp_current_active_item) {
        mp_current_active_item->Draw();
    }

    Draw_End();
}

} // namespace TSC
