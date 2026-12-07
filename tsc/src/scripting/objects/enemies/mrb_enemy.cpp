/***************************************************************************
 * mrb_enemy.cpp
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

#include "mrb_enemy.hpp"
#include "../sprites/mrb_moving_sprite.hpp"
#include "../../../enemies/enemy.hpp"
#include "../../../gui/hud.hpp"
#include "../../events/event.hpp"

/**
 * Class: Enemy
 *
 * Parent: L<MovingSprite>
 *
 * I<Enemies> are the little guys that hang around all over the world of
 * TSC and try to hinder you in many different ways. This is the base
 * class for all enemies and defines the methods that are available for
 * every enemy, regardless of its type.
 *
 * Currently, this class is not instanciatable.
 *
 * =head2 Events
 *
 * =over
 *
 * =item [Die]
 *
 * This event gets triggered when the enemy dies. The event handler
 * doesn’t get passed any argument.
 *
 * =back
 */

using namespace TSC;
using namespace TSC::Scripting;

MRUBY_IMPLEMENT_EVENT(die);


static mrb_value Initialize(mrb_state* p_state,  mrb_value self)
{
    mrb_raise(p_state, MRB_NOTIMP_ERROR(p_state), "Cannot create instances of this class.");
    return self; // Not reached
}

/**
 * Method: Enemy#kill!
 *
 *   kill!()
 *
 * Immediately kills this enemy. No points are given to
 * the player (i.e. it is as if the enemy fell into an abyss
 * or something like that).
 *
 * Causes a subsequent I<Die> event.
 *
 * See also: L<#kill_with_points!>.
 */
static mrb_value Kill(mrb_state* p_state,  mrb_value self)
{
    Enemy* p_enemy = Get_Data_Ptr<Enemy>(p_state, self);

    p_enemy->Set_Dead(true);
    return mrb_nil_value();
}

/**
 * Method: Enemy#kill_with_points!
 *
 *   kill_with_points!()
 *
 * Immediately kills this enemy. Points are given to the
 * player. Also plays the dying sound for this enemy.
 *
 * Causes a subsequent I<Die> event.
 *
 * See also: L<#kill!>
 */
static mrb_value Kill_With_Points(mrb_state* p_state,  mrb_value self)
{
    Enemy* p_enemy = Get_Data_Ptr<Enemy>(p_state, self);

    gp_hud->Add_Points(p_enemy->m_kill_points,
                            p_enemy->m_pos_x,
                            p_enemy->m_pos_y - 5.0f);
    pAudio->Play_Sound(p_enemy->m_kill_sound);
    p_enemy->Set_Dead(true);

    return mrb_nil_value();
}

/**
 * Method: Enemy#kill_points
 *
 *   kill_points() → an_integer
 *
 * Returns the number of points the player gains after killing this
 * enemy.
 */
static mrb_value Get_Kill_Points(mrb_state* p_state,  mrb_value self)
{
    Enemy* p_enemy = Get_Data_Ptr<Enemy>(p_state, self);

    return mrb_fixnum_value(p_enemy->m_kill_points);
}

/**
 * Method: Enemy#kill_points=
 *
 *   kill_points=( points )
 *
 * Sets the number of points the player gains after killing this
 * enemy. Note kill points are not applied if the enemy dies due to
 * something else than player interaction, e.g. by falling into an
 * abyss.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [points] Number of points to add.
 *
 * =back
*/
static mrb_value Set_Kill_Points(mrb_state* p_state,  mrb_value self)
{
    Enemy* p_enemy = Get_Data_Ptr<Enemy>(p_state, self);
    mrb_int points;
    mrb_get_args(p_state, "i", &points);
    p_enemy->m_kill_points = points;

    return mrb_fixnum_value(points);
}

/**
 * Method: Enemy#kill_sound
 *
 *   kill_sound() → a_string
 *
 * Returns the filename of the sound to play when the enemy gets killed,
 * relative to the L<sounds/> directory.
 */
static mrb_value Get_Kill_Sound(mrb_state* p_state,  mrb_value self)
{
    Enemy* p_enemy = Get_Data_Ptr<Enemy>(p_state, self);

    return mrb_str_new_cstr(p_state, p_enemy->m_kill_sound.c_str());
}

/**
 * Method: Enemy#kill_sound=
 *
 *   kill_sound=( path )
 *
 * Sets the sound to play when the enemy gets killed.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [path]
 *
 * The path of the sound file to play. Relative to the L<sounds/>
 * directory.
 *
 * =back
*/
static mrb_value Set_Kill_Sound(mrb_state* p_state,  mrb_value self)
{
    Enemy* p_enemy = Get_Data_Ptr<Enemy>(p_state, self);
    char* path;
    mrb_get_args(p_state, "z", &path);
    p_enemy->m_kill_sound = path;

    return mrb_str_new_cstr(p_state, path);
}

/**
 * Method: Enemy#fire_resistant=
 *
 *   fire_resistant=( val )
 *
 * Enables/Disables fire resistance for this enemy.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [val]
 *
 * C<true> to enable the fire resistance, C<false> to disable it.
 *
 * =back
*/
static mrb_value Set_Fire_Resistant(mrb_state* p_state,  mrb_value self)
{
    Enemy* p_enemy = Get_Data_Ptr<Enemy>(p_state, self);
    mrb_value obj;
    mrb_get_args(p_state, "o", &obj);
    p_enemy->m_fire_resistant = mrb_test(obj) ? true : false;

    return obj;
}

/**
 * Method: Enemy#fire_resistant?
 *
 *   fire_resistant?
 *
 * Checks whether this enemy is resistant to fire.
 */
static mrb_value Is_Fire_Resistant(mrb_state* p_state,  mrb_value self)
{
    Enemy* p_enemy = Get_Data_Ptr<Enemy>(p_state, self);

    return p_enemy->m_fire_resistant ? mrb_true_value() : mrb_false_value();
}


/**
 * Method: Enemy#scale
 *
 * Return the custom starting scale, with 1.0 representing the normal size.
 */
static mrb_value Get_Scale(mrb_state* state, mrb_value self)
{
    return mrb_float_value(state, Get_Data_Ptr<Enemy>(state, self)->Get_Custom_Scale());
}

/**
 * Method: Enemy#scale=
 *
 * Resize a living enemy and its collision bounds. Valid scales range from
 * 0.25 to 4.0. The scale is preserved in saved games.
 */
static mrb_value Set_Scale(mrb_state* state, mrb_value self)
{
    mrb_float scale;
    mrb_get_args(state, "f", &scale);
    if (!Get_Data_Ptr<Enemy>(state, self)->Set_Custom_Scale(static_cast<float>(scale)))
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Expected a living enemy and a scale between 0.25 and 4.0");
    return mrb_float_value(state, scale);
}

/**
 * Method: Enemy#set_ghost_style
 *
 *   set_ghost_style(tint, [opacity, flicker])
 *
 * Choose :white, :blue or :original for the tint. Opacity ranges from
 * zero to one and defaults to 0.65. Flicker defaults to true.
 * Use set_ghost_style(:original, 1.0, false) to restore the normal look.
 * This changes appearance only. Use gravity_scale to adjust gravity.
 */
static mrb_value Set_Ghost_Style(mrb_state* state, mrb_value self)
{
    mrb_sym color;
    mrb_float opacity = 0.65;
    mrb_bool flicker = true;
    mrb_get_args(state, "n|fb", &color, &opacity, &flicker);

    Enemy::GhostTint tint;
    if (color == mrb_intern_lit(state, "original"))
        tint = Enemy::GhostTint::Original;
    else if (color == mrb_intern_lit(state, "white"))
        tint = Enemy::GhostTint::White;
    else if (color == mrb_intern_lit(state, "blue"))
        tint = Enemy::GhostTint::Blue;
    else
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Ghost tint must be :original, :white or :blue");

    if (!Get_Data_Ptr<Enemy>(state, self)->Set_Ghost_Style(tint, static_cast<float>(opacity), flicker))
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Ghost opacity must be between zero and one");
    return self;
}

/**
 * Method: Enemy#set_ghost_motion
 *
 *   set_ghost_motion(ignore_gravity, pause_animation, [through_terrain])
 *
 * Independently disable falling acceleration and pause automatic image
 * animation. The optional third flag lets the enemy cross solid and
 * one-way terrain tiles. Player and object contacts still apply.
 */
static mrb_value Set_Ghost_Motion(mrb_state* state, mrb_value self)
{
    mrb_bool ignore_gravity;
    mrb_bool pause_animation;
    mrb_bool through_terrain = false;
    mrb_get_args(state, "bb|b", &ignore_gravity, &pause_animation, &through_terrain);
    Get_Data_Ptr<Enemy>(state, self)->Set_Ghost_Motion(ignore_gravity, pause_animation, through_terrain);
    return self;
}

/**
 * Method: Enemy#set_ghost_path
 *
 *   set_ghost_path(identifier, [speed])
 *
 * Fly along the named level path at the given speed. Pass an empty
 * identifier to return to the enemy's usual movement.
 */
static mrb_value Set_Ghost_Path(mrb_state* state, mrb_value self)
{
    char* path;
    mrb_float speed = 2.0f;
    mrb_get_args(state, "z|f", &path, &speed);
    if (!Get_Data_Ptr<Enemy>(state, self)->Set_Ghost_Path(path, static_cast<float>(speed)))
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Ghost path speed must be finite and positive");
    return self;
}

/**
 * Method: Enemy#set_ghost_flight
 *
 *   set_ghost_flight(speed, pursue, [wave_amplitude, wave_period])
 *
 * Fly horizontally in the current direction or pursue Alex at the given
 * speed. An optional vertical wave uses the specified amplitude in pixels
 * and period in seconds. Zero speed and amplitude restore normal movement.
 * A named ghost path takes precedence when present.
 */
static mrb_value Set_Ghost_Flight(mrb_state* state, mrb_value self)
{
    mrb_float speed;
    mrb_bool pursue;
    mrb_float amplitude = 0;
    mrb_float period = 1;
    mrb_get_args(state, "fb|ff", &speed, &pursue, &amplitude, &period);
    if (!Get_Data_Ptr<Enemy>(state, self)->Set_Ghost_Flight(static_cast<float>(speed), pursue,
            static_cast<float>(amplitude), static_cast<float>(period)))
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Ghost flight needs non-negative speed and amplitude, and a positive period");
    return self;
}

void TSC::Scripting::Init_Enemy(mrb_state* p_state)
{
    struct RClass* p_rcEnemy = mrb_define_class(p_state, "Enemy", mrb_class_get(p_state, "MovingSprite"));
    MRB_SET_INSTANCE_TT(p_rcEnemy, MRB_TT_DATA);

    mrb_define_method(p_state, p_rcEnemy, "initialize", Initialize, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcEnemy, "scale", Get_Scale, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcEnemy, "scale=", Set_Scale, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcEnemy, "set_ghost_style", Set_Ghost_Style, MRB_ARGS_ARG(1, 2));
    mrb_define_method(p_state, p_rcEnemy, "set_ghost_motion", Set_Ghost_Motion, MRB_ARGS_ARG(2, 1));
    mrb_define_method(p_state, p_rcEnemy, "set_ghost_path", Set_Ghost_Path, MRB_ARGS_ARG(1, 1));
    mrb_define_method(p_state, p_rcEnemy, "set_ghost_flight", Set_Ghost_Flight, MRB_ARGS_ARG(2, 2));
    mrb_define_method(p_state, p_rcEnemy, "kill_points", Get_Kill_Points, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcEnemy, "kill_points=", Set_Kill_Points, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcEnemy, "kill_sound", Get_Kill_Sound, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcEnemy, "kill_sound=", Set_Kill_Sound, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcEnemy, "fire_resistant=", Set_Fire_Resistant, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcEnemy, "fire_resistant?", Is_Fire_Resistant, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcEnemy, "kill!", Kill, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcEnemy, "kill_with_points!", Kill_With_Points, MRB_ARGS_NONE());

    mrb_define_method(p_state, p_rcEnemy, "on_die", MRUBY_EVENT_HANDLER(die), MRB_ARGS_NONE());
}
