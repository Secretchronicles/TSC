/***************************************************************************
 * mrb_cookie.cpp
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

#include "../mrb_uids.hpp"
#include "mrb_cookie.hpp"
#include "mrb_powerup.hpp"
#include "../../../level/level.hpp"
#include "../../../core/sprite_manager.hpp"
#include "../../../objects/powerups/cookie.hpp"

/**
 * Class: Cookie
 *
 * Parent: L<Powerup>
 *
 * The I<cookie> is a 3-live-up item that is typically used to make
 * the user aware he has successfully reached a particularly
 * hard-to-reach location. Do not overuse it! Use it sparely!
 *
 * Also note that the cookie is immune to gravity — wherever you
 * place it, it will just hang there and not fall down. This
 * facility can be used to innocently hide it behind clouds so
 * it looks like a part of the level background.
 */

using namespace TSC;
using namespace TSC::Scripting;


/**
 * Method: Cookie::new
 *
 *   new() → a_cookie
 *
 * Creates a new cookie powerup with the default values.
 */
static mrb_value Initialize(mrb_state* p_state, mrb_value self)
{
    Cookie* p_cookie = new Cookie(Get_Script_Sprite_Manager(p_state));

    DATA_PTR(self) = p_cookie;
    DATA_TYPE(self) = &rtTSC_Scriptable;

    // This is a generated object
    p_cookie->Set_Spawned(true);

    // Let TSC manage the memory
    Add_Script_Sprite(p_state, self, p_cookie);

    return self;
}

/**
 * Method: Cookie#activate!
 *
 *   activate!([player])
 *
 * Give the cookie to the selected player or the scene's primary player.
 * If the player already has 99 lives, the cookie only awards points.
 */

void TSC::Scripting::Init_Cookie(mrb_state* p_state)
{
    struct RClass* p_rcCookie = mrb_define_class(p_state, "Cookie", mrb_class_get(p_state, "Powerup"));
    MRB_SET_INSTANCE_TT(p_rcCookie, MRB_TT_DATA);

    mrb_define_method(p_state, p_rcCookie, "initialize", Initialize, MRB_ARGS_NONE());
}
