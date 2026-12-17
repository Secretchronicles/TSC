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

/* *** *** *** *** *** *** Joystick *** *** *** *** *** *** *** *** *** *** *** */

Joystick::Joystick(void)
{
    m_debug = false;

    Reset_keys();

    Init();
}

Joystick::~Joystick(void)
{
    Close();
}

int Joystick::Init(void)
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
        pPreferences->m_joy_enabled = false;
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

void Joystick::Close(void)
{
    Stick_Close();
}

bool Joystick::Stick_Open(unsigned int index)
{
    Stop_Rumble();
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

void Joystick::Stick_Close(void)
{
    Stop_Rumble();
    Reset_keys();

    m_num_buttons = 0;
    m_current_joystick = 999;

    if (m_debug) {
        cout << "Joystick " << m_current_joystick << " disabled." << endl;
    }
}

void Joystick::Reset_keys(void)
{
    m_axis_positions.fill(0.0f);

    m_left = false;
    m_right = false;
    m_up = false;
    m_down = false;
}

void Joystick::Handle_Motion(const sf::Event& evt)
{
    const sf::Event::JoystickMoved* joyMoved = evt.getIf<sf::Event::JoystickMoved>();
    assert(joyMoved); // Caller in Handle_Input_Global() ensures this is a JoystickMoved event

    if (!pPreferences->m_joy_enabled || joyMoved->joystickId != m_current_joystick)
        return;

    m_axis_positions[static_cast<std::size_t>(joyMoved->axis)] = joyMoved->position;
    Refresh_Directions();
}

void Joystick::Stop_Rumble()
{
    m_rumble.Close();
}

void Joystick::Rumble(std::uint16_t low, std::uint16_t high, unsigned int milliseconds)
{
    if (!ControllerRumble::Is_Available() || !pPreferences->m_joy_enabled ||
        !pPreferences->m_joy_rumble || m_current_joystick >= sf::Joystick::Count ||
        !sf::Joystick::isConnected(m_current_joystick))
        return;

    const auto selected = sf::Joystick::getIdentification(m_current_joystick);
    for (unsigned int index = 0; index < sf::Joystick::Count; ++index) {
        if (index == m_current_joystick || !sf::Joystick::isConnected(index))
            continue;
        const auto candidate = sf::Joystick::getIdentification(index);
        if (candidate.vendorId == selected.vendorId && candidate.productId == selected.productId) {
            Stop_Rumble();
            return;
        }
    }
    m_rumble.Pulse(selected.vendorId, selected.productId, low, high, milliseconds);
}

void Joystick::Poll_Directions()
{
    m_rumble.Update();
    if (!pPreferences->m_joy_enabled || m_current_joystick >= sf::Joystick::Count ||
        !sf::Joystick::isConnected(m_current_joystick)) {
        m_axis_positions.fill(0.0f);
        Refresh_Directions();
        return;
    }

    // SFML filters small changes out of its event stream. Read the cached
    // positions too so crossing the gameplay dead zone cannot miss a release.
    m_axis_positions = Read_Axes(m_current_joystick);
    Refresh_Directions();
}

Joystick::AxisPositions Joystick::Read_Axes(unsigned int index)
{
    AxisPositions positions{};
    for (std::size_t i = 0; i < positions.size(); ++i) {
        const auto axis = static_cast<sf::Joystick::Axis>(i);
        if (sf::Joystick::hasAxis(index, axis))
            positions[i] = sf::Joystick::getAxisPosition(index, axis);
    }
    return positions;
}

std::pair<int, int> Joystick::Read_Directions(const AxisPositions& positions)
{
    auto read_direction = [&](sf::Joystick::Axis axis, [[maybe_unused]] bool vertical) {
        const auto index = static_cast<std::size_t>(axis);
        if (index >= positions.size()) {
            return 0;
        }

        float position = positions[index];
#ifdef _WIN32
        // Only Windows needs the D-pad Y axis flipped to match the stick.
        if (vertical && axis == sf::Joystick::Axis::PovY) {
            position = -position;
        }
#endif
        const float dead_zone = (axis == sf::Joystick::Axis::PovX || axis == sf::Joystick::Axis::PovY)
            ? Preferences::m_joy_axis_dead_zone_default : pPreferences->m_joy_axis_dead_zone;
        if (position < -dead_zone) {
            return -1;
        }
        if (position > dead_zone) {
            return 1;
        }
        return 0;
    };

    int horizontal = 0;
    int vertical = 0;

    /* Go backwards so as to give the axis number listed first the highest priority
     * Currently that means giving the joystick priority over the directional pad. */
    for (int i = Preferences::NUM_JOYSTICK_AXIS_TYPES - 1; i >= 0; i--) {
        if (const int value = read_direction(pPreferences->m_joy_axis_hor[i], false))
            horizontal = value;
        if (const int value = read_direction(pPreferences->m_joy_axis_ver[i], true))
            vertical = value;
    }
    return {horizontal, vertical};
}

unsigned int Joystick::Read_Actor_Controls(unsigned int index, bool local_partner) const
{
    if ((!local_partner && (!pPreferences->m_joy_enabled || index == m_current_joystick)) ||
        index >= sf::Joystick::Count || !sf::Joystick::isConnected(index))
        return 0;

    auto [horizontal, vertical] = Read_Directions(Read_Axes(index));
#ifdef __APPLE__
    // Correct the local partner after stick and D-pad priority is resolved.
    if (local_partner)
        vertical = -vertical;
#endif
    unsigned int mask = 0;
    if (horizontal != 0)
        mask |= 1u << (horizontal < 0 ? INP_LEFT : INP_RIGHT);
    if (vertical != 0)
        mask |= 1u << (vertical < 0 ? INP_UP : INP_DOWN);

    const auto button_count = sf::Joystick::getButtonCount(index);
    const auto add_button = [&](unsigned int button, InputIdentifier input) {
        if (button < button_count && sf::Joystick::isButtonPressed(index, button))
            mask |= 1u << input;
    };
    add_button(pPreferences->m_joy_button_jump, INP_JUMP);
    add_button(pPreferences->m_joy_button_shoot, INP_SHOOT);
    add_button(pPreferences->m_joy_button_action, INP_ACTION);
    if (local_partner)
        add_button(pPreferences->m_joy_button_item, INP_ITEM);
    return mask;
}

void Joystick::Refresh_Directions()
{
    // Record the old "net" state of the axes
    const bool wasRight = m_right;
    const bool wasLeft = m_left;
    const bool wasUp = m_up;
    const bool wasDown = m_down;
    const auto [horizontal, vertical] = Read_Directions(m_axis_positions);
    m_right = horizontal > 0;
    m_left = horizontal < 0;
    m_up = vertical < 0;
    m_down = vertical > 0;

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

void Joystick::Dispatch_Direction(InputIdentifier direction, bool pressed, sf::Keyboard::Key binding)
{
    switch (Game_Mode) {
    case MODE_LEVEL:
        if (pActive_Level && !pLevel_Player->Uses_Local_Controls() && ((pressed && !gp_game_console->IsVisible()) ||
            (!pressed && !sf::Keyboard::isKeyPressed(binding)))) {
            pActive_Level->Handle_Gameplay_Input(direction, pressed);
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
                const int step = direction == INP_UP ? -1 : 1;
                pMenuCore->Move_Selection(pPreferences->m_joy_reverse_menu ? -step : step);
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

bool Joystick::Handle_Button_Down_Event(const sf::Event& evt)
{
    const sf::Event::JoystickButtonPressed* joyButtonPressed = evt.getIf<sf::Event::JoystickButtonPressed>();
    assert(joyButtonPressed); // Caller in Handle_Input_Global() ensures this is a JoystickButtonPressed event

    // not enabled or opened
    if (!pPreferences->m_joy_enabled || joyButtonPressed->joystickId != m_current_joystick) {
        return false;
    }

    const auto button = joyButtonPressed->button;
    switch (Game_Mode) {
    case MODE_LEVEL:
        return pActive_Level && !pLevel_Player->Uses_Local_Controls() && pActive_Level->Joy_Button_Down(button);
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

bool Joystick::Handle_Button_Up_Event(const sf::Event& evt)
{
    const sf::Event::JoystickButtonReleased* joyButtonReleased = evt.getIf<sf::Event::JoystickButtonReleased>();
    assert(joyButtonReleased); // Caller in Handle_Input_Global() ensures this is a JoystickButtonReleased event

    // not enabled or opened
    if (!pPreferences->m_joy_enabled || joyButtonReleased->joystickId != m_current_joystick) {
        return false;
    }

    const auto button = joyButtonReleased->button;
    switch (Game_Mode) {
    case MODE_LEVEL:
        return pActive_Level && !pLevel_Player->Uses_Local_Controls() && pActive_Level->Joy_Button_Up(button);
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

std::string Joystick::Get_Name(void) const
{
    return sf::Joystick::getIdentification(m_current_joystick).name;
}

vector<std::string> Joystick::Get_Names(void) const
{
    vector<std::string> names;

    // joystick names
    for (unsigned int i = 0; i < m_num_joysticks; i++) {
        names.push_back(sf::Joystick::getIdentification(i).name);
    }

    return names;
}

bool Joystick::Button(unsigned int num)
{
    if (pPreferences->m_joy_enabled && sf::Joystick::isButtonPressed(m_current_joystick, num)) {
        return true;
    }

    return false;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

Joystick* pJoystick = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
