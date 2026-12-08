/***************************************************************************
 * option_bindings.cpp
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
#include "../../core/main.hpp"
#include "../../gui/menu_data.hpp"
#include "../../core/game_core.hpp"
#include "../../gui/generic.hpp"
#include "../../user/preferences.hpp"
#include "../../input/joystick.hpp"
#include "../../input/keyboard.hpp"
#include "../../core/i18n.hpp"

using namespace std;

namespace TSC {

void MenuOptions::Build_Shortcut_List(bool joystick /* = false */)
{
    // Get Listbox
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();
    CEGUI::MultiColumnList* listbox = NULL;

    // Keyboard
    if (!joystick) {
        listbox = static_cast<CEGUI::MultiColumnList*>(p_root->getChild("options/window_options/tabcontrol_main/tab_keyboard/keyboard_listbox"));
    }
    // Joystick
    else {
        listbox = static_cast<CEGUI::MultiColumnList*>(p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_listbox"));
    }

    listbox->resetList();

    // build shortcut list
    vector<Shortcutitem> shortcuts;

    // Keyboard
    if (!joystick) {
        shortcuts.push_back(Shortcutitem(UTF8_("Up"), &pPreferences->m_key_up, &pPreferences->m_key_up_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Down"), &pPreferences->m_key_down, &pPreferences->m_key_down_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Left"), &pPreferences->m_key_left, &pPreferences->m_key_left_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Right"), &pPreferences->m_key_right, &pPreferences->m_key_right_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Jump"), &pPreferences->m_key_jump, &pPreferences->m_key_jump_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Shoot"), &pPreferences->m_key_shoot, &pPreferences->m_key_shoot_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Item"), &pPreferences->m_key_item, &pPreferences->m_key_item_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Action"), &pPreferences->m_key_action, &pPreferences->m_key_action_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Screenshot"), &pPreferences->m_key_screenshot, &pPreferences->m_key_screenshot_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Editor fast copy up"), &pPreferences->m_key_editor_fast_copy_up, &pPreferences->m_key_editor_fast_copy_up_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Editor fast copy down"), &pPreferences->m_key_editor_fast_copy_down, &pPreferences->m_key_editor_fast_copy_down_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Editor fast copy left"), &pPreferences->m_key_editor_fast_copy_left, &pPreferences->m_key_editor_fast_copy_left_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Editor fast copy right"), &pPreferences->m_key_editor_fast_copy_right, &pPreferences->m_key_editor_fast_copy_right_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Editor pixel move up"), &pPreferences->m_key_editor_pixel_move_up, &pPreferences->m_key_editor_pixel_move_up_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Editor pixel move down"), &pPreferences->m_key_editor_pixel_move_down, &pPreferences->m_key_editor_pixel_move_down_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Editor pixel move left"), &pPreferences->m_key_editor_pixel_move_left, &pPreferences->m_key_editor_pixel_move_left_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Editor pixel move right"), &pPreferences->m_key_editor_pixel_move_right, &pPreferences->m_key_editor_pixel_move_right_default));
    }
    // Joystick
    else {
        shortcuts.push_back(Shortcutitem(UTF8_("Jump"), &pPreferences->m_joy_button_jump, &pPreferences->m_joy_button_jump_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Shoot"), &pPreferences->m_joy_button_shoot, &pPreferences->m_joy_button_shoot_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Action"), &pPreferences->m_joy_button_action, &pPreferences->m_joy_button_action_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Item"), &pPreferences->m_joy_button_item, &pPreferences->m_joy_button_item_default));
        shortcuts.push_back(Shortcutitem(UTF8_("Exit"), &pPreferences->m_joy_button_exit, &pPreferences->m_joy_button_exit_default));
    }


    // add all available shortcuts
    for (vector<Shortcutitem>::iterator itr = shortcuts.begin(); itr != shortcuts.end(); ++itr) {
        Shortcutitem shortcut_item = (*itr);

        CEGUI::ListboxTextItem* item = new CEGUI::ListboxTextItem(shortcut_item.m_name, 0, shortcut_item.m_key);
        item->setSelectionColours(CEGUI::Colour(0.33f, 0.33f, 0.33f));
        item->setSelectionBrushImage("TSCLook256/ListboxSelectionBrush");
        unsigned int row_id = listbox->addRow(item, 0);

        // Get shortcut key name
        std::string shortcut_key;
        bool shortcut_not_the_default = false;

        item = new CEGUI::ListboxTextItem("");

        // Keyboard
        if (!joystick) {
            sf::Keyboard::Key* key = static_cast<sf::Keyboard::Key*>(shortcut_item.m_key);
            const sf::Keyboard::Key* key_default = static_cast<const sf::Keyboard::Key*>(shortcut_item.m_key_default);
            shortcut_key = Get_SFML_Key_Name(*key);
            item->setText(shortcut_key);
            item->setUserData(key);

            if (*key != *key_default) {
                shortcut_not_the_default = true;
            }
        }
        // Joystick
        else {
            uint8_t* button = static_cast<uint8_t*>(shortcut_item.m_key);
            const uint8_t* button_default = static_cast<const uint8_t*>(shortcut_item.m_key_default);
            shortcut_key = int_to_string(*button);
            item->setText(shortcut_key);
            item->setUserData(button);

            if (*button != *button_default) {
                shortcut_not_the_default = true;
            }
        }

        // if not default
        if (shortcut_not_the_default) {
            item->setTextColours(CEGUI::Colour(0.9f, 0.6f, 0.0f));
        }
        item->setSelectionColours(CEGUI::Colour(0.33f, 0.33f, 0.33f));
        item->setSelectionBrushImage("TSCLook256/ListboxSelectionBrush");
        listbox->setItem(item, 1, row_id);
    }
}

void MenuOptions::Set_Shortcut(std::string name, void* data, bool joystick /* = false */)
{
    std::string info_text;

    if (!joystick) {
        info_text += _("Press a key");
    }
    else {
        info_text += _("Press a button");
    }

    Draw_Static_Text(info_text + _(" for ") + name + _(". Press ESC to cancel."), &orange, NULL, false);

    bool sub_done = false;

    while (!sub_done) {
        // no event
        std::optional<sf::Event> opt_event = pVideo->PollEvent();
        if (!opt_event) {
            continue;
        }
        const sf::Event& input_event = *opt_event;
        if (input_event.is<sf::Event::Closed>()) {
            Handle_Input_Global(input_event);
            return;
        }

        if (const auto* keyPressed = input_event.getIf<sf::Event::KeyPressed>()) {
            if (keyPressed->code == sf::Keyboard::Key::Escape || keyPressed->code == sf::Keyboard::Key::Backspace) {
                sub_done = true;
                break;
            }
        }

        if (!joystick) {
            if (!input_event.is<sf::Event::KeyReleased>()) {
                continue;
            }
            const auto* keyReleased = input_event.getIf<sf::Event::KeyReleased>();
            sf::Keyboard::Key* key = static_cast<sf::Keyboard::Key*>(data);
            *key = keyReleased->code;
        }
        else {
            if (!input_event.is<sf::Event::JoystickButtonPressed>()) {
                continue;
            }
            const auto* joyButtonPressed = input_event.getIf<sf::Event::JoystickButtonPressed>();
            uint8_t* button = static_cast<uint8_t*>(data);
            *button = static_cast<uint8_t>(joyButtonPressed->button);
        }

        sub_done = true;
    }

    Build_Shortcut_List(joystick);
}

void MenuOptions::Joy_Default(unsigned int index)
{
    pPreferences->m_joy_enabled = true;
    pPreferences->m_joy_name = pJoystick->Get_Names()[index];
    // initialize and if no joystick available disable
    pJoystick->Init();
}

void MenuOptions::Joy_Disable(void)
{
    pPreferences->m_joy_enabled = false;
    pPreferences->m_joy_name.clear();

    // close the joystick
    pJoystick->Stick_Close();
}

bool MenuOptions::Keyboard_List_Double_Click(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::MultiColumnList*>(windowEventArgs.window)->getFirstSelectedItem();

    // set shortcut
    if (item) {
        Set_Shortcut(item->getText().c_str(), item->getUserData());
    }

    return true;
}

bool MenuOptions::Keyboard_Slider_Scroll_Speed_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    // set new value
    pPreferences->m_scroll_speed = static_cast<CEGUI::Slider*>(windowEventArgs.window)->getCurrentValue();

    return true;
}

bool MenuOptions::Keyboard_Button_Reset_Clicked(const CEGUI::EventArgs& event)
{
    pPreferences->Reset_Keyboard();

    // clear
    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_OPTIONS));
    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }

    return true;
}

bool MenuOptions::Joystick_Name_Click(const CEGUI::EventArgs& event)
{
    // Get Joystick Combo
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();
    CEGUI::Combobox* combo_joy = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_combo"));

    // selected item id
    int selected_item = 0;
    // current list item
    CEGUI::ListboxTextItem* list_item = static_cast<CEGUI::ListboxTextItem*>(combo_joy->findItemWithText(combo_joy->getText(), NULL));

    // if selected
    if (list_item) {
        selected_item = combo_joy->getItemIndex(list_item);
    }

    // select first
    if (selected_item >= pJoystick->m_num_joysticks) {
        selected_item = 0;
    }
    // select next item
    else {
        selected_item++;
    }

    // Disable Joy
    if (selected_item == 0) {
        Joy_Disable();
    }
    // Select Joy
    else {
        Joy_Default(selected_item - 1);
    }

    // check if initialization succeeded
    if (selected_item) {
        // initialized
        if (pPreferences->m_joy_enabled) {
            Draw_Static_Text(_("Enabled : ") + pJoystick->Get_Name(), &yellow);
        }
        // failed
        else {
            selected_item = 0;
        }
    }

    combo_joy->setText(combo_joy->getListboxItemFromIndex(selected_item)->getText());

    return true;
}

bool MenuOptions::Joystick_Name_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::Combobox* combo = static_cast<CEGUI::Combobox*>(windowEventArgs.window);
    CEGUI::ListboxItem* item = combo->getSelectedItem();

    if (item->getText().compare(_("None")) == 0) {
        Joy_Disable();
    }
    else {
        Joy_Default(combo->getItemIndex(item) - 1);
    }

    return true;
}

bool MenuOptions::Joystick_Dead_Zone_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    // set new value
    pPreferences->m_joy_axis_dead_zone = static_cast<CEGUI::Slider*>(windowEventArgs.window)->getCurrentValue();

    return true;
}

bool MenuOptions::Joystick_Spinner_Axis_Hor_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    // set new value
    pPreferences->m_joy_axis_hor[0] = static_cast<sf::Joystick::Axis>(static_cast<CEGUI::Spinner*>(windowEventArgs.window)->getCurrentValue());

    return true;
}

bool MenuOptions::Joystick_Spinner_Axis_Ver_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    // set new value
    pPreferences->m_joy_axis_ver[0] = static_cast<sf::Joystick::Axis>(static_cast<CEGUI::Spinner*>(windowEventArgs.window)->getCurrentValue());

    return true;
}

bool MenuOptions::Joystick_Spinner_Axis_Hor2_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    // set new value
    pPreferences->m_joy_axis_hor[1] = static_cast<sf::Joystick::Axis>(static_cast<CEGUI::Spinner*>(windowEventArgs.window)->getCurrentValue());

    return true;
}

bool MenuOptions::Joystick_Spinner_Axis_Ver2_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    // set new value
    pPreferences->m_joy_axis_ver[1] = static_cast<sf::Joystick::Axis>(static_cast<CEGUI::Spinner*>(windowEventArgs.window)->getCurrentValue());

    return true;
}

bool MenuOptions::Joystick_List_Double_Click(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::MultiColumnList*>(windowEventArgs.window)->getFirstSelectedItem();

    // set shortcut
    if (item) {
        Set_Shortcut(item->getText().c_str(), item->getUserData(), true);
    }

    return true;
}

bool MenuOptions::Joystick_Button_Reset_Clicked(const CEGUI::EventArgs& event)
{
    pPreferences->Reset_Joystick();
    pJoystick->Init();

    // clear
    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_OPTIONS));
    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }

    return true;
}

} // namespace TSC
