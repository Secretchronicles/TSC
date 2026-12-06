/***************************************************************************
 * joystick.cpp  -  Joystick handling class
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

#include "../core/global_basic.hpp"
#include "../input/joystick.hpp"
#include "../user/preferences.hpp"
#include "../core/game_core.hpp"
#include "../level/level_player.hpp"
#include "../level/level_settings.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level_editor.hpp"
#include "../gui/game_console.hpp"
#include "../scene/scene.hpp"
#include "../gui/hud.hpp"
#include "../gui/menu.hpp"
#include "../level/level.hpp"
#include "../overworld/overworld.hpp"

using namespace std;

namespace TSC {

const float cJoystick::m_joystick_neutral_bound = 20.0f;

/* *** *** *** *** *** *** cJoystick *** *** *** *** *** *** *** *** *** *** *** */

cJoystick::cJoystick(void)
{
    m_debug = 0;

    Reset_keys();

    Init();
}

cJoystick::~cJoystick(void)
{
    Close();
}

int cJoystick::Init(void)
{
    // Ensure all joysticks are found now
    sf::Joystick::update();

    m_current_joystick = 999;
    m_num_joysticks = 0;

    for(int i=0; i < sf::Joystick::Count; i++) {
        if (sf::Joystick::isConnected(i)) {
            m_num_joysticks++;
        }
    }

    // no joystick available
    if (m_num_joysticks == 0) {
        // Debug-gated, like the "Joysticks found" line below it. Most machines
        // have no joystick, so this printed on almost every start and said only
        // that the computer is an ordinary computer - while the interesting
        // case, a joystick that IS there, was the one nobody saw. The two are
        // the same question and now answer at the same volume.
        if (m_debug) {
            cout << "No joysticks available" << endl;
        }
        pPreferences->m_joy_enabled = 0;
        return 0;
    }

    if (m_debug) {
        cout << "Joysticks found : " << m_num_joysticks << endl << endl;
    }

    unsigned int default_joy = 0;

    // if default joy name is given
    if (!pPreferences->m_joy_name.empty()) {
        vector<std::string> joy_names = Get_Names();

        for (unsigned int i = 0; i < joy_names.size(); i++) {
            // found default joy
            if (joy_names[i].compare(pPreferences->m_joy_name) == 0) {
                default_joy = i;
                break;
            }
        }
    }

    // Apply preferences threshold
    pVideo->mp_window->setJoystickThreshold(pPreferences->m_joy_axis_threshold);

    // setup
    if (pPreferences->m_joy_enabled) {
        Stick_Open(default_joy);
    }
    else {
        Stick_Close();
    }

    if (m_debug) {
        cout << "Joypad System Initialized" << endl;
    }

    return 1;
}

void cJoystick::Close(void)
{
    Stick_Close();
}

bool cJoystick::Stick_Open(unsigned int index)
{
    m_num_buttons = sf::Joystick::getButtonCount(index);

    if (m_num_buttons == 0) {
        cout << "Failed to retrieve button count from joystick " << index << ". Disconnected?" << endl;
        return false;
    }

    m_current_joystick = index;
    if (m_debug) {
        cout << "Switched to Joystick " << m_current_joystick << endl;
        cout << "Name: " << Get_Name() << endl;
        cout << "Number of Buttons: " << m_num_buttons << endl;
    }

    return true;
}

void cJoystick::Stick_Close(void)
{
    Reset_keys();

    m_num_buttons = 0;
    m_current_joystick = 999;

    if (m_debug) {
        cout << "Joystick " << m_current_joystick << " disabled." << endl;
    }
}

void cJoystick::Reset_keys(void)
{
    for (int i = 0; i < cPreferences::NUM_JOYSTICK_AXIS_TYPES; i++) {
        m_is_axis_left[i] = false;
        m_is_axis_right[i] = false;
        m_is_axis_down[i] = false;
        m_is_axis_up[i] = false;
    }

    m_left = false;
    m_right = false;
    m_up = false;
    m_down = false;
}

void cJoystick::Handle_Motion(const sf::Event& evt)
{
    const sf::Event::JoystickMoved* joyMoved = evt.getIf<sf::Event::JoystickMoved>();
    assert(joyMoved); // Caller in Handle_Input_Global() ensures this is a JoystickMoved event

    if (!pPreferences->m_joy_enabled || joyMoved->joystickId != m_current_joystick)
        return;

    // Look through the axes and update their internal recorded states appropriately
    for (int i = 0; i < cPreferences::NUM_JOYSTICK_AXIS_TYPES; i++) {
        // Vertical Axis
        if (joyMoved->axis == pPreferences->m_joy_axis_ver[i]) {
            float position = joyMoved->position;
#ifdef _WIN32
            // SFML's WinMM and DirectInput backends report a positive POV Y for up.
            if (joyMoved->axis == sf::Joystick::Axis::PovY) {
                position = -position;
            }
#endif

            // Up
            if (position < -m_joystick_neutral_bound) {
                if (m_debug) {
                    cout << "Joystick " << m_current_joystick << " : Up Button pressed" << endl;
                }

                if (!m_is_axis_up[i]) {
                    m_is_axis_up[i] = true;
                }

                if (m_is_axis_down[i]) {
                    m_is_axis_down[i] = false;
                }
            }
            // Down
            else if (position > m_joystick_neutral_bound) {
                if (m_debug) {
                    cout << "Joystick " << m_current_joystick << " : Down Button pressed" << endl;
                }

                if (!m_is_axis_down[i]) {
                    m_is_axis_down[i] = true;
                }

                if (m_is_axis_up[i]) {
                    m_is_axis_up[i] = false;
                }
            }
            // No Down/Left
            else {
                if (m_is_axis_down[i]) {
                    m_is_axis_down[i] = false;
                }

                if (m_is_axis_up[i]) {
                    m_is_axis_up[i] = false;
                }
            }
        }
        // Horizontal Axis
        else if (joyMoved->axis == pPreferences->m_joy_axis_hor[i]) {

            // Left
            if (joyMoved->position < -m_joystick_neutral_bound) {
                if (m_debug) {
                    cout << "Joystick " << m_current_joystick << " : Left Button pressed" << endl;
                }

                if (!m_is_axis_left[i]) {
                    m_is_axis_left[i] = true;
                }

                if (m_is_axis_right[i]) {
                    m_is_axis_right[i] = false;
                }
            }
            // Right
            else if (joyMoved->position > m_joystick_neutral_bound) {
                if (m_debug) {
                    cout << "Joystick " << m_current_joystick << " : Right Button pressed" << endl;
                }

                if (!m_is_axis_right[i]) {
                    m_is_axis_right[i] = true;
                }

                if (m_is_axis_left[i]) {
                    m_is_axis_left[i] = false;
                }
            }
            // No Left/Right
            else {
                if (m_is_axis_left[i]) {
                    m_is_axis_left[i] = false;
                }

                if (m_is_axis_right[i]) {
                    m_is_axis_right[i] = false;
                }
            }
        }
    }

    // Record the old "net" state of the axes
    bool wasRight = m_right;
    bool wasLeft = m_left;
    bool wasUp = m_up;
    bool wasDown = m_down;

    m_right = m_left = m_up = m_down = false;

    /* Go backwards so as to give the axis number listed first the highest priority
     * Currently that means giving the joystick priority over the directional pad. */
    for (int i = cPreferences::NUM_JOYSTICK_AXIS_TYPES - 1; i >= 0; i--) {
        if (m_is_axis_right[i]) {
            m_right = true;
            m_left = false;
        }
        else if (m_is_axis_left[i]) {
            m_right = false;
            m_left = true;
        }

        if (m_is_axis_up[i]) {
            m_up = true;
            m_down = false;
        }
        else if (m_is_axis_down[i]) {
            m_up = false;
            m_down = true;
        }
    }

    if (m_right != wasRight) {
        Dispatch_Direction(INP_RIGHT, m_right, pPreferences->m_key_right);
    }
    if (m_left != wasLeft) {
        Dispatch_Direction(INP_LEFT, m_left, pPreferences->m_key_left);
    }
    if (m_up != wasUp) {
        Dispatch_Direction(INP_UP, m_up, pPreferences->m_key_up);
    }
    if (m_down != wasDown) {
        Dispatch_Direction(INP_DOWN, m_down, pPreferences->m_key_down);
    }
}

void cJoystick::Dispatch_Direction(input_identifier direction, bool pressed, sf::Keyboard::Key binding)
{
    switch (Game_Mode) {
    case MODE_LEVEL:
        if ((pressed && !gp_game_console->IsVisible()) ||
            (!pressed && !sf::Keyboard::isKeyPressed(binding))) {
            pActive_Level->Handle_Direction(direction, pressed);
        }
        break;
    case MODE_OVERWORLD:
        if (pressed) {
            pActive_Overworld->Move_From_Input(direction);
        }
        break;
    case MODE_MENU:
        if (pressed) {
            if (direction == INP_UP || direction == INP_DOWN) {
                pMenuCore->Move_Selection(direction == INP_UP ? -1 : 1);
            }
            else {
                pMenuCore->Navigate_Tab(direction == INP_LEFT ? -1 : 1);
            }
        }
        break;
    default:
        break;
    }
}

bool cJoystick::Handle_Button_Down_Event(const sf::Event& evt)
{
    const sf::Event::JoystickButtonPressed* joyButtonPressed = evt.getIf<sf::Event::JoystickButtonPressed>();
    assert(joyButtonPressed); // Caller in Handle_Input_Global() ensures this is a JoystickButtonPressed event

    // not enabled or opened
    if (!pPreferences->m_joy_enabled || joyButtonPressed->joystickId != m_current_joystick) {
        return 0;
    }

    const auto button = joyButtonPressed->button;
    switch (Game_Mode) {
    case MODE_LEVEL:
        return pActive_Level->Joy_Button_Down(button);
    case MODE_OVERWORLD:
        return pActive_Overworld->Joy_Button_Down(button);
    case MODE_MENU:
        return pMenuCore->Joy_Button_Down(button);
    case MODE_SCENE:
        return pActive_Scene->Joy_Button_Down(button);
    case MODE_LEVEL_SETTINGS:
        if (button == pPreferences->m_joy_button_exit && pLevel_Editor->m_settings_screen.m_active) {
            pLevel_Editor->m_settings_screen.Exit();
            return true;
        }
        return false;
    default:
        return false;
    }
}

bool cJoystick::Handle_Button_Up_Event(const sf::Event& evt)
{
    const sf::Event::JoystickButtonReleased* joyButtonReleased = evt.getIf<sf::Event::JoystickButtonReleased>();
    assert(joyButtonReleased); // Caller in Handle_Input_Global() ensures this is a JoystickButtonReleased event

    // not enabled or opened
    if (!pPreferences->m_joy_enabled || joyButtonReleased->joystickId != m_current_joystick) {
        return 0;
    }

    const auto button = joyButtonReleased->button;
    switch (Game_Mode) {
    case MODE_LEVEL:
        return pActive_Level->Joy_Button_Up(button);
    case MODE_OVERWORLD:
        return pActive_Overworld->Joy_Button_Up(button);
    case MODE_MENU:
        return pMenuCore->Joy_Button_Up(button);
    case MODE_SCENE:
        return pActive_Scene->Joy_Button_Up(button);
    default:
        return false;
    }
}

std::string cJoystick::Get_Name(void) const
{
    return sf::Joystick::getIdentification(m_current_joystick).name;
}

vector<std::string> cJoystick::Get_Names(void) const
{
    vector<std::string> names;

    // joystick names
    for (unsigned int i = 0; i < m_num_joysticks; i++) {
        names.push_back(sf::Joystick::getIdentification(i).name);
    }

    return names;
}

bool cJoystick::Button(unsigned int num)
{
    if (pPreferences->m_joy_enabled && sf::Joystick::isButtonPressed(m_current_joystick, num)) {
        return 1;
    }

    return 0;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

cJoystick* pJoystick = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
