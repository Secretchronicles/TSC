/***************************************************************************
 * mrb_moving_sprite.cpp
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

#include "../../scripting.hpp"
#include "mrb_sprite.hpp"
#include "mrb_moving_sprite.hpp"
#include "../../../objects/movingsprite.hpp"
#include "../../../core/global_basic.hpp"
#include "../../../core/property_helper.hpp"

#include <limits>

/**
 * Class: MovingSprite
 *
 * Parent: L<Sprite>
 *
 * Everything that is moving on the screen is considered by TSC to be a
 * I<MovingSprite>. It is the superclass of most on-screen objects and as
 * such the methods defined here are available to most other objects,
 * e.g. the L<LevelPlayer> or L<enemies|Enemy>.
 *
 * This class may not be instanciated directly.
 *
 * =head2 Acceleration and velocity
 *
 * I hope you didn’t sleep in your physics lessons, because you will
 * need your knowledge now. Remember: Velocity is I<not> the same as
 * acceleration. Velocity means you are currently moving along a given
 * path in a given time. You may for example be moving in your car at
 * 130 km/h, i.e. I<in average> your car makes 130 kilometres in one
 * hour. Acceleration is the process of altering the velocity, either
 * positively or negatively. For example, if you have to brake, your
 * velocity gets I<reduced>. This is an acceleration.
 *
 * This difference gets really important when you calculate the
 * distance actually passed by a moving object. The first formula
 * below calculates that distance from a constantly moving, non-accelerating
 * object, whereas the second formula assumes a constant acceleration.
 *
 *     s = v * t
 *     s = (1/2)at²
 *
 * The next thing to know is that you don’t have constant acceleration in
 * TSC. Calling methods like #accelerate! give them a one-time acceleration,
 * just as if you throw something up into the air. While it continues to move
 * upwards after it left your hand,  you don’t further accelerate it while it
 * flies. But the gravity does — and does so constantly, always, first eating
 * up the velocity you accelerated the object to, then bringing it to a halt
 * (v = 0), and finally accelerating it in the other direction, i.e. towards
 * the earth’s gravity centre.
 *
 * Keep this in mind when you call the methods on this class. Accelerating
 * something doesn’t mean to put it at a specific velocity, but rather to
 * add a delta value to its I<current> velocity. TSC however allows you to
 * cheat physics — rather than having to compute the acceleration you need
 * to get an object to a desired velocity you can do magic and call one of
 * the C<velocity=> methods, which skip the acceleration step and directly
 * assign a velocity to an object (no, you can’t do this in reality). After
 * this however, the gravity and other overall forces still apply to the
 * now moving object, deaccelerating and finally stopping it.
 *
 * I’m too lazy at the moment, but it should be possible to look up the
 * value for C<g> TSC uses and provide a formula that takes the constant
 * negative acceleration it causes into account. The same could be done
 * for the horizontal resistances, finally emitting a formula that allows
 * you to exactly calculate how a once-accelerated object behaves. If you
 * calculate such a formula, please add it in place of this text to the
 * documentation.
 *
 * =head2 Directions
 *
 * A moving sprite always has one or more directions it is "looking" into.
 * While which directions are valid depends on the exact sprite being
 * in use (e.g. a gee can’t have :left, or :right, but only :horizontal
 * and :vertical), the common method to set these directions is L<#direction=>
 * defined in this class.
 *
 * As with "bare" sprites and coordinates, moving sprites have two attributes
 * for directions: The normal, current direction; and the "initial direction",
 * which specifys the looking direction at object creation time. Again, most
 * sprites do not care about the initial directions, but those who do are
 * really picky about it. If you try to only specify the current direction for
 * Rokko, but not the initial one, he will just continue looking into the
 * default direction (which is left). If you even activate him in this
 * state, he is flying backwards!
 *
 * Again as with "bare" sprites, setting the initial direction via
 * the L<#start_direction=> method also sets the current direction, so
 * you most likely don’t need both at once (unless you really want
 * the backward-flying rokko).
 */

using namespace TSC;
using namespace TSC::Scripting;
using namespace std;

static mrb_value Initialize(mrb_state* p_state,  mrb_value self)
{
    mrb_raise(p_state, MRB_NOTIMP_ERROR(p_state), "Cannot create instances of this class.");
    return self; // Not reached
}


/**
 * Method: MovingSprite#accelerate!
 *
 *   accelerate!( xadd, yadd )
 *
 * Add to both the horizontal and the vertical velocity at once.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [xadd] What to add to the horizontal velocity. May include fractions.
 *
 * =item [yadd] What to add to the vertical velocity. May include fractions.
 *
 * =back
 */
static mrb_value Accelerate(mrb_state* p_state,  mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    mrb_float velx;
    mrb_float vely;
    mrb_get_args(p_state, "ff", &velx, &vely);

    p_sprite->Add_Velocity(velx, vely);

    return mrb_nil_value();
}

/**
 * Method: MovingSprite#direction
 *
 *   direction() → a_symbol
 *
 * The direction the sprite is "looking" in as a symbol.
 *
 * =head4 Return value
 *
 * This method may return one of the following, self-explanatory symbols:
 *
 *     :undefined
 *     :left
 *     :right
 *     :up
 *     :down
 *     :up_left
 *     :up_right
 *     :down_left
 *     :down_right
 *     :left_up
 *     :left_down
 *     :horizontal
 *     :vertical
 *     :all
 *     :first
 *     :last
 *
 * Not all of them are supported by all moving sprites (most only support
 * C<:left> and C<:right>), but usually you can guess which ones are
 * supported by looking at the images a sprite may use. The last five
 * directions are a bit special, namely C<:horizontal>, C<:vertical> and
 * C<:all> may be returned for objects which support "looking" into more
 * than one direction (e.g. a static enemy may return C<:all>), and C<:first>
 * and C<:last> can only be returned by waypoints on the world map, where
 * scripting isn’t supported yet.
 */
static mrb_value Get_Direction(mrb_state* p_state,  mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    std::string dir;
    switch (p_sprite->m_direction) {
    case DIR_UNDEFINED:
        dir = "undefined";
        break;
    case DIR_LEFT:
        dir = "left";
        break;
    case DIR_RIGHT:
        dir = "right";
        break;
    case DIR_UP:
        dir = "up";
        break;
    case DIR_DOWN:
        dir = "down";
        break;
    case DIR_UP_LEFT:
        dir = "up_left";
        break;
    case DIR_UP_RIGHT:
        dir = "up_right";
        break;
    case DIR_DOWN_LEFT:
        dir = "down_left";
        break;
    case DIR_DOWN_RIGHT:
        dir = "down_right";
        break;
    case DIR_LEFT_UP:
        dir = "left_up";
        break;
    case DIR_LEFT_DOWN:
        dir = "left_down";
        break;
    case DIR_HORIZONTAL:
        dir = "horizontal";
        break;
    case DIR_VERTICAL:
        dir = "vertical";
        break;
    case DIR_ALL:
        dir = "all";
        break;
    case DIR_FIRST:
        dir = "first";
        break;
    case DIR_LAST:
        dir = "last";
        break;
    default: // Shouldn’t happen
        cerr << "Warning: Encountered unknown sprite direction '" << p_sprite->m_direction << "'." << endl;
        return mrb_nil_value();
    }
    // A world for a consecutive enum!

    return str2sym(p_state, dir);
}

/**
 * Method: MovingSprite#direction=
 *
 *   set_direction=( dir )
 *
 * Set the "looking" direction of the sprite.
 *
 * =head4 Parameter
 *
 * =over
 *
 * =item [dir]
 *
 * One of the looking directions supported by this sprite. See
 * L<#direction> for a list of possible symbols.
 *
 * =back
 */
static mrb_value Set_Direction(mrb_state* p_state,  mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    mrb_sym rdir;
    mrb_get_args(p_state, "n", &rdir);
    std::string dirstr = mrb_sym2name(p_state, rdir);

    ObjectDirection dir;
    if (dirstr == "left")
        dir = DIR_LEFT;
    else if (dirstr == "right")
        dir = DIR_RIGHT;
    else if (dirstr == "up" || dirstr == "top")
        dir = DIR_UP;
    else if (dirstr == "down" || dirstr == "bottom")
        dir = DIR_DOWN;
    else if (dirstr == "up_left" || dirstr == "top_left")
        dir = DIR_UP_LEFT;
    else if (dirstr == "up_right" || dirstr == "top_right")
        dir = DIR_UP_RIGHT;
    else if (dirstr == "down_left" || dirstr == "bottom_left")
        dir = DIR_DOWN_LEFT;
    else if (dirstr == "down right" || dirstr == "bottom_right")
        dir = DIR_DOWN_RIGHT;
    else if (dirstr == "left_up" || dirstr == "left_top")
        dir = DIR_LEFT_UP;
    else if (dirstr == "left_down" || dirstr == "left_bottom")
        dir = DIR_LEFT_DOWN;
    else if (dirstr == "right_up" || dirstr == "right_top")
        dir = DIR_RIGHT_UP;
    else if (dirstr == "right_down" || dirstr == "right_bottom")
        dir = DIR_RIGHT_DOWN;
    else if (dirstr == "horizontal")
        dir = DIR_HORIZONTAL;
    else if (dirstr == "vertical")
        dir = DIR_VERTICAL;
    else if (dirstr == "all")
        dir = DIR_ALL;
    else if (dirstr == "first")
        dir = DIR_FIRST;
    else if (dirstr == "last")
        dir = DIR_LAST;
    else {
        mrb_raisef(p_state, MRB_ARGUMENT_ERROR(p_state), "Invalid direction '%s'.", dirstr.c_str());
        return mrb_nil_value(); // Not reached
    }
    // A world for a consecutive enum!

    p_sprite->Set_Direction(dir);
    return mrb_symbol_value(rdir);
}

/**
 * Method: MovingSprite#start_direction=
 *
 *   start_direction=( dir ) → dir
 *
 * Like L<#direction=>, but also sets the "initial" looking direction of
 * the sprite. This is e.g. used by Rokko.
 */
static mrb_value Set_Start_Direction(mrb_state* p_state, mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    mrb_sym rdir;
    mrb_get_args(p_state, "n", &rdir);
    std::string dirstr = mrb_sym2name(p_state, rdir);

    ObjectDirection dir;
    if (dirstr == "left")
        dir = DIR_LEFT;
    else if (dirstr == "right")
        dir = DIR_RIGHT;
    else if (dirstr == "up" || dirstr == "top")
        dir = DIR_UP;
    else if (dirstr == "down" || dirstr == "bottom")
        dir = DIR_DOWN;
    else if (dirstr == "up_left" || dirstr == "top_left")
        dir = DIR_UP_LEFT;
    else if (dirstr == "up_right" || dirstr == "top_right")
        dir = DIR_UP_RIGHT;
    else if (dirstr == "down_left" || dirstr == "bottom_left")
        dir = DIR_DOWN_LEFT;
    else if (dirstr == "down right" || dirstr == "bottom_right")
        dir = DIR_DOWN_RIGHT;
    else if (dirstr == "left_up" || dirstr == "left_top")
        dir = DIR_LEFT_UP;
    else if (dirstr == "left_down" || dirstr == "left_bottom")
        dir = DIR_LEFT_DOWN;
    else if (dirstr == "right_up" || dirstr == "right_top")
        dir = DIR_RIGHT_UP;
    else if (dirstr == "right_down" || dirstr == "right_bottom")
        dir = DIR_RIGHT_DOWN;
    else if (dirstr == "horizontal")
        dir = DIR_HORIZONTAL;
    else if (dirstr == "vertical")
        dir = DIR_VERTICAL;
    else if (dirstr == "all")
        dir = DIR_ALL;
    else if (dirstr == "first")
        dir = DIR_FIRST;
    else if (dirstr == "last")
        dir = DIR_LAST;
    else {
        mrb_raisef(p_state, MRB_ARGUMENT_ERROR(p_state), "Invalid direction '%s'.", dirstr.c_str());
        return mrb_nil_value(); // Not reached
    }
    // A world for a consecutive enum!

    p_sprite->Set_Direction(dir, true);
    p_sprite->Update_Rotation_Hor(true);
    return mrb_symbol_value(rdir);
}

/**
 * Method: MovingSprite#start_direction
 *
 *   start_direction() → a_symbol
 *
 * Returns the "initial" looking direction of this sprite. Return
 * values are as per L<#direction>.
 */
static mrb_value Get_Start_Direction(mrb_state* p_state,  mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    std::string dir;
    switch (p_sprite->m_start_direction) {
    case DIR_UNDEFINED:
        dir = "undefined";
        break;
    case DIR_LEFT:
        dir = "left";
        break;
    case DIR_RIGHT:
        dir = "right";
        break;
    case DIR_UP:
        dir = "up";
        break;
    case DIR_DOWN:
        dir = "down";
        break;
    case DIR_UP_LEFT:
        dir = "up_left";
        break;
    case DIR_UP_RIGHT:
        dir = "up_right";
        break;
    case DIR_DOWN_LEFT:
        dir = "down_left";
        break;
    case DIR_DOWN_RIGHT:
        dir = "down_right";
        break;
    case DIR_LEFT_UP:
        dir = "left_up";
        break;
    case DIR_LEFT_DOWN:
        dir = "left_down";
        break;
    case DIR_HORIZONTAL:
        dir = "horizontal";
        break;
    case DIR_VERTICAL:
        dir = "vertical";
        break;
    case DIR_ALL:
        dir = "all";
        break;
    case DIR_FIRST:
        dir = "first";
        break;
    case DIR_LAST:
        dir = "last";
        break;
    default: // Shouldn’t happen
        cerr << "Warning: Encountered unknown sprite direction '" << p_sprite->m_direction << "'." << endl;
        return mrb_nil_value();
    }
    // A world for a consecutive enum!

    return str2sym(p_state, dir);
}

/**
 * Method: MovingSprite#max_gravity
 *
 *   max_gravity() → a_float
 *
 * Returns the base terminal velocity before scene and sprite gravity scaling.
 */
static mrb_value Get_Max_Gravity(mrb_state* p_state, mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    return mrb_float_value(p_state, p_sprite->m_gravity_max);
}

/**
 * Method: MovingSprite#max_gravity=
 *
 *   max_gravity=( val )
 *
 * Specify the maximum gravity that will be applied to this object.
 * Setting this to 0 will exempt it from gravity, i.e. it will just
 * stay whereever it currently is and not fall down.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [val] The new maximum gravity.
 *
 * =back
 */
static mrb_value Set_Max_Gravity(mrb_state* p_state, mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    mrb_float grav;
    mrb_get_args(p_state, "f", &grav);

    p_sprite->m_gravity_max = grav;

    return mrb_float_value(p_state, grav);
}

/**
 * Method: MovingSprite#gravity_scale
 *
 *   gravity_scale() → a_float
 *
 * Return this sprite's gravity multiplier. It defaults to 1.0.
 */
static mrb_value Get_Gravity_Scale(mrb_state* state, mrb_value self)
{
    return mrb_float_value(state, Get_Data_Ptr<MovingSprite>(state, self)->Get_Gravity_Scale());
}

/**
 * Method: MovingSprite#gravity_scale=
 *
 *   gravity_scale=(scale)
 *
 * Multiply this sprite's falling acceleration and terminal velocity.
 * The scene's multiplier also applies. Zero disables gravity.
 */
static mrb_value Set_Gravity_Scale(mrb_state* state, mrb_value self)
{
    mrb_float scale;
    mrb_get_args(state, "f", &scale);
    if (!std::isfinite(scale) || scale < 0 || scale > std::numeric_limits<float>::max())
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Gravity scale must be finite and non-negative");

    Get_Data_Ptr<MovingSprite>(state, self)->Set_Gravity_Scale(static_cast<float>(scale));
    return mrb_float_value(state, scale);
}

/**
 * Method: MovingSprite#gravity_direction
 *
 *   gravity_direction() → a_symbol
 *
 * Return the direction of gravitational acceleration.
 */
static mrb_value Get_Gravity_Direction(mrb_state* state, mrb_value self)
{
    const auto direction = Get_Data_Ptr<MovingSprite>(state, self)->Get_Gravity_Direction();
    return mrb_symbol_value(mrb_intern_cstr(state, Get_Direction_Name(direction).c_str()));
}

/**
 * Method: MovingSprite#gravity_direction=
 *
 *   gravity_direction=(direction)
 *
 * Apply gravity towards C<:down>, C<:up>, C<:left> or C<:right>.
 */
static mrb_value Set_Gravity_Direction(mrb_state* state, mrb_value self)
{
    mrb_sym direction;
    mrb_get_args(state, "n", &direction);
    auto* sprite = Get_Data_Ptr<MovingSprite>(state, self);
    if (!sprite->Set_Gravity_Direction(Get_Direction_Id(mrb_sym2name(state, direction))))
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Gravity direction must be down, up, left or right");
    return mrb_symbol_value(direction);
}

/**
 * Method: MovingSprite#velocity_x
 *
 *   velocity_x() → a_float
 *
 * Returns the current horizontal velocity; the return value may include
 * fractions.
 */
static mrb_value Get_Velocity_X(mrb_state* p_state,  mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    return mrb_float_value(p_state, p_sprite->m_velx);
}

/**
 * Method: MovingSprite#velocity_y
 *
 *   velocity_y() → a_float
 *
 * Returns the current vertical velocity; the return value may include
 * fractions.
 */
static mrb_value Get_Velocity_Y(mrb_state* p_state,  mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    return mrb_float_value(p_state, p_sprite->m_vely);
}

/**
 * Method: MovingSprite#velocity
 *
 *   velocity  () → [a_float, another_float]
 *
 * Returns the current horizontal and vertical velocity as a two-element
 * array of form [xvel, yvel]; both values may include fractions.
 */
static mrb_value Get_Velocity(mrb_state* p_state,  mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);

    mrb_value result = mrb_ary_new(p_state);
    mrb_ary_push(p_state, result, mrb_float_value(p_state, p_sprite->m_velx));
    mrb_ary_push(p_state, result, mrb_float_value(p_state, p_sprite->m_vely));

    return result;
}

/**
 * Method: MovingSprite#velocity_x=
 *
 *   velocity_x= ( xvel )
 *
 * Set the horizontal velocity.
 *
 * =head4 Parameter
 *
 * =over
 *
 * =item [xvel] The new velocity. May include fractions.
 *
 * =back
 *
 */
static mrb_value Set_Velocity_X(mrb_state* p_state,  mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    mrb_float xvel;
    mrb_get_args(p_state, "f", &xvel);

    p_sprite->Set_Velocity(xvel, p_sprite->m_vely); // Keep Y velocity

    return mrb_float_value(p_state, xvel);
}

/**
 * Method: MovingSprite#velocity_y=
 *
 *   velocity_y= ( yvel )
 *
 * Set the vertical velocity.
 *
 * =head4 Parameter
 *
 * =over
 *
 * =item [yvel] The new velocity. May include fractions.
 *
 * =back
 */
static mrb_value Set_Velocity_Y(mrb_state* p_state,  mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    mrb_float yvel;
    mrb_get_args(p_state, "f", &yvel);

    p_sprite->Set_Velocity(p_sprite->m_velx, yvel); // Keep X velocity

    return mrb_float_value(p_state, yvel);
}

/**
 * Method: MovingSprite#velocity=
 *
 *   velocity= ( \[ xvel, yvel \] )
 *
 * Set both the horizontal and vertical velocity at once.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [xvel] The new horizontal velocity. May include fractions.
 *
 * =item [yvel] The new vertical velocity. May include fractions.
 *
 * =back
 *
 * =head4 Example
 *
 *     # Make an object moving very fast towards
 *     # the top-right corner.
 *     UIDS[12].velocity = [200, -200]
 */
static mrb_value Set_Velocity(mrb_state* p_state,  mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    mrb_value ary;
    mrb_get_args(p_state, "o", &ary);

    if (!mrb_array_p(ary))
        mrb_raisef(p_state, MRB_TYPE_ERROR(p_state), "Not an array: '%s'", mrb_string_value_ptr(p_state, mrb_inspect(p_state, ary)));
    if (RARRAY_LEN(ary) != 2)
        mrb_raise(p_state, MRB_ARGUMENT_ERROR(p_state), "Not a two-element array.");

    mrb_float xvel = mrb_float(mrb_ary_ref(p_state, ary, 0));
    mrb_float yvel = mrb_float(mrb_ary_ref(p_state, ary, 1));

    p_sprite->Set_Velocity(xvel, yvel);

    return mrb_nil_value();
}

/**
 * Method: MovingSprite#accelerate_x!
 *
 *   accelerate_x!( val )
 *
 * Add to the current horizontal velocity.
 *
 * =head4 Parameter
 *
 * =over
 *
 * =item [val] The value to add. May include fractions.
 *
 * =back
 */
static mrb_value Accelerate_X(mrb_state* p_state,  mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    mrb_float a;
    mrb_get_args(p_state, "f", &a);

    p_sprite->Add_Velocity_X(a);

    return mrb_float_value(p_state, a);
}

/**
 * Method: MovingSprite#accelerate_y!
 *
 *   accelerate_y!( val )
 *
 * Add to the current vertical velocity.
 *
 * =head4 Parameter
 *
 * =over
 *
 * =item [val] The value to add. May include fractions.
 *
 * =back
 */
static mrb_value Accelerate_Y(mrb_state* p_state,  mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    mrb_float a;
    mrb_get_args(p_state, "f", &a);

    p_sprite->Add_Velocity_Y(a);

    return mrb_float_value(p_state, a);
}

/**
 * Method: MovingSprite#turn_around
 *
 *   turn_around()
 *
 * Make this object turn around and continue moving into the
 * opposite direction.
 */
static mrb_value Turn_Around(mrb_state* p_state, mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    p_sprite->Turn_Around();
    return mrb_nil_value();
}

/**
 * Method: MovingSprite#downgrade
 *
 *   downgrade()
 *
 * Simulates a hit on this object, downgrading it to the next
 * weaker state. If there is no weaker state, the object dies.
 */
static mrb_value Down_Grade(mrb_state* p_state, mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    p_sprite->DownGrade();
    return mrb_nil_value();
}

/**
 * Method: MovingSprite#reset_on_ground
 *
 *   reset_on_ground()
 *
 * Re-check there's a ground object below this object. If there is
 * none, the object will start falling if it is subject to gravity.
 * Otherwise, nothing happens.
 *
 * You'll need this method if you made the ground below an object
 * disappear, e.g. if you removed a block below Alex' feet. If you
 * don't call this method, then the lost ground will first be noticed
 * when the object moves the next time.
 */
static mrb_value Reset_On_Ground(mrb_state* p_state, mrb_value self)
{
    MovingSprite* p_sprite = Get_Data_Ptr<MovingSprite>(p_state, self);
    p_sprite->Reset_On_Ground();
    return mrb_nil_value();
}

void TSC::Scripting::Init_Moving_Sprite(mrb_state* p_state)
{
    struct RClass* p_rcMoving_Sprite = mrb_define_class(p_state, "MovingSprite", mrb_class_get(p_state, "Sprite"));

    mrb_define_method(p_state, p_rcMoving_Sprite, "initialize", Initialize, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcMoving_Sprite, "accelerate_x!", Accelerate_X, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcMoving_Sprite, "accelerate_y!", Accelerate_Y, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcMoving_Sprite, "accelerate!", Accelerate, MRB_ARGS_REQ(2));
    mrb_define_method(p_state, p_rcMoving_Sprite, "direction", Get_Direction, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcMoving_Sprite, "direction=", Set_Direction, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcMoving_Sprite, "start_direction", Get_Start_Direction, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcMoving_Sprite, "start_direction=", Set_Start_Direction, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcMoving_Sprite, "max_gravity", Get_Max_Gravity, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcMoving_Sprite, "max_gravity=", Set_Max_Gravity, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcMoving_Sprite, "gravity_scale", Get_Gravity_Scale, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcMoving_Sprite, "gravity_scale=", Set_Gravity_Scale, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcMoving_Sprite, "gravity_direction", Get_Gravity_Direction, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcMoving_Sprite, "gravity_direction=", Set_Gravity_Direction, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcMoving_Sprite, "velocity_x", Get_Velocity_X, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcMoving_Sprite, "velocity_y", Get_Velocity_Y, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcMoving_Sprite, "velocity", Get_Velocity, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcMoving_Sprite, "velocity_x=", Set_Velocity_X, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcMoving_Sprite, "velocity_y=", Set_Velocity_Y, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcMoving_Sprite, "velocity=", Set_Velocity, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcMoving_Sprite, "turn_around", Turn_Around, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcMoving_Sprite, "downgrade", Down_Grade, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcMoving_Sprite, "reset_on_ground", Reset_On_Ground, MRB_ARGS_NONE());
}
