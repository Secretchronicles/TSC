/***************************************************************************
 * mrb_input.cpp
 *
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "../../events/event.hpp"
#include "../../../input/keyboard.hpp"
#include "../../../input/joystick.hpp"
#include "../../../user/preferences.hpp"
#include "../../../core/i18n.hpp"
#include "../../../core/property_helper.hpp"
#include "../mrb_eventable.hpp"
#include "mrb_input.hpp"

/**
 * Class: InputClass
 *
 * The sole instance of this class is the C<Input> singleton which allows
 * you to register for input events and show the player's bindings.
 *
 * =head2 Events
 *
 * =over
 *
 * =item [Key_Down]
 *
 * Triggered when the player presses one of the TSC-relevant keys,
 * e.g. the action or jump key. The event handler gets passed the name
 * of the key in question as a string, i.e. "action", "jump",
 * etc. Instead of listing all possible keys here I encourage you to
 * register for the event and print out the handler’s argument in the
 * console.
 *
 * The event is also fired for joystick input.
 *
 * =back
 */

using namespace TSC;
using namespace TSC::Scripting;


/***************************************
 * Events
 ***************************************/

MRUBY_IMPLEMENT_EVENT(key_down);

/***************************************
 * Methods
 ***************************************/

static mrb_value Initialize(mrb_state* p_state,  mrb_value self)
{
    mrb_raise(p_state, MRB_NOTIMP_ERROR(p_state), "Cannot create instances of this class.");
    return self; // Not reached
}

/**
 * Method: InputClass#control_hint
 *
 *   control_hint(action) → a_string
 *
 * Return the configured keyboard key and, when a controller is connected
 * and enabled, the corresponding controller direction or button.
 * Supported actions are C<:up>, C<:down>, C<:jump>, and C<:action>.
 * The action button is also used to run.
 */
static mrb_value Control_Hint(mrb_state* p_state, mrb_value self)
{
    mrb_sym action;
    mrb_get_args(p_state, "n", &action);
    const std::string name(mrb_sym2name(p_state, action));
    const bool controller = pPreferences->m_joy_enabled
        && sf::Joystick::isConnected(pJoystick->m_current_joystick);
    sf::Keyboard::Key key;
    std::string controller_hint;

    if (name == "up") {
        key = pPreferences->m_key_up;
        controller_hint = _("joystick up");
    }
    else if (name == "down") {
        key = pPreferences->m_key_down;
        controller_hint = _("joystick down");
    }
    else if (name == "jump" || name == "action") {
        const bool jump = name == "jump";
        key = jump ? pPreferences->m_key_jump : pPreferences->m_key_action;
        const unsigned int button = jump ? pPreferences->m_joy_button_jump : pPreferences->m_joy_button_action;
        if (controller && button < sf::Joystick::getButtonCount(pJoystick->m_current_joystick)) {
            controller_hint = _("joystick button") + std::string(" ") + std::to_string(button);
        }
    }
    else {
        mrb_raisef(p_state, MRB_ARGUMENT_ERROR(p_state), "Unknown control action %s", name.c_str());
        return mrb_nil_value();
    }

    std::string hint = Get_SFML_Key_Name(key);
    if (controller && !controller_hint.empty()) {
        hint += " / " + controller_hint;
    }
    return mrb_str_new(p_state, hint.data(), hint.size());
}

/***************************************
 * Binding
 ***************************************/

void TSC::Scripting::Init_Input(mrb_state* p_state)
{
    struct RClass* p_rcInput = mrb_define_class(p_state, "InputClass", p_state->object_class);
    mrb_include_module(p_state, p_rcInput, mrb_module_get(p_state, "Eventable"));
    MRB_SET_INSTANCE_TT(p_rcInput, MRB_TT_DATA);

    // Make the Input constant the only instance of InputClass
    mrb_define_const(p_state, p_state->object_class, "Input", pKeyboard->Create_MRuby_Object(p_state));

    // Methods
    mrb_define_method(p_state, p_rcInput, "initialize", Initialize, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcInput, "control_hint", Control_Hint, MRB_ARGS_REQ(1));

    // Event handlers
    mrb_define_method(p_state, p_rcInput, "on_key_down", MRUBY_EVENT_HANDLER(key_down), MRB_ARGS_NONE());
}
