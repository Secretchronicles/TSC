/***************************************************************************
 * mrb_level_player.cpp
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

#include "mrb_level_player.hpp"
#include "../sprites/mrb_moving_sprite.hpp"
#include "../../../level/level_player.hpp"
#include "../../../level/level.hpp"
#include "../../../gui/hud.hpp"
#include "../../events/event.hpp"
#include "../../../core/global_basic.hpp"

using namespace TSC;
using namespace TSC::Scripting;
using namespace std;

/**
 * Class: LevelPlayer
 * Parent: L<MovingSprite>
 *
 * The constant C<Player> represents the primary Alex. Additional player
 * objects can be created with C<Level.spawn_player>. This class lets
 * scripts inspect and control each player object.
 *
 * This class’ documentation uses two words that you’re better off not
 * mixing up:
 *
 * =over
 *
 * =item [Alex (or just "the level player")] The
 * sprite of Alex walking around and jumping on enemies.
 *
 * =item [Player]
 * The actual user sitting in front of some kind of monitor. Don’t
 * confuse him with Alex, because a) he will probably get angry, and b)
 * you’ll get funny meanings on sentences like "the player presses the
 * I<jump> key". The only exception to this rule is the C<Player>
 * constant in Mruby, which obviously represents Alex, not the guy
 * playing the game.
 *
 * =back
 *
 * Note that the level player is just a normal sprite all its way up
 * through the class hierarchy. So be sure to check the superclasses’
 * methods if you don’t find what you’re looking for here.
 *
 * =head2 Events
 *
 * =over
 *
 * =item [Die]
 *
 * This event gets fired immediately before Alex is killed by the
 * the game logic. If you call L<#veto_death> from this event handler,
 * the player will not die, but note it is your responsibility to
 * ensure something useful happens. Especially note that Alex
 * would fall down eternally if he dies on the level lower edge
 * and you veto the death (you can check for this using the position
 * information of the player). This event is B<not> emitted when
 * Omega mode or invincibility rescues Alex.
 *
 * =item [Downgrade]
 *
 * Whenever Alex gets hit (but not killed), this event is triggered.
 * The event handler gets passed Alex’s current downgrade count
 * (which is always 1) and Alex’s maximum downgrade count (which
 * is always 2). As you can see, the arguments passed are not really
 * useful and are just there for symmetry with some enemies’
 * I<Downgrade> event handlers.
 *
 * =item [Type_change]
 *
 * Called after Alex changes form, with his old and new type symbols.
 * Temporary powers that do not change Alex's form do not fire this event.
 *
 * =item [Jewel_100]
 *
 * After Alex has collected 100 jewels, this event is triggered. The
 * event handler isn’t passed anything, but note that it is highly
 * discouraged to alter Alex’s amount of jewels from within the event
 * handler; this may lead to unexpected behaviour such as Alex having
 * more than 100 jewels after all operations regarding the amount of
 * jewels have finished or even endless loops as altering the jewel
 * amount may cause subsequent events of this type to be triggered.
 *
 * =item [Jump]
 *
 * This event is issued when the Alex does a valid jump, i.e. the
 * player presses the I<Jump> key and Alex is currently in a state that
 * actually allows him to jump. The event is triggered immediately
 * before starting the jump.
 *
 * =item [Shoot]
 *
 * Fired when Alex executes a valid shoot, either fireball or
 * iceball. As with the I<Jump> event, this is only triggered when the
 * player presses the I<Shoot> key and Alex is currently in a state
 * that allows him to shoot. Likewise, the event is triggered just
 * prior to the actual shot. The event handler gets passed either the
 * string C<"ice"> when the player fired an iceball, or C<"fire"> when it
 * was a fireball.
 *
 * =back
 */

/***************************************
 * Events
 ***************************************/

MRUBY_IMPLEMENT_EVENT(jewel_100);
MRUBY_IMPLEMENT_EVENT(downgrade);
MRUBY_IMPLEMENT_EVENT(type_change);
MRUBY_IMPLEMENT_EVENT(die);
MRUBY_IMPLEMENT_EVENT(jump);
MRUBY_IMPLEMENT_EVENT(shoot);

/***************************************
 * Methods
 ***************************************/

/**
 * Method: LevelPlayer#jump
 *
 *   jump( [ deaccel ] )
 *
 * Makes Alex jump.
 *
 * =head4 Parameter
 *
 * =over
 *
 * =item [deaccel]
 * Negative acceleration to apply, i.e. defines how high Alex will
 * jump. Note that this isn’t necessarily the height in pixels as the
 * force of gravity will be applied to the value while jumping.
 *
 * =back
 */
static mrb_value Jump(mrb_state* p_state,  mrb_value self)
{
    mrb_int deaccel = -1;
    mrb_get_args(p_state, "|i", &deaccel);

    auto* player = Get_Data_Ptr<LevelPlayer>(p_state, self);
    if (deaccel > 0)
        player->Start_Jump(deaccel);
    else
        player->Start_Jump();

    return mrb_nil_value();
}

static mrb_value Type_Symbol(mrb_state* p_state, AlexType type)
{
    switch (type) {
    case ALEX_DEAD:
        return str2sym(p_state, "dead");
    case ALEX_SMALL:
        return str2sym(p_state, "small");
    case ALEX_BIG:
        return str2sym(p_state, "big");
    case ALEX_FIRE:
        return str2sym(p_state, "fire");
    case ALEX_ICE:
        return str2sym(p_state, "ice");
    case ALEX_CAPE:
        return str2sym(p_state, "cape");
    case ALEX_GHOST:
        return str2sym(p_state, "ghost");
    default:
        std::cerr << "Warning: Invalid Alex state: " << type << std::endl;
        return mrb_nil_value();
    }
}

namespace {

class PlayerTypeChangeEvent final : public Event {
public:
    PlayerTypeChangeEvent(AlexType previous, AlexType current)
        : m_previous(previous), m_current(current) {}
    std::string Event_Name() override { return "type_change"; }

protected:
    void Run_MRuby_Callback(MRubyInterpreter* interpreter, mrb_value callback) override
    {
        auto* state = interpreter->Get_MRuby_State();
        mrb_funcall(state, callback, "call", 2, Type_Symbol(state, m_previous),
                    Type_Symbol(state, m_current));
    }

private:
    AlexType m_previous;
    AlexType m_current;
};

} // namespace

void LevelPlayer::Notify_Type_Change(AlexType previous)
{
    if (previous == m_alex_type || m_notifying_type_change)
        return;

    m_notifying_type_change = true;
    PlayerTypeChangeEvent event(previous, m_alex_type);
    event.Fire(*this);
    m_notifying_type_change = false;
}

/**
 * Method: LevelPlayer#type
 *
 *   type() → a_symbol or nil
 *
 * Returns Alex’s current type. See L<#type=> for a list of
 * possible symbols to be returned. Returns nil if Alex’s state can’t
 * be detected for some reason (and prints a warning on stderr).
 */
static mrb_value Get_Type(mrb_state* state, mrb_value self)
{
    return Type_Symbol(state, Get_Data_Ptr<LevelPlayer>(state, self)->m_alex_type);
}

/**
 * Method: LevelPlayer#type=
 *
 *   type=(type)
 *
 * Forcibly applies a powerup/powerdown to the level player. Note this method
 * bypasses any Alex state checks, i.e. you can directly apply C<:ice> to
 * small Alex or force Fire Alex back to Normal Big Alex by applying
 * C<:big>. This check bypassing is the reason why you shouldn’t use this
 * method for downgrading or killing the player; there might however be
 * situations in which calling this method is more appropriate.
 *
 * Using this method never affects the rescue item (that one shown on top
 * of the screen in the box).
 *
 * =head4 Parameter
 *
 * =over
 *
 * =item [type]
 *
 * The powerup or powerdown to apply. One of the following symbols:
 *
 * =over
 *
 * =item [C<:dead>] Please use the L<#kill> method instead.
 *
 * =item [C<:small>] Please use the L<MovingSprite#downgrade> method instead.
 *
 * =item [C<:big>] Apply the normal mushroom.
 *
 * =item [C<:fire>] Apply the fireplant.
 *
 * =item [C<:ice>] Apply the ice mushroom.
 *
 * =item [C<:cape>] Apply the Wind charm flight form.
 * =item [C<:ghost>] Apply the ghost mushroom.
 *
 * =back
 *
 * Specifying an invalid type causes an error.
 *
 * =back
 *
 */
static mrb_value Set_Type(mrb_state* p_state,  mrb_value self)
{
    mrb_sym sym;
    mrb_get_args(p_state, "n", &sym);
    const char* typestr = mrb_sym2name(p_state, sym);
    AlexType type;

    if (strcmp(typestr, "dead") == 0)
        type = ALEX_DEAD;
    else if (strcmp(typestr, "small") == 0)
        type = ALEX_SMALL;
    else if (strcmp(typestr, "big") == 0)
        type = ALEX_BIG;
    else if (strcmp(typestr, "fire") == 0)
        type = ALEX_FIRE;
    else if (strcmp(typestr, "ice") == 0)
        type = ALEX_ICE;
    else if (strcmp(typestr, "cape") == 0)
        type = ALEX_CAPE;
    else if (strcmp(typestr, "ghost") == 0)
        type = ALEX_GHOST;
    else {
        mrb_raisef(p_state, MRB_ARGUMENT_ERROR(p_state), "Invalid Alex type '%s'.", typestr);
        return mrb_nil_value();
    }

    Get_Data_Ptr<LevelPlayer>(p_state, self)->Set_Type(type);
    return mrb_symbol_value(sym);
}

/**
 * Method: LevelPlayer#points
 *
 *   points() → an_integer
 *
 * Returns the number of points the player currently has.
 */
static mrb_value Get_Points(mrb_state* p_state,  mrb_value self)
{
    return mrb_fixnum_value(gp_hud->Get_Points());
}

/**
 * Method: LevelPlayer#points=
 *
 *   points=(points)
 *
 * Reset the player’s points to the given value. You probably don’t want
 * to do this.
 */
static mrb_value Set_Points(mrb_state* p_state,  mrb_value self)
{
    mrb_int points;
    mrb_get_args(p_state, "i", &points);

    gp_hud->Set_Points(points);
    return mrb_fixnum_value(points);
}

/**
 * Method: LevelPlayer#add_points
 *
 *   add_points( points ) → an_integer
 *
 * Adds more points to the amount of points the player already has.
 *
 * =head4 Parameter
 *
 * =over
 *
 * =item [points] The number of points to add.
 *
 * =back
 *
 * =head4 Return value
 *
 * The new number of points.
 */
static mrb_value Add_Points(mrb_state* p_state,  mrb_value self)
{
    mrb_int points;
    mrb_get_args(p_state, "i", &points);

    /* X and Y positions, multipliers, etc. are intended to be used
     * with enemies, not direct point increasing, so I don’t provide
     * MRuby bindings for those parameters here. */
    gp_hud->Add_Points(points);
    return mrb_fixnum_value(gp_hud->Get_Points());
}


/**
 * Method: LevelPlayer#kill
 *
 *   kill()
 *
 * Forcibly kill the level player. This method kills Alex
 * regardless of being big, fire, etc, but still honours
 * star and other invincibility effects. If you urgently
 * want to kill Alex despite of those, use L<#kill!>.
 */
static mrb_value Kill(mrb_state* p_state, mrb_value self)
{
    Get_Data_Ptr<LevelPlayer>(p_state, self)->DownGrade_Player(true, true);
    return mrb_nil_value();
}

/**
 * Method: LevelPlayer#kill!
 *
 *   kill!()
 *
 * Like L<#kill>, but also ignore any invincibility status that
 * Alex may be in. That is, even kill Alex if he has just been
 * hurt and is thus invincible or despite star being in effect.
 */
static mrb_value Forced_Kill(mrb_state* p_state, mrb_value self)
{
    Get_Data_Ptr<LevelPlayer>(p_state, self)->DownGrade_Player(true, true, true);
    return mrb_nil_value();
}

/**
 * Method: LevelPlayer#jewels
 *
 *   jewels() → an_integer
 *
 * The current amount of jewels Alex has collected so
 * far. This is always smaller than 100.
 */
static mrb_value Get_Jewels(mrb_state* p_state,  mrb_value self)
{
    return mrb_fixnum_value(gp_hud->Get_Jewels());
}

/**
 * Method: LevelPlayer#jewels=
 *
 *   jewels=(num)
 *
 * Reset the number of collected jewels to the given
 * value. If you set a value greater than 100, a C<Jewel_100> event is
 * triggered.
 *
 * =head4 Parameter
 *
 * =over
 *
 * =item [num]
 * The new number of jewels. This value obeys the same
 * 100-rule as the parameter to L<#add_jewels>.
 *
 * =back
 */
static mrb_value Set_Gold(mrb_state* p_state,  mrb_value self)
{
    mrb_int jewels;
    mrb_get_args(p_state, "i", &jewels);

    gp_hud->Set_Jewels(jewels, Get_Data_Ptr<LevelPlayer>(p_state, self));
    return mrb_fixnum_value(jewels);
}

/**
 * Method: LevelPlayer#add_jewels
 *
 *   add_jewels(num)    → an_integer
 *
 * Add to the player’s current amount of jewels. If the number of
 * jewels passes 100, a C<Jewel_100> event is triggered.
 *
 * =head4 Parameter
 *
 * =over
 *
 * =item [num]
 *
 * The number of jewels to add. If Alex’s resulting
 * amount of jewels (i.e. the current amount plus C<num>)
 * is greater than 99, Alex gains a life and 100 is subtracted
 * from the resulting amount. This process is repeated until the total
 * resulting amount of jewels is not greater than 99.
 *
 * =back
 *
 * =head4 Return value
 *
 * The new amount of jewels (after the 100-rule described
 * above has been applied as often as necessary).
 */
static mrb_value Add_Jewels(mrb_state* p_state,  mrb_value self)
{
    mrb_int jewels;
    mrb_get_args(p_state, "i", &jewels);

    gp_hud->Add_Jewels(jewels, Get_Data_Ptr<LevelPlayer>(p_state, self));
    return mrb_fixnum_value(gp_hud->Get_Jewels());
}

/**
 * Method: LevelPlayer#lives
 *
 *   lives() → an_integer
 *
 * Returns the number of lives the player has. Note this may
 * be zero.
 */
static mrb_value Get_Lives(mrb_state* p_state,  mrb_value self)
{
    return mrb_fixnum_value(gp_hud->Get_Lives());
}

/**
 * Method: LevelPlayer#lives=
 *
 *   lives=(lives)
 *
 * Reset Alex’s number of lives to the given value.
 *
 * =head4 Parameter
 *
 * =over
 *
 * =item [lives]
 * The new number of lives. This number may be negative, but note that
 * setting lives to 0 or less doesn’t kill the player immediately as
 * this number is only checked when the player gets killed by some other
 * force.
 *
 * =back
 */
static mrb_value Set_Lives(mrb_state* p_state,  mrb_value self)
{
    mrb_int lives;
    mrb_get_args(p_state, "i", &lives);

    gp_hud->Set_Lives(lives);

    return mrb_fixnum_value(lives);
}


/**
 * Method: LevelPlayer#add_lives
 *
 *   add_lives( lives ) → an_integer
 *
 * Add to the player’s current number of lives.
 *
 * =head4 Parameter
 *
 * =over
 *
 * =item [lives]
 * The lives to add. This number may be negative, but note that setting
 * lives to 0 or less doesn’t kill the player immediately as this
 * number is only checked when the player gets killed by some other
 * force.
 *
 * =back
 *
 * =head4 Return value
 *
 * The number of lives Alex now has.
 */
static mrb_value Add_Lives(mrb_state* p_state, mrb_value self)
{
    mrb_int lives;
    mrb_get_args(p_state, "i", &lives);

    gp_hud->Add_Lives(lives);
    return mrb_fixnum_value(gp_hud->Get_Lives());
}

/**
 * Method: LevelPlayer#swimming?
 *
 *   swimming?() → true or false
 *
 * Return whether this player is swimming.
 */

/**
 * Method: LevelPlayer#invincible?
 *
 *   invincible?() → true or false
 *
 * Checks whether Alex currently cannot be defeated. This
 * usually means star is in effect.
 */
static mrb_value Is_Invincible(mrb_state* p_state, mrb_value self)
{
    if (Get_Data_Ptr<LevelPlayer>(p_state, self)->m_invincible >= 0.1f)
        return mrb_true_value();
    else
        return mrb_false_value();
}

/**
 * Method: LevelPlayer#release_item
 *
 *   release_item()
 *
 * If Alex currently carries something (shell), he will drop it.
 * Otherwise does nothing.
 */
static mrb_value Release_Item(mrb_state* p_state, mrb_value self)
{
    Get_Data_Ptr<LevelPlayer>(p_state, self)->Release_Item();
    return mrb_nil_value();
}

/**
 * Method: LevelPlayer#veto_death
 *
 *   veto_death()
 *
 * This method is only useful to call inside a C<Die> event handler,
 * in which case it causes the game to not kill Alex although all
 * logical conditions for killing him are fulfilled. The veto
 * only affects this one death case the event was emitted for.
 *
 * Calling this method outside of the C<Die> event handler has no
 * effect.
 */
static mrb_value Veto_Death(mrb_state* p_state, mrb_value self)
{
    Get_Data_Ptr<LevelPlayer>(p_state, self)->m_veto_die = true;
    return mrb_nil_value();
}

/***************************************
 * Entry point
 ***************************************/

void TSC::Scripting::Init_Level_Player(mrb_state* p_state)
{
    struct RClass* p_rcLevel_Player = mrb_define_class(p_state, "LevelPlayer", mrb_class_get(p_state, "MovingSprite"));
    MRB_SET_INSTANCE_TT(p_rcLevel_Player, MRB_TT_DATA);

    // Expose the primary player through the familiar Player constant.
    mrb_define_const(p_state, p_state->object_class, "Player", pLevel_Player->Create_MRuby_Object(p_state));

    // New player objects are created through Level.spawn_player.
    mrb_undef_class_method(p_state, p_rcLevel_Player, "new");

    // Normal methods
    mrb_define_method(p_state, p_rcLevel_Player, "type", Get_Type, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel_Player, "jump", Jump, MRB_ARGS_OPT(1));
    mrb_define_method(p_state, p_rcLevel_Player, "type=", Set_Type, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel_Player, "points", Get_Points, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel_Player, "points=", Set_Points, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel_Player, "add_points", Add_Points, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel_Player, "kill", Kill, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel_Player, "kill!", Forced_Kill, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel_Player, "jewels", Get_Jewels, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel_Player, "jewels=", Set_Gold, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel_Player, "add_jewels", Add_Jewels, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel_Player, "lives", Get_Lives, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel_Player, "lives=", Set_Lives, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel_Player, "add_lives", Add_Lives, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel_Player, "swimming?", [](mrb_state* state, mrb_value self) {
        return mrb_bool_value(Get_Data_Ptr<LevelPlayer>(state, self)->Is_Swimming());
    }, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel_Player, "invincible?", Is_Invincible, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel_Player, "release_item", Release_Item, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel_Player, "veto_death", Veto_Death, MRB_ARGS_NONE());

    // Event handlers
    mrb_define_method(p_state, p_rcLevel_Player, "on_jewel_100", MRUBY_EVENT_HANDLER(jewel_100), MRB_ARGS_BLOCK());
    mrb_define_method(p_state, p_rcLevel_Player, "on_downgrade", MRUBY_EVENT_HANDLER(downgrade), MRB_ARGS_BLOCK());
    mrb_define_method(p_state, p_rcLevel_Player, "on_die", MRUBY_EVENT_HANDLER(die), MRB_ARGS_BLOCK());
    mrb_define_method(p_state, p_rcLevel_Player, "on_type_change", MRUBY_EVENT_HANDLER(type_change), MRB_ARGS_BLOCK());
    mrb_define_method(p_state, p_rcLevel_Player, "on_jump", MRUBY_EVENT_HANDLER(jump), MRB_ARGS_BLOCK());
    mrb_define_method(p_state, p_rcLevel_Player, "on_shoot", MRUBY_EVENT_HANDLER(shoot), MRB_ARGS_BLOCK());
}
