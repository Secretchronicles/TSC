/***************************************************************************
 * touch_event.cpp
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

#include "touch_event.hpp"
#include "../objects/mrb_uids.hpp"
#include "../../objects/sprite.hpp"
#include "../../core/sprite_manager.hpp"
#include "../../level/level.hpp"

using namespace TSC;
using namespace TSC::Scripting;

TouchEvent::TouchEvent(Sprite* p_collided)
{
    mp_collided = p_collided;
}

std::string TouchEvent::Event_Name()
{
    return "touch";
}

Sprite* TouchEvent::Get_Collided()
{
    return mp_collided;
}

void TouchEvent::Run_MRuby_Callback(MRubyInterpreter* p_mruby, mrb_value callback)
{
    mrb_state* p_state = p_mruby->Get_MRuby_State();

    // The scene player has the reserved Ruby UID 0 even if its native UID differs.
    auto* level = p_mruby->Get_Level();
    const auto uid = level && level->Get_Sprite_Manager()->Get_Scene_Player() == mp_collided
        ? 0 : mp_collided->m_uid;
    // Use the UIDS cache to keep the colliding sprite's Ruby identity.
    mrb_value rcollided = mrb_funcall(p_state,
                                      mrb_obj_value(mrb_module_get(p_mruby->Get_MRuby_State(), "UIDS")),
                                      "[]",
                                      1,
                                      mrb_fixnum_value(uid));
    // Pass it to the callback
    mrb_funcall(p_state, callback, "call", 1, rcollided);
}
