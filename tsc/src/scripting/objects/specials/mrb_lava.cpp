/***************************************************************************
 * mrb_lava.cpp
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
#include "../../../objects/lava.hpp"
#include "../../../core/sprite_manager.hpp"
#include "../../../level/level.hpp"
#include "mrb_lava.hpp"

/**
 * Class: Lava
 *
 * Parent: L<MovingSprite>
 *
 * I<Lava> makes any enemy and Alex immediately and instantly die.
 */

using namespace TSC;
using namespace TSC::Scripting;


/**
 * Method: Lava::new
 *
 *   new() → a_lava
 *
 * Creates a new piece of lava.
 *
 * =head4 Return value
 *
 * The newly created instance.
 */
static mrb_value Initialize(mrb_state* p_state, mrb_value self)
{
    Lava* p_lava = new Lava(Get_Script_Sprite_Manager(p_state));
    DATA_PTR(self) = p_lava;
    DATA_TYPE(self) = &rtTSC_Scriptable;

    // This is a generated object
    p_lava->Set_Spawned(true);

    // Let TSC manage the memory
    Add_Script_Sprite(p_state, self, p_lava);

    return self;
}

void TSC::Scripting::Init_Lava(mrb_state* p_state)
{
    struct RClass* p_rcLava = mrb_define_class(p_state, "Lava", mrb_class_get(p_state, "MovingSprite"));
    MRB_SET_INSTANCE_TT(p_rcLava, MRB_TT_DATA);

    mrb_define_method(p_state, p_rcLava, "initialize", Initialize, MRB_ARGS_NONE());
}
