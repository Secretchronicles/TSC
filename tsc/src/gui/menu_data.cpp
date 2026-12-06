/***************************************************************************
 * menu_data.cpp  -  menu data and handling classes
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

#include "../core/global_basic.hpp"
#include "../gui/menu_data.hpp"
#include "../core/game_core.hpp"
#include "../overworld/overworld.hpp"
#include "../user/preferences.hpp"
#include "../core/framerate.hpp"
#include "../level/level.hpp"
#include "../input/keyboard.hpp"

using namespace std;

// extern variables
CEGUI::String TSC::listbox_search_buffer;
float TSC::listbox_search_buffer_counter = 0.0f;

namespace TSC {

/* *** *** *** *** *** *** *** *** cMenu_Base *** *** *** *** *** *** *** *** *** */

cMenu_Base::cMenu_Base(void)
{
    m_gui_window = NULL;
    m_action = 0;
    m_menu_pos_y = 140.0f;
    m_text_color = Color(static_cast<uint8_t>(255), 251, 98);
    m_text_color_value = Color(static_cast<uint8_t>(255), 190, 30);

    m_exit_to_gamemode = MODE_NOTHING;
}

cMenu_Base::~cMenu_Base(void)
{
    if (m_gui_window) {
        CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->removeChild(m_gui_window);
        CEGUI::WindowManager::getSingleton().destroyWindow(m_gui_window);
    }

    for (HudSpriteList::iterator itr = m_draw_list.begin(); itr != m_draw_list.end(); ++itr) {
        delete *itr;
    }

    m_draw_list.clear();
}

void cMenu_Base::Init(void)
{
    m_layout_file = "";
}

void cMenu_Base::Init_GUI(void)
{
    if (m_layout_file.empty()) {
        return;
    }

    m_gui_window = CEGUI::WindowManager::getSingleton().loadLayoutFromFile(m_layout_file.c_str());
    CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->addChild(m_gui_window);
}

void cMenu_Base::Enter(const GameMode old_mode /* = MODE_NOTHING */)
{
    // virtual
}

void cMenu_Base::Leave(const GameMode next_mode /* = MODE_NOTHING */)
{
    // virtual
}

void cMenu_Base::Selected_Item_Changed(int new_active_item)
{
    // virtual
}

void cMenu_Base::Item_Activated(int activated_item)
{
    m_action = 1;
}

bool cMenu_Base::Navigate_Tab(int direction)
{
    return false;
}

void cMenu_Base::Exit(void)
{
    // virtual
}

void cMenu_Base::Update(void)
{
    if (m_exit_to_gamemode != MODE_LEVEL && m_exit_to_gamemode != MODE_OVERWORLD) {
        // animation
        pMenuCore->m_animation_manager->Update();
    }
}

void cMenu_Base::Draw(void)
{
    pVideo->Clear_Screen();

    if (m_exit_to_gamemode == MODE_LEVEL) {
        pActive_Level->m_sprite_manager->Update_Items_Valid_Draw();
        // draw level layer 1
        pActive_Level->Draw_Layer_1();
        // draw alpha rect
        pVideo->Draw_Rect(NULL, 0.125f, &blackalpha128);

        // gui
        pMenuCore->m_handler->Draw(0);
    }
    else if (m_exit_to_gamemode == MODE_OVERWORLD) {
        pActive_Overworld->m_sprite_manager->Update_Items_Valid_Draw();
        // draw world layer 1
        pActive_Overworld->Draw_Layer_1();
        // draw alpha rect
        pVideo->Draw_Rect(NULL, 0.125f, &blackalpha128);

        // gui
        pMenuCore->m_handler->Draw(0);
    }
    else {
        // animation
        pMenuCore->m_animation_manager->Draw();
        // gui
        pMenuCore->m_handler->Draw();
    }

    // menu items
    for (HudSpriteList::iterator itr = m_draw_list.begin(); itr != m_draw_list.end(); ++itr) {
        (*itr)->Draw();
    }
}

void cMenu_Base::Draw_End(void)
{
}

void cMenu_Base::Set_Exit_To_Game_Mode(GameMode gamemode)
{
    m_exit_to_gamemode = gamemode;
}

bool Listbox_Keydown(const CEGUI::EventArgs& e)
{
    const CEGUI::KeyEventArgs& ke = static_cast<const CEGUI::KeyEventArgs&>(e);

    // Get the Listbox
    CEGUI::Listbox* listbox = static_cast<CEGUI::Listbox*>(ke.window);

    // Down/Up (todo: detect event for joystick properly when CEGUI supports these events)
    if (listbox->getItemCount() > 0 && (ke.scancode == CEGUI::Key::ArrowDown ||
                                        ke.scancode == CEGUI::Key::ArrowUp ||
                                        ke.scancode == CEGUI::Key::PageDown ||
                                        ke.scancode == CEGUI::Key::PageUp ||
                                        ke.scancode == CEGUI::Key::Home ||
                                        ke.scancode == CEGUI::Key::End ||
                                        ke.scancode == pKeyboard->SFMLKey_to_CEGUIKey(pPreferences->m_key_up) ||
                                        ke.scancode == pKeyboard->SFMLKey_to_CEGUIKey(pPreferences->m_key_down))) {
        int new_selected = 0;
        int last_selected = 0;

        // get selected item
        CEGUI::ListboxItem* last_selected_item = listbox->getFirstSelectedItem();

        // if something is selected
        if (last_selected_item != NULL) {
            last_selected = listbox->getItemIndex(last_selected_item);
        }

        // down (todo: detect event for joystick properly when CEGUI supports these events)
        if (ke.scancode == CEGUI::Key::ArrowDown || ke.scancode == pKeyboard->SFMLKey_to_CEGUIKey(pPreferences->m_key_down)) {
            new_selected = last_selected + 1;
        }
        // up (todo: detect event for joystick properly when CEGUI supports these events)
        else if (ke.scancode == CEGUI::Key::ArrowUp || ke.scancode == pKeyboard->SFMLKey_to_CEGUIKey(pPreferences->m_key_up)) {
            new_selected = last_selected - 1;
        }
        // page down
        else if (ke.scancode == CEGUI::Key::PageDown) {
            // todo : should skip all visible items
            new_selected = last_selected + 10;
        }
        // page up
        else if (ke.scancode == CEGUI::Key::PageUp) {
            // todo : should skip all visible items
            new_selected = last_selected - 10;
        }
        // home
        else if (ke.scancode == CEGUI::Key::Home) {
            new_selected = 0;
        }
        // end
        else if (ke.scancode == CEGUI::Key::End) {
            new_selected = listbox->getItemCount() - 1;
        }

        // if after last item
        if (new_selected >= static_cast<int>(listbox->getItemCount())) {
            // select first
            if (last_selected == static_cast<int>(listbox->getItemCount()) - 1) {
                new_selected = 0;
            }
            // select last
            else {
                new_selected = listbox->getItemCount() - 1;
            }
        }
        // if before first item
        else if (new_selected < 0) {
            // select last
            if (last_selected == 0) {
                new_selected = listbox->getItemCount() - 1;
            }
            // select first
            else {
                new_selected = 0;
            }
        }

        listbox->setItemSelectState(new_selected, 1);
        listbox->ensureItemIsVisible(new_selected);

        return true;
    }

    return false;
}

bool Listbox_Character_Key(const CEGUI::EventArgs& e)
{
    const CEGUI::KeyEventArgs& ke = static_cast<const CEGUI::KeyEventArgs&>(e);

    // Get the Listbox
    CEGUI::Listbox* listbox = static_cast<CEGUI::Listbox*>(ke.window);

    if (listbox->getFont()->isCodepointAvailable(ke.codepoint)) {
        listbox_search_buffer_counter = speedfactor_fps;
        listbox_search_buffer.insert(listbox_search_buffer.end(), 1, ke.codepoint);

        // new selected if found
        CEGUI::ListboxItem* new_selected = NULL;

        // search the list
        size_t index = 0;

        while (index < listbox->getItemCount()) {
            CEGUI::ListboxItem* item = listbox->getListboxItemFromIndex(index);

            // found
            if (item->getText().substr(0, listbox_search_buffer.length()).compare(listbox_search_buffer) == 0) {
                new_selected = item;
                break;
            }
            // no match
            else {
                index++;
            }
        }

        // set new item selected
        if (new_selected) {
            listbox->setItemSelectState(new_selected, 1);
            listbox->ensureItemIsVisible(new_selected);
        }
    }

    return 0;
}

void Listbox_Searchbuffer_Update()
{
    // if search buffer is active
    if (listbox_search_buffer_counter > 0.0f) {
        listbox_search_buffer_counter -= pFramerate->m_speed_factor;

        // if time limit reached search buffer is abandoned
        if (listbox_search_buffer_counter <= 0.0f) {
            listbox_search_buffer_counter = 0.0f;
            listbox_search_buffer.clear();
        }
    }
}

} // namespace TSC
