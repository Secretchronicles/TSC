/***************************************************************************
 * mrb_powerup.cpp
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

#include "mrb_powerup.hpp"
#include "../sprites/mrb_moving_sprite.hpp"
#include "../../../objects/powerups/powerup.hpp"
#include "../../../level/level_player.hpp"
#include "../../events/event.hpp"

/**
 * Class: Powerup
 *
 * Parent: L<MovingSprite>
 *
 * I<Powerups> are goodies (well, or badies) that affect Alex’s
 * state somehow. This class is the baseclass for all powerups.
 *
 * =head2 Events
 *
 * =over
 *
 * =item [Activate]
 *
 * This event is triggered when the powerup is applied to
 * the player. Do not apply other powerups to the player
 * inside the event handler for this, this will cause
 * undefined behaviour.
 *
 * =back
 */

using namespace TSC;
using namespace TSC::Scripting;

MRUBY_IMPLEMENT_EVENT(activate);


static mrb_value Initialize(mrb_state* p_state, mrb_value self)
{
    mrb_raise(p_state, MRB_NOTIMP_ERROR(p_state), "Cannot create instances of this class.");
    return self; // Not reached
}

/**
 * Method: Powerup#activate!
 *
 *   activate!([player])
 *
 * Apply the powerup after firing the C<Activate> event. If omitted,
 * the collector is the primary player attached to the powerup's scene.
 * A supplied C<LevelPlayer> must belong to that same scene.
 */
static mrb_value Activate(mrb_state* p_state, mrb_value self)
{
    auto* powerup = Get_Data_Ptr<PowerUp>(p_state, self);
    mrb_value collector;
    if (mrb_get_args(p_state, "|o", &collector) == 0) {
        powerup->Activate();
        return mrb_nil_value();
    }

    if (!mrb_obj_is_kind_of(p_state, collector, mrb_class_get(p_state, "LevelPlayer")))
        mrb_raise(p_state, MRB_TYPE_ERROR(p_state), "Expected a LevelPlayer");
    auto* player = Get_Data_Ptr<LevelPlayer>(p_state, collector);
    if (!player->m_sprite_manager || player->m_sprite_manager != powerup->m_sprite_manager || player->m_auto_destroy)
        mrb_raise(p_state, MRB_ARGUMENT_ERROR(p_state), "The collector must belong to the powerup's scene");

    powerup->Collect(*player);
    return mrb_nil_value();
}

void TSC::Scripting::Init_Powerup(mrb_state* p_state)
{
    struct RClass* p_rcPowerup = mrb_define_class(p_state, "Powerup", mrb_class_get(p_state, "MovingSprite"));
    MRB_SET_INSTANCE_TT(p_rcPowerup, MRB_TT_DATA);

    mrb_define_method(p_state, p_rcPowerup, "initialize", Initialize, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcPowerup, "activate!", Activate, MRB_ARGS_OPT(1));

    mrb_define_method(p_state, p_rcPowerup, "on_activate", MRUBY_EVENT_HANDLER(activate), MRB_ARGS_BLOCK());
}
