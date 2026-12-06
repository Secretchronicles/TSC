/***************************************************************************
 * savegames.cpp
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
#include "../../core/errors.hpp"
#include "../../audio/audio.hpp"
#include "../../core/game_core.hpp"
#include "../../gui/generic.hpp"
#include "../../overworld/overworld.hpp"
#include "../../user/preferences.hpp"
#include "../../core/framerate.hpp"
#include "../../user/savegame/savegame.hpp"
#include "../../level/level.hpp"
#include "../../input/keyboard.hpp"
#include "../../core/i18n.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** *** cMenu_Savegames *** *** *** *** *** *** *** *** *** */

cMenu_Savegames::cMenu_Savegames(bool type)
    : cMenu_Base()
{
    m_type_save = type;
    m_menu_pos_y = 200.0f;
}

cMenu_Savegames::~cMenu_Savegames(void)
{
    //
}

void cMenu_Savegames::Init(void)
{
    cMenu_Base::Init();

    m_layout_file = "menu/savegame.layout";

    if (m_type_save) {
        cHudSprite* hud_sprite = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
        hud_sprite->Set_Image(pVideo->Get_Surface("menu/save.png"));
        hud_sprite->Set_Pos(game_res_w * 0.2f, game_res_h * 0.15f);
        m_draw_list.push_back(hud_sprite);
        hud_sprite = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
        hud_sprite->Set_Image(pVideo->Get_Surface("menu/items/save.png"));
        hud_sprite->Set_Pos(game_res_w * 0.07f, game_res_h * 0.24f);
        m_draw_list.push_back(hud_sprite);
    }
    else {
        cHudSprite* hud_sprite = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
        hud_sprite->Set_Image(pVideo->Get_Surface("menu/load.png"));
        hud_sprite->Set_Pos(game_res_w * 0.2f, game_res_h * 0.15f);
        m_draw_list.push_back(hud_sprite);
        hud_sprite = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
        hud_sprite->Set_Image(pVideo->Get_Surface("menu/items/load.png"));
        hud_sprite->Set_Pos(game_res_w * 0.07f, game_res_h * 0.24f);
        m_draw_list.push_back(hud_sprite);
    }

    Init_GUI();
}

void cMenu_Savegames::Init_GUI(void)
{
    cMenu_Base::Init_GUI();

    CEGUI::Window* p_tab             = static_cast<CEGUI::Listbox*>(m_gui_window->getChild("savegame_tabcontrol/tab_savegame"));
    CEGUI::Window* p_caption         = p_tab->getChild("caption_text");
    CEGUI::PushButton* p_ok_button   = static_cast<CEGUI::PushButton*>(p_tab->getChild("ok_button"));
    CEGUI::PushButton* p_back_button = static_cast<CEGUI::PushButton*>(p_tab->getChild("back_button"));
    CEGUI::Listbox* p_listbox        = static_cast<CEGUI::Listbox*>(p_tab->getChild("savegame_listbox"));

    m_gui_window->subscribeEvent(CEGUI::Window::EventKeyDown, CEGUI::Event::Subscriber(&cMenu_Savegames::TabControl_Keydown, this));

    if (m_type_save) {
        p_tab->setText(UTF8_("Save"));
        p_caption->setText(UTF8_("Save the game"));
        p_ok_button->setText(UTF8_("Save"));

        p_ok_button->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&cMenu_Savegames::Button_Save_Clicked, this));
    }
    else {
        p_tab->setText(UTF8_("Load"));
        p_caption->setText(UTF8_("Load a saved game"));
        p_ok_button->setText(UTF8_("Load"));

        p_ok_button->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&cMenu_Savegames::Button_Load_Clicked, this));
    }

    p_back_button->setText(UTF8_("Back"));
    p_back_button->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&cMenu_Savegames::Button_Back_Clicked, this));

    // Give input focus to the listbox so keyboard navigation works.
    p_listbox->subscribeEvent(CEGUI::Window::EventKeyDown, CEGUI::Event::Subscriber(&Listbox_Keydown));
    p_listbox->activate();

    Update_Saved_Games_Text();
}

void cMenu_Savegames::Exit(void)
{
    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_MAIN));
    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }
}

bool cMenu_Savegames::Button_Load_Clicked(const CEGUI::EventArgs& event)
{
    CEGUI::Listbox* p_listbox = static_cast<CEGUI::Listbox*>(m_gui_window->getChild("savegame_tabcontrol/tab_savegame/savegame_listbox"));
    CEGUI::ListboxItem* p_item = p_listbox->getFirstSelectedItem();
    int slot = p_listbox->getItemIndex(p_item) + 1;

    cSave* p_savegame = NULL;
    try {
        p_savegame = pSavegame->Load(slot);
    }
        catch(xmlpp::parse_error& err) {
        pAudio->Play_Sound("error.ogg");
        std::cerr << "Error: Failed to load savegame '" << slot << "' (parsing error). xmlpp parsing exception: " << err.what() << std::endl;
        return true;
    }
    catch(InvalidSavegameError& err) {
        pAudio->Play_Sound("error.ogg");
        std::cerr << "Error: Failed to load savegame '" << slot << "' (invalid savegame). TSC exception: " << err.what() << std::endl;
        return true;
    }
    catch(InvalidLevelError& err) {
        pAudio->Play_Sound("error.ogg");
        std::cerr << "Error: Failed to load savegame '" << slot << "' (invalid level). TSC exception: " << err.what() << std::endl;
        return true;
    }

    // reset before actually loading the level to keep the level in the manager
    pLevel_Player->Reset_Save();

    pAudio->Play_Sound("savegame_load.ogg");
    std::string level_name = p_savegame->Get_Active_Level();
    delete p_savegame;
    p_savegame = NULL;

    if (!level_name.empty()) {
        Game_Action = GA_ENTER_LEVEL;
        cLevel* level = pLevel_Manager->Load(level_name);
        // only fade-out music if different
        if (pActive_Level->Get_Music_Filename().compare(level->Get_Music_Filename()) != 0) {
            Game_Action_Data_Start.add("music_fadeout", "1000");
        }
    }
    else {
        Game_Action = GA_ENTER_WORLD;
        Game_Action_Data_Start.add("music_fadeout", "1000");
    }

    Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_BLACK));
    Game_Action_Data_Start.add("screen_fadeout_speed", "3");
    Game_Action_Data_Middle.add("unload_menu", "1");
    Game_Action_Data_Middle.add("load_savegame", int_to_string(slot));
    Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_BLACK));
    Game_Action_Data_End.add("screen_fadein_speed", "3");

    return true;
}

bool cMenu_Savegames::Button_Save_Clicked(const CEGUI::EventArgs& event)
{
    // not valid (most likely title screen)
    if (pOverworld_Player->m_current_waypoint < 0 && !pActive_Level->Is_Loaded()) {
        return true;
    }

    CEGUI::Window* p_tab = m_gui_window->getChild("savegame_tabcontrol");
    CEGUI::Listbox* p_listbox = static_cast<CEGUI::Listbox*>(m_gui_window->getChild("savegame_tabcontrol/tab_savegame/savegame_listbox"));
    CEGUI::ListboxItem* p_item = p_listbox->getFirstSelectedItem();
    int slot = p_listbox->getItemIndex(p_item) + 1;

    // Ask the user for the savegame description while preventing him
    // from interacting with the save menu again (would cause severe
    // confusion).
    p_tab->disable();
    std::string description = Set_Save_Description(slot);
    p_tab->enable();

    pFramerate->Reset();

    if (description.compare("Not enough Points") == 0) { // String comparison intentional, see body of Set_Save_Description()
        Game_Action = GA_ENTER_MENU;
        Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_MAIN));
        if (m_exit_to_gamemode != MODE_NOTHING) {
            Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
        }
        return true;
    }

    // Do nothing if the slot is empty
    if (description.empty()) {
        return true;
    }

    pAudio->Play_Sound("savegame_save.ogg");

    // save
    pSavegame->Save_Game(slot, description);

    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_MAIN));
    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }

    return true;
}

bool cMenu_Savegames::Button_Back_Clicked(const CEGUI::EventArgs& event)
{
    Exit();
    return true;
}

bool cMenu_Savegames::TabControl_Keydown(const CEGUI::EventArgs& event)
{
    const CEGUI::KeyEventArgs& ke = static_cast<const CEGUI::KeyEventArgs&>(event);

    if (ke.scancode == CEGUI::Key::Return || ke.scancode == CEGUI::Key::NumpadEnter) {
        Item_Activated(0);
        return true;
    }

    return false;
}

bool cMenu_Savegames::Navigate_List(int direction)
{
    auto* listbox = static_cast<CEGUI::Listbox*>(m_gui_window->getChild("savegame_tabcontrol/tab_savegame/savegame_listbox"));
    return Listbox_Move_Selection(*listbox, direction);
}

void cMenu_Savegames::Item_Activated(int activated_item)
{
    CEGUI::Window* button = m_gui_window->getChild("savegame_tabcontrol/tab_savegame/ok_button");
    if (button->isEffectiveDisabled()) {
        return;
    }

    const CEGUI::WindowEventArgs event(button);
    if (m_type_save) {
        Button_Save_Clicked(event);
    }
    else {
        Button_Load_Clicked(event);
    }
}

std::string cMenu_Savegames::Set_Save_Description(unsigned int save_slot)
{
    if (save_slot == 0 || save_slot > 9) {
        return "";
    }
// save always in debug builds
#ifndef _DEBUG
    if (pActive_Level->Is_Loaded() && gp_hud->Get_Points() < 3000) {
        Clear_Input_Events();
        Draw_Static_Text(_("3000 Points needed for saving in a level.\nSaving on the Overworld is free."));

        // FIXME: This is so hacky I can't even describe it.
        // This is checked against by the caller!
        return "Not enough Points";
    }
#endif
    std::string save_description;

    bool auto_erase_description = false;

    // if Savegame exists use old description
    if (pSavegame->Is_Valid(save_slot)) {
        save_description.clear();

        try {
            // get only the description
            save_description = pSavegame->Get_Description(save_slot, true);
        }
        catch (InvalidSavegameError& err) {
            std::cerr << "Error: Failed to get description for save game '" << save_slot << "' (Invalid Savegame Error). TSC Exception: " << err.what() << std::endl;
            save_description = _("No Description");
        }
        catch (InvalidLevelError& err) {
            std::cerr << "Error: Failed to get description for save game '" << save_slot << "' (Invalid Level Error). TSC Exception: " << err.what() << std::endl;
            save_description = _("No Description");
        }
    }
    else {
        // use default description
        save_description = _("No Description");
        auto_erase_description = true;
    }

    return Box_Text_Input(save_description, _("Enter Description"), auto_erase_description);
}

void cMenu_Savegames::Update_Saved_Games_Text(void)
{
    CEGUI::Listbox* p_listbox = static_cast<CEGUI::Listbox*>(m_gui_window->getChild("savegame_tabcontrol/tab_savegame/savegame_listbox"));

    for(unsigned int i=0; i < NUM_SAVEGAME_SLOTS; i++) {
        std::string text;
        Color color = m_text_color_value;
        int save_slot = i+1; // Slot numbers start at 1

        try {
            text = pSavegame->Get_Description(save_slot);
        }
        catch(xmlpp::parse_error& err) {
            std::cerr << "Error: Failed to load savegame '" << save_slot << "' (parsing error). xmlpp parsing exception: " << err.what() << std::endl;
            color = red;
            text = _("Savegame loading failed");
        }
        catch(InvalidSavegameError& err) {
            std::cerr << "Error: Failed to load savegame '" << save_slot << "' (invalid savegame). TSC exception: " << err.what() << std::endl;
            color = red;
            text = _("Savegame loading failed");
        }
        catch(InvalidLevelError& err) {
            std::cerr << "Error: Failed to load savegame '" << save_slot << "' (invalid level error). TSC exception: " << err.what() << std::endl;
            color = red;
            text = _("Savegame loading failed");
        }

        CEGUI::ListboxTextItem* p_item = new CEGUI::ListboxTextItem(reinterpret_cast<const CEGUI::utf8*>(text.c_str()));
        p_item->setSelectionColours(CEGUI::Colour(0.33f, 0.33f, 0.33f));
        p_item->setSelectionBrushImage("TSCLook256/ListboxSelectionBrush");
        p_listbox->addItem(p_item);

        // TODO: Use `color' variable for the text color

        if (i == 0) {
            p_item->setSelected(true);
        }
    }
}

} // namespace TSC
