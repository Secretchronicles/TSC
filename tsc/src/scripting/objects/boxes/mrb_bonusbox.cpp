/***************************************************************************
 * mrb_bonusbox.cpp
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
#include "mrb_bonusbox.hpp"
#include "../../../objects/bonusbox.hpp"
#include "../../../level/level.hpp"
#include "../../../core/sprite_manager.hpp"
#include "mrb_box.hpp"

/**
 * Class: BonusBox
 *
 * Parent L<Box>
 *
 * I<Bonus Boxes> contain powerups (or just look like
 * that).
 */

using namespace TSC;
using namespace TSC::Scripting;


/**
 * Method: BonusBox::new
 *
 *   new() → a_bonus_box
 *
 * Creates a new BonusBox with the default values.
 */
static mrb_value Initialize(mrb_state* p_state, mrb_value self)
{
    BonusBox* p_box = new BonusBox(Get_Script_Sprite_Manager(p_state));
    DATA_PTR(self) = p_box;
    DATA_TYPE(self) = &rtTSC_Scriptable;

    // This is a generated object
    p_box->Set_Spawned(true);

    // Let TSC manage the memory
    Add_Script_Sprite(p_state, self, p_box);

    return self;
}

/**
 * Method: BonusBox#bonus_type=
 *
 *   bonus_type=( type ) → type
 *
 * Specify the bonus box’ type.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [type]
 *
 * The bonus box’ new type. One of the following symbols:
 *
 * =over
 *
 * =item [empty] See I<undefined>.
 *
 * =item [fireplant] Box containing a fireplant if Alex is big, a red mushroom otherwise.
 *
 * =item [jewel] Box containing a jewel. Specify the color via L<#goldcolor=>.
 *
 * =item [mushroom_default] Box containing the normal red mushroom.
 *
 * =item [mushroom_blue] Box containing the blue ice mushroom if Alex is big, a red mushroom otherwise.
 *
 * =item [mushroom_ghost] Box containing a ghost mushroom.
 *
 * =item [mushroom_live_1] Box containing a 1-up mushroom.
 *
 * =item [mushroom_poison] Box containing a poison mushroom</dd>
 *
 * =item [mushroom_red] See I<mushroom_default>.
 *
 * =item [lemon] Box containing a lemon.
 *
 * =item [undefined] Empty box.
 *
 * =back
 *
 * =back
 */
static mrb_value Set_Bonus_Type(mrb_state* p_state, mrb_value self)
{
    mrb_sym type;
    mrb_get_args(p_state, "n", &type);
    std::string typestr(mrb_sym2name(p_state, type));

    SpriteType bonustype;
    if (typestr == "undefined" || typestr == "empty")
        bonustype = TYPE_UNDEFINED;
    else if (typestr == "mushroom_default" || typestr == "mushroom_red")
        bonustype = TYPE_BERRY_GROWTH;
    else if (typestr == "fireplant")
        bonustype = TYPE_FIREPLANT;
    else if (typestr == "mushroom_blue")
        bonustype = TYPE_BERRY_ICE;
    else if (typestr == "mushroom_ghost")
        bonustype = TYPE_BERRY_GHOST;
    else if (typestr == "mushroom_live_1")
        bonustype = TYPE_BERRY_LIFE;
    else if (typestr == "lemon")
        bonustype = TYPE_LEMON;
    else if (typestr == "jewel" || typestr == "goldpiece")
        bonustype = TYPE_JEWEL;
    else if (typestr == "mushroom_poison")
        bonustype = TYPE_BERRY_POISON;
    else {
        mrb_raisef(p_state, MRB_ARGUMENT_ERROR(p_state), "Invalid bonus box type %s", typestr.c_str());
        return mrb_nil_value(); // Not reached
    }

    BonusBox* p_box = Get_Data_Ptr<BonusBox>(p_state, self);
    p_box->Set_Bonus_Type(bonustype);

    return mrb_nil_value();
}

/**
 * Method: BonusBox#bonus_type
 *
 *   bonus_type() → a_symbol
 *
 * Return the box’ current bonus type.
 */
static mrb_value Get_Bonus_Type(mrb_state* p_state, mrb_value self)
{
    BonusBox* p_box = Get_Data_Ptr<BonusBox>(p_state, self);
    switch (p_box->box_type) {
    case TYPE_UNDEFINED:
        return str2sym(p_state, "undefined");
    case TYPE_BERRY_GROWTH:
        return str2sym(p_state, "mushroom_default");
    case TYPE_FIREPLANT:
        return str2sym(p_state, "fireplant");
    case TYPE_BERRY_ICE:
        return str2sym(p_state, "mushroom_blue");
    case TYPE_BERRY_GHOST:
        return str2sym(p_state, "mushroom_ghost");
    case TYPE_BERRY_LIFE:
        return str2sym(p_state, "mushroom_live_1");
    case TYPE_LEMON:
        return str2sym(p_state, "lemon");
    case TYPE_JEWEL:
        // Keep the symbol returned to existing Ruby scripts stable.
        return str2sym(p_state, "goldpiece");
    case TYPE_BERRY_POISON:
        return str2sym(p_state, "mushroom_poison");
    default:
        return mrb_nil_value();
    }
}

/**
 * Method: BonusBox#force_best_item=
 *
 *   force_best_item=( bool ) → bool
 *
 * With regard to L<#bonus_type=>, force always the best possible
 * item to come out of the box, regardless of Alex’s state.
 * That is, if you set L<#bonus_type=> to C<:mushroom_blue>, and
 * Alex is small, AND you set this option, the box will
 * spit out a blue mushroom nevertheless.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [bool] Whether or not to force the best item.
 *
 * =back
 */
static mrb_value Set_Force_Best_Item(mrb_state* p_state, mrb_value self)
{
    mrb_bool force;
    mrb_get_args(p_state, "b", &force);

    BonusBox* p_box = Get_Data_Ptr<BonusBox>(p_state, self);
    p_box->Set_Force_Best_Item(force);

    return mrb_bool_value(force);
}

/**
 * Method: BonusBox#force_best_item?
 *
 *   force_best_item?() → true or false
 *
 * Returns C<true> if this box always contains the best
 * possible item, C<false> otherwise.
 */
static mrb_value Does_Force_Best_Item(mrb_state* p_state, mrb_value self)
{
    BonusBox* p_box = Get_Data_Ptr<BonusBox>(p_state, self);
    return mrb_bool_value(p_box->m_force_best_item);
}

/**
 * Method: BonusBox#goldcolor=
 *
 *   goldcolor=( color ) → color
 *
 * Specify the color for jewels in the box. Only useful
 * if you set L<#bonus_type> to C<:jewel>.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [color] The jewel color. One of C<default>, C<:blue>, C<:red>.
 *
 * =back
 */
static mrb_value Set_Jewel_Color(mrb_state* p_state, mrb_value self)
{
    mrb_sym color;
    mrb_get_args(p_state, "n", &color);
    std::string colorstr(mrb_sym2name(p_state, color));

    DefaultColor col;
    if (colorstr == "default")
        col = COL_DEFAULT;
    else if (colorstr == "blue" || colorstr == "yellow")
        col = COL_BLUE;
    else if (colorstr == "red")
        col = COL_RED;
    else {
        mrb_raisef(p_state, MRB_ARGUMENT_ERROR(p_state), "Invalid bonus box goldcolor %s", colorstr.c_str());
        return mrb_nil_value();
    }

    BonusBox* p_box = Get_Data_Ptr<BonusBox>(p_state, self);
    p_box->Set_Jewel_Color(col);

    return mrb_symbol_value(color);
}

/**
 * Method: BonusBox#goldcolor
 *
 *   goldcolor() → a_symbol or nil
 *
 * Returns the color for jewels in this box, or C<nil> when the box
 * contains another item. See L<#goldcolor=> for possible colors.
 */
static mrb_value Get_Jewel_Color(mrb_state* p_state, mrb_value self)
{
    BonusBox* p_box = Get_Data_Ptr<BonusBox>(p_state, self);
    const auto color = p_box->Get_Jewel_Color();
    if (!color)
        return mrb_nil_value();

    switch (*color) {
    case COL_DEFAULT:
        return str2sym(p_state, "default");
    case COL_BLUE:
        return str2sym(p_state, "blue");
    case COL_RED:
        return str2sym(p_state, "red");
    default:
        return mrb_nil_value();
    }
}

void TSC::Scripting::Init_BonusBox(mrb_state* p_state)
{
    struct RClass* p_rcBonus_Box = mrb_define_class(p_state, "BonusBox", mrb_class_get(p_state, "Box"));
    MRB_SET_INSTANCE_TT(p_rcBonus_Box, MRB_TT_DATA);

    mrb_define_method(p_state, p_rcBonus_Box, "initialize", Initialize, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcBonus_Box, "bonus_type=", Set_Bonus_Type, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcBonus_Box, "bonus_type", Get_Bonus_Type, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcBonus_Box, "force_best_item=", Set_Force_Best_Item, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcBonus_Box, "force_best_item?", Does_Force_Best_Item, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcBonus_Box, "goldcolor=", Set_Jewel_Color, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcBonus_Box, "goldcolor", Get_Jewel_Color, MRB_ARGS_NONE());
}
