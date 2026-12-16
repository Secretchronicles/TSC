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

#include "../core/i18n.hpp"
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

/* *** *** *** *** *** *** *** *** MenuBase *** *** *** *** *** *** *** *** *** */

MenuBase::MenuBase(void)
{
    m_gui_window = NULL;
    m_action = false;
    m_menu_pos_y = 140.0f;
    m_text_color = Color(static_cast<uint8_t>(255), 251, 98);
    m_text_color_value = Color(static_cast<uint8_t>(255), 190, 30);

    m_exit_to_gamemode = MODE_NOTHING;
}

MenuBase::~MenuBase(void)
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

void MenuBase::Init(void)
{
    m_layout_file = "";
}

void MenuBase::Init_GUI(void)
{
    if (m_layout_file.empty()) {
        return;
    }

    m_gui_window = Load_Translated_Layout(m_layout_file.c_str());
    CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->addChild(m_gui_window);
}

void MenuBase::Enter(const GameMode old_mode /* = MODE_NOTHING */)
{
    // virtual
}

void MenuBase::Leave(const GameMode next_mode /* = MODE_NOTHING */)
{
    // virtual
}

void MenuBase::Selected_Item_Changed(int new_active_item)
{
    // virtual
}

void MenuBase::Item_Activated(int activated_item)
{
    m_action = true;
}

bool MenuBase::Navigate_Tab(int direction)
{
    return false;
}

bool MenuBase::Navigate_List(int direction)
{
    return false;
}

void MenuBase::Exit(void)
{
    // virtual
}

void MenuBase::Update(void)
{
    if ((m_exit_to_gamemode != MODE_LEVEL || !pActive_Level) && m_exit_to_gamemode != MODE_OVERWORLD) {
        // animation
        pMenuCore->m_animation_manager->Update();
    }
}

void MenuBase::Draw(void)
{
    pVideo->Clear_Screen();

    if (m_exit_to_gamemode == MODE_LEVEL && pActive_Level) {
        auto* sprites = pActive_Level->Get_Sprite_Manager();
        sprites->Update_Items_Valid_Draw();
        // draw level layer 1
        pActive_Level->Draw_Layer_1();
        if (auto* player = sprites->Get_Scene_Player())
            player->Draw();
        pActive_Level->Draw_Lighting();
        // Dim the scene after the lighting pass.
        pVideo->Draw_Rect(NULL, 0.51f, &blackalpha128);

        // gui
        pMenuCore->m_handler->Draw(false);
    }
    else if (m_exit_to_gamemode == MODE_OVERWORLD) {
        auto* sprites = pActive_Overworld->m_sprite_manager;
        sprites->Update_Items_Valid_Draw();
        // draw world layer 1
        pActive_Overworld->Draw_Layer_1();
        if (auto* player = sprites->Get_Scene_Player())
            player->Draw();
        // draw alpha rect
        pVideo->Draw_Rect(NULL, 0.125f, &blackalpha128);

        // gui
        pMenuCore->m_handler->Draw(false);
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

void MenuBase::Draw_End(void)
{
}

void MenuBase::Set_Exit_To_Game_Mode(GameMode gamemode)
{
    m_exit_to_gamemode = gamemode;
}

bool Listbox_Move_Selection(CEGUI::Listbox& listbox, int direction)
{
    const int size = static_cast<int>(listbox.getItemCount());
    if (size == 0) {
        return false;
    }

    auto* selected = listbox.getFirstSelectedItem();
    const int last = selected ? static_cast<int>(listbox.getItemIndex(selected)) : (direction > 0 ? -1 : 0);
    const int next = (last + direction + size) % size;
    listbox.setItemSelectState(next, true);
    listbox.ensureItemIsVisible(next);
    return true;
}

bool Listbox_Keydown(const CEGUI::EventArgs& e)
{
    const CEGUI::KeyEventArgs& ke = static_cast<const CEGUI::KeyEventArgs&>(e);

    // Get the Listbox
    CEGUI::Listbox* listbox = static_cast<CEGUI::Listbox*>(ke.window);

    if (ke.scancode == CEGUI::Key::ArrowDown || ke.scancode == pKeyboard->SFMLKey_to_CEGUIKey(pPreferences->m_key_down)) {
        return Listbox_Move_Selection(*listbox, 1);
    }
    if (ke.scancode == CEGUI::Key::ArrowUp || ke.scancode == pKeyboard->SFMLKey_to_CEGUIKey(pPreferences->m_key_up)) {
        return Listbox_Move_Selection(*listbox, -1);
    }

    if (listbox->getItemCount() > 0 && (ke.scancode == CEGUI::Key::PageDown ||
                                       ke.scancode == CEGUI::Key::PageUp ||
                                       ke.scancode == CEGUI::Key::Home ||
                                       ke.scancode == CEGUI::Key::End)) {
        int new_selected = 0;
        int last_selected = 0;

        // get selected item
        CEGUI::ListboxItem* last_selected_item = listbox->getFirstSelectedItem();

        // if something is selected
        if (last_selected_item != NULL) {
            last_selected = listbox->getItemIndex(last_selected_item);
        }

        // page down
        if (ke.scancode == CEGUI::Key::PageDown) {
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

        listbox->setItemSelectState(new_selected, true);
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
            listbox->setItemSelectState(new_selected, true);
            listbox->ensureItemIsVisible(new_selected);
        }
    }

    return false;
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
