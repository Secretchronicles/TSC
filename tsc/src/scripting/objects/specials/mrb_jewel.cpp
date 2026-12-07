/***************************************************************************
 * mrb_jewel.cpp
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
#include "../../../objects/jewel.hpp"
#include "../../../core/sprite_manager.hpp"
#include "../../../level/level.hpp"
#include "mrb_jewel.hpp"
#include "../sprites/mrb_moving_sprite.hpp"
#include "../../events/event.hpp"

/**
 * Class: Jewel
 *
 * Parent: L<MovingSprite>
 *
 * I<Jewels>.
 *
 * Note that this class describes the jewels you can also
 * directly place via the level editor’s "special" category, i.e.
 * the jewels don’t move. You can employ
 * one of the subclasses to get a different behaviour.
 *
 * =head2 Events
 *
 * =over
 *
 * =item [Activate]
 *
 * This event is fired when the player collects the jewel. Do
 * not change the player’s jewel amount inside an event handler
 * for this event, this will cause undefined behaviour.
 *
 * =back
 */

using namespace TSC;
using namespace TSC::Scripting;


MRUBY_IMPLEMENT_EVENT(activate);

/**
 * Method: Jewel::new
 *
 *   new() → a_jewel
 *
 * Creates a new instance of this class with the default
 * values as per TSC’s internal code.
 */
static mrb_value Initialize(mrb_state* p_state, mrb_value self)
{
    Jewel* p_jewel = new Jewel(Get_Script_Sprite_Manager(p_state));
    DATA_PTR(self) = p_jewel;
    DATA_TYPE(self) = &rtTSC_Scriptable;

    p_jewel->Set_Spawned(true);
    Add_Script_Sprite(p_state, self, p_jewel);

    return self;
}

/**
 * Method: Jewel#gold_color=
 *
 *   gold_color=( sym ) → sym
 *
 * Set the jewel’s color.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [sym]
 *
 * The new jewel color. One of the symbols C<:red> or C<:blue>.
 *
 * =back
 */
static mrb_value Set_Jewel_Color(mrb_state* p_state, mrb_value self)
{
    mrb_sym colsym;
    mrb_get_args(p_state, "n", &colsym);
    std::string colorstr(mrb_sym2name(p_state, colsym));

    DefaultColor col;
    if (colorstr == "blue" || colorstr == "yellow")
        col = COL_BLUE;
    else if (colorstr == "red")
        col = COL_RED;
    else {
        mrb_raisef(p_state, MRB_ARGUMENT_ERROR(p_state), "Invalid jewel color %s", colorstr.c_str());
        return mrb_nil_value(); // Not reached
    }

    Jewel* p_jewel = Get_Data_Ptr<Jewel>(p_state, self);
    p_jewel->Set_Jewel_Color(col);

    return mrb_symbol_value(colsym);
}

/**
 * Method: Jewel#gold_color
 *
 *   gold_color() → a_symbol
 *
 * Returns the jewel’s current color. See L<#gold_color=> for a
 * list of possible return values.
 */
static mrb_value Get_Jewel_Color(mrb_state* p_state, mrb_value self)
{
    Jewel* p_jewel = Get_Data_Ptr<Jewel>(p_state, self);

    switch (p_jewel->m_color_type) {
    case COL_BLUE:
        return str2sym(p_state, "blue");
    case COL_RED:
        return str2sym(p_state, "red");
    default:
        return  mrb_nil_value();
    }
}

/**
 * Method: Jewel#activate
 *
 *   activate()
 *
 * Apply the jewel to the player.
 */
static mrb_value Activate(mrb_state* p_state, mrb_value self)
{
    Jewel* p_jewel = Get_Data_Ptr<Jewel>(p_state, self);
    p_jewel->Activate();
    return mrb_nil_value();
}

void TSC::Scripting::Init_Jewel(mrb_state* p_state)
{
    struct RClass* p_rcJewel = mrb_define_class(p_state, "Jewel", mrb_class_get(p_state, "MovingSprite"));
    MRB_SET_INSTANCE_TT(p_rcJewel, MRB_TT_DATA);

    mrb_define_method(p_state, p_rcJewel, "initialize", Initialize, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcJewel, "gold_color=", Set_Jewel_Color, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcJewel, "gold_color", Get_Jewel_Color, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcJewel, "activate", Activate, MRB_ARGS_NONE());

    mrb_define_method(p_state, p_rcJewel, "on_activate", MRUBY_EVENT_HANDLER(activate), MRB_ARGS_BLOCK());
}
