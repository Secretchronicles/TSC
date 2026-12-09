/***************************************************************************
 * movingsprite.cpp  -  moving sprite class
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/
/*
   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "../core/global_basic.hpp"
#include "../objects/movingsprite.hpp"
#include "../objects/ball.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../user/preferences.hpp"
#include "../user/savegame/save.hpp"
#include "../audio/audio.hpp"
#include "../level/level_player.hpp"
#include "../level/level.hpp"
#include "../enemies/army.hpp"
#include "../enemies/eato.hpp"
#include "../enemies/flyon.hpp"
#include "../enemies/static.hpp"
#include "../enemies/thromp.hpp"
#include "../objects/box.hpp"
#include "slope.hpp"
#include "../video/renderer.hpp"
#include "../video/gl_surface.hpp"
#include "../core/sprite_manager.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <locale>
#include <sstream>

namespace TSC {

namespace {

// Leave a small gap just as with rectangular floors. Game rectangles count
// shared edges as intersections, while the slope contact test needs tolerance.
constexpr float slope_gap = 0.01f;
constexpr float slope_contact = 0.06f;

struct SlopeSurface {
    Slope* slope = nullptr;
    float height = 0.0f;
};

SlopeSurface Find_Slope_Surface(const SpriteList& objects, float left, float width, float top, float bottom)
{
    SlopeSurface nearest;
    for (auto* object : objects) {
        if (object->m_auto_destroy || !object->m_active ||
            left > object->m_col_rect.m_x + object->m_col_rect.m_w ||
            left + width < object->m_col_rect.m_x)
            continue;
        auto* slope = dynamic_cast<Slope*>(object);
        if (!slope)
            continue;
        const auto height = slope->Support_Height(left, left + width);
        if (height && *height >= top && *height <= bottom && (!nearest.slope || *height < nearest.height))
            nearest = {slope, *height};
    }
    return nearest;
}

} // namespace

/* *** *** *** *** *** *** *** MovingSprite *** *** *** *** *** *** *** *** *** *** */

MovingSprite::MovingSprite(SpriteManager* sprite_manager, std::string type_name /* = "sprite" */)
    : Sprite(sprite_manager, type_name)
{
    MovingSprite::Init();
}

MovingSprite::MovingSprite(XmlAttributes& attributes, SpriteManager* sprite_manager, std::string type_name /* = "sprite" */)
    : Sprite(sprite_manager, type_name)
{
    MovingSprite::Init();

    // TODO: This is the same as in the Sprite constructor!
    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);
    // image
    Set_Image(pVideo->Get_Surface(utf8_to_path(attributes["image"])), true) ;
}

MovingSprite::~MovingSprite(void)
{
    Reset_On_Ground();
}

void MovingSprite::Set_Sprite_Manager(SpriteManager* sprite_manager)
{
    if (m_sprite_manager != sprite_manager)
        Reset_On_Ground();
    Sprite::Set_Sprite_Manager(sprite_manager);
}

void MovingSprite::Load_From_Savegame(SaveLevelObject* save_object)
{
    Sprite::Load_From_Savegame(save_object);

    // Apply orientation through the virtual setter before restoring position.
    const auto read_gravity = [save_object](const char* key, auto& value) {
        if (!save_object->exists(key))
            return false;
        std::istringstream input(save_object->Get_Value(key));
        input.imbue(std::locale::classic());
        return (input >> value) && (input >> std::ws).eof();
    };
    int direction;
    if (read_gravity("actor_gravity_direction", direction) && direction >= DIR_LEFT && direction <= DIR_DOWN)
        Set_Gravity_Direction(static_cast<ObjectDirection>(direction));
    float gravity_scale;
    if (read_gravity("actor_gravity_scale", gravity_scale) && std::isfinite(gravity_scale) && gravity_scale >= 0.0f)
        Set_Gravity_Scale(gravity_scale);
    float gravity_max;
    if (read_gravity("actor_gravity_max", gravity_max) && std::isfinite(gravity_max))
        m_gravity_max = gravity_max;

    // Preserve the current state if the saved value is malformed or out of range.
    if (const auto state = save_object->Read_Int("state");
        state && *state >= STA_STAY && *state <= STA_OBJ_LINKED) {
        m_state = static_cast<MovingSpriteState>(*state);
    }

    Restore_Saved_Position(*save_object);

    // Direction codes are non-contiguous. Check them before casting.
    if (const auto saved_direction = save_object->Read_Int("direction")) {
        const int value = *saved_direction;
        if ((value >= DIR_UNDEFINED && value <= DIR_BOTTOM_RIGHT) ||
            value == DIR_HORIZONTAL || value == DIR_VERTICAL ||
            (value >= DIR_ALL && value <= DIR_RIGHT_BOTTOM) ||
            value == DIR_FIRST || value == DIR_LAST) {
            m_direction = static_cast<ObjectDirection>(value);
        }
    }

    // velocity
    m_velx = save_object->Read_Float("velx").value_or(m_velx);
    m_vely = save_object->Read_Float("vely").value_or(m_vely);

    // Active state is saved as 0 or 1.
    if (const auto active = save_object->Read_Int("active"); active && (*active == 0 || *active == 1)) {
        Set_Active(*active == 1);
    }

    // The remaining duration already accounts for ice resistance.
    m_freeze_counter = std::max(0.0f, save_object->Read_Float("freeze_remaining").value_or(0.0f));
    Update_Valid_Update();
}

/**
 * Each moving sprite has the potential to change, so this method returns
 * true now (as opposed to the Sprite implementation).
 */
bool MovingSprite::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    Sprite::Save_To_Savegame_XML_Node(p_element);

    Add_Property(p_element, "state", int_to_string(m_state));
    if (m_gravity_direction != DIR_DOWN)
        Add_Property(p_element, "actor_gravity_direction", static_cast<int>(m_gravity_direction));
    if (m_gravity_scale != 1.0f)
        SaveLevelObject::Write_Float(p_element, "actor_gravity_scale", m_gravity_scale);
    SaveLevelObject::Write_Float(p_element, "actor_gravity_max", m_gravity_max);

    // Spawned objects are reconstructed from XML with whole-pixel starting positions.
    if (m_spawned || m_start_pos_x != m_pos_x || m_start_pos_y != m_pos_y) {
        SaveLevelObject::Write_Float(p_element, "new_posx", m_pos_x);
        SaveLevelObject::Write_Float(p_element, "new_posy", m_pos_y);
    }

    // direction
    Add_Property(p_element, "direction", int_to_string(m_direction));

    // Zero velocity must override any motion supplied during reconstruction.
    SaveLevelObject::Write_Float(p_element, "velx", m_velx);
    SaveLevelObject::Write_Float(p_element, "vely", m_vely);

    // active ( only save if needed )
    if (!m_active) {
        Add_Property(p_element, "active", int_to_string(m_active));
    }

    if (m_freeze_counter > 0.0f)
        SaveLevelObject::Write_Float(p_element, "freeze_remaining", m_freeze_counter);
    if (m_can_be_on_ground)
        Add_Property(p_element, "actor_on_ground", m_ground_object != nullptr);

    return true;
}

void MovingSprite::Init(void)
{
    m_state = STA_STAY;
    m_type = TYPE_UNDEFINED;

    m_velx = 0.0f;
    m_vely = 0.0f;
    m_gravity_max = 0.0f;

    m_direction = DIR_UNDEFINED;
    m_start_direction = DIR_UNDEFINED;
    m_can_be_on_ground = true;
    m_ground_object = NULL;

    m_ice_resistance = 0.0f;
    m_freeze_counter = 0.0f;
}

MovingSprite* MovingSprite::Create_Copy() const
{
    MovingSprite* moving_sprite = new MovingSprite(m_sprite_manager);
    moving_sprite->Set_Image(m_start_image, true);
    moving_sprite->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    moving_sprite->m_type = m_type;
    moving_sprite->m_sprite_array = m_sprite_array;
    moving_sprite->Set_Massive_Type(m_massive_type);
    moving_sprite->m_can_be_ground = m_can_be_ground;
    moving_sprite->m_can_be_on_ground = m_can_be_on_ground;
    moving_sprite->Set_Ignore_Camera(m_no_camera);
    moving_sprite->Set_Shadow_Pos(m_shadow_pos);
    moving_sprite->Set_Shadow_Color(m_shadow_color);
    return moving_sprite;
}

void MovingSprite::Set_Image(GLSurface* new_image, bool new_start_image /* = false */, bool del_img /* = false */)
{
    // get a possible collision point change
    GLPoint col_pos_change = GLPoint();

    if (m_image && new_image) {
        col_pos_change = new_image->m_col_pos - m_image->m_col_pos;
    }

    Sprite::Set_Image(new_image, new_start_image, del_img);

    // handle collision point change
    if (col_pos_change.m_x != 0.0f || col_pos_change.m_y != 0.0f) {
        Move(-col_pos_change.m_x, -col_pos_change.m_y, true);
    }

    // check onground
    Check_on_Ground();
}

void MovingSprite::Set_Direction(const ObjectDirection dir, bool new_start_direction /* = false */)
{
    m_direction = dir;

    // turn velocity if wrong
    if ((dir == DIR_LEFT && m_velx > 0.0f) || (dir == DIR_RIGHT && m_velx < 0.0f)) {
        m_velx *= -1;
    }

    if (new_start_direction) {
        m_start_direction = dir;
    }
}

void MovingSprite::Auto_Slow_Down(float x_speed, float y_speed /* = 0 */)
{
    // horizontal slow down
    if (x_speed > 0.0f) {
        if (m_velx > 0.0f) {
            Add_Velocity_X_Min(-x_speed, 0.0f);
        }
        else if (m_velx < 0.0f) {
            Add_Velocity_X_Max(x_speed, 0.0f);
        }
    }

    // vertical slow down
    if (y_speed > 0.0f) {
        if (m_vely > 0.0f) {
            Add_Velocity_Y_Min(-y_speed, 0.0f);
        }
        else if (m_vely < 0.0f) {
            Add_Velocity_Y_Max(y_speed, 0.0f);
        }
    }
}

void MovingSprite::Move(float move_x, float move_y, bool real /* = false */)
{
    Sprite::Move(move_x, move_y, real);

    // handle if moved out of level rect
    Check_And_Handle_Out_Of_Level(move_x, move_y);
}

ObjectCollisionType* MovingSprite::Col_Move_in_Steps(float move_x, float move_y, float step_size_x, float step_size_y, float final_pos_x, float final_pos_y, SpriteList sprite_list, bool stop_on_internal /* = false */)
{
    if (sprite_list.empty()) {
        Sprite::Move(final_pos_x - m_pos_x, final_pos_y - m_pos_y, true);
        return NULL;
    }

    // collision list
    ObjectCollisionType* col_list = new ObjectCollisionType();

    bool move_x_valid = true;
    bool move_y_valid = true;

    SpriteList slopes;
    if (m_gravity_direction == DIR_DOWN && m_can_be_on_ground && !m_passthrough_terrain && move_y >= 0.0f) {
        for (auto* sprite : sprite_list) {
            if (dynamic_cast<Slope*>(sprite))
                slopes.push_back(sprite);
        }
    }
    if (!slopes.empty())
        step_size_x = std::clamp(step_size_x, -1.0f, 1.0f);

    const auto set_step_direction = [this](ObjectCollisionType& contacts, ObjectDirection direction, auto touches_face) {
        for (auto* contact : contacts.objects) {
            if (contact->m_valid_type == COL_VTYPE_BLOCKING && touches_face(m_col_rect, contact->m_obj->m_col_rect))
                contact->m_direction = direction;
        }
    };

    /* Check both movement axes. A step into a blocking face determines the
     * contact direction even when a platform is pushing against local velocity.
     */
    while (move_x_valid || move_y_valid) {
        if (move_x_valid) {
            // nothing to do
            if (Is_Float_Equal(step_size_x, 0.0f)) {
                move_x_valid = false;
                continue;
            }

            const float remaining_x = final_pos_x - m_pos_x;
            const float x_step = std::clamp(step_size_x, std::min(0.0f, remaining_x), std::max(0.0f, remaining_x));
            float slope_shift = 0.0f;
            if (!slopes.empty()) {
                const float feet = m_col_rect.m_y + m_col_rect.m_h;
                const auto current = Find_Slope_Surface(slopes, m_col_rect.m_x, m_col_rect.m_w,
                                                        feet - slope_contact, feet + slope_contact);
                if (current.slope || m_ground_object) {
                    const float reach = std::abs(x_step) + slope_contact;
                    const auto next = Find_Slope_Surface(slopes, m_col_rect.m_x + x_step, m_col_rect.m_w,
                                                         feet - reach, feet + reach);
                    if (next.slope)
                        slope_shift = next.height - slope_gap - feet;
                }
            }

            // Test ordinary obstacles at the proposed height before following a slope.
            ObjectCollisionType* col_list_temp = Collision_Check_Relative(x_step, slope_shift, 0.0f, 0.0f, COLLIDE_COMPLETE, &sprite_list);
            if (slope_shift > 0.0f && col_list_temp->Is_Included(COL_VTYPE_BLOCKING)) {
                // A flat floor can still support the trailing edge at a seam.
                delete col_list_temp;
                slope_shift = 0.0f;
                col_list_temp = Collision_Check_Relative(x_step, 0.0f, 0.0f, 0.0f, COLLIDE_COMPLETE, &sprite_list);
            }

            bool collision_found = false;

            // stop on everything
            if (stop_on_internal) {
                if (col_list_temp->size()) {
                    collision_found = true;
                }
            }
            // stop only on blocking
            else {
                if (col_list_temp->Is_Included(COL_VTYPE_BLOCKING)) {
                    collision_found = true;
                }
                // remove internal collision from further checks
                else if (col_list_temp->objects.size()) {
                    for (ObjectCollisionList::iterator itr = col_list_temp->objects.begin(); itr != col_list_temp->objects.end(); ++itr) {
                        ObjectCollision* col = (*itr);

                        if (col->m_valid_type != COL_VTYPE_INTERNAL) {
                            continue;
                        }

                        // find in sprite list
                        SpriteList::iterator sprite_itr = std::find(sprite_list.begin(), sprite_list.end(), col->m_obj);

                        // not found
                        if (sprite_itr == sprite_list.end()) {
                            continue;
                        }

                        sprite_list.erase(sprite_itr);
                    }

                    // if no objects left
                    if (sprite_list.empty()) {
                        // move to final position
                        m_pos_x = final_pos_x;
                    }
                }
            }

            if (slope_shift == 0.0f && x_step != 0.0f) {
                const bool left = x_step < 0.0f;
                set_step_direction(*col_list_temp, left ? DIR_LEFT : DIR_RIGHT,
                                   left ? Is_Collision_Left : Is_Collision_Right);
            }

            if (col_list_temp->size()) {
                col_list->objects.insert(col_list->objects.end(), col_list_temp->objects.begin(), col_list_temp->objects.end());
                col_list_temp->objects.clear();
            }

            delete col_list_temp;

            if (!collision_found) {
                m_pos_x += x_step;
                m_pos_y += slope_shift;
                final_pos_y += slope_shift;

                if ((step_size_x > 0.0f && final_pos_x <= m_pos_x) || (step_size_x < 0.0f && final_pos_x >= m_pos_x)) {
                    m_pos_x = final_pos_x;
                    move_x_valid = false;
                    step_size_x = 0.0f;
                }

                // update collision rects
                Update_Position_Rect();
            }
            // collision found
            else {
                step_size_x = 0.0f;
                move_x_valid = false;
            }
        }

        if (move_y_valid) {
            // nothing to do
            if (Is_Float_Equal(step_size_y, 0.0f)) {
                move_y_valid = false;
                continue;
            }

            const float remaining_y = final_pos_y - m_pos_y;
            float y_step = std::clamp(step_size_y, std::min(0.0f, remaining_y), std::max(0.0f, remaining_y));
            SlopeSurface landing;
            if (!slopes.empty() && step_size_y > 0.0f) {
                const float feet = m_col_rect.m_y + m_col_rect.m_h;
                landing = Find_Slope_Surface(slopes, m_col_rect.m_x, m_col_rect.m_w,
                                             feet - slope_contact, feet + y_step + slope_gap);
                if (landing.slope)
                    y_step = landing.height - slope_gap - feet;
            }

            // collision check
            GLRect next_rect(m_col_rect);
            next_rect.m_y += y_step;
            auto* col_list_temp = Collision_Check(next_rect, COLLIDE_COMPLETE, &sprite_list, y_step < 0.0f);

            bool collision_found = false;

            // stop on everything
            if (stop_on_internal) {
                if (col_list_temp->size()) {
                    collision_found = true;
                }
            }
            // stop only on blocking
            else {
                if (col_list_temp->Is_Included(COL_VTYPE_BLOCKING)) {
                    collision_found = true;
                }
                // remove internal collision from further checks
                else if (col_list_temp->objects.size()) {
                    for (ObjectCollisionList::iterator itr = col_list_temp->objects.begin(); itr != col_list_temp->objects.end(); ++itr) {
                        ObjectCollision* col = (*itr);

                        if (col->m_valid_type != COL_VTYPE_INTERNAL) {
                            continue;
                        }

                        // find in sprite list
                        SpriteList::iterator sprite_itr = std::find(sprite_list.begin(), sprite_list.end(), col->m_obj);

                        // not found
                        if (sprite_itr == sprite_list.end()) {
                            continue;
                        }

                        sprite_list.erase(sprite_itr);

                        // if no objects left
                        if (sprite_list.empty()) {
                            // move to final position
                            m_pos_y = final_pos_y;
                        }
                    }
                }
            }

            if (y_step != 0.0f) {
                const bool up = y_step < 0.0f;
                set_step_direction(*col_list_temp, up ? DIR_UP : DIR_DOWN,
                                   up ? Is_Collision_Top : Is_Collision_Bottom);
            }

            if (!collision_found) {
                m_pos_y += y_step;

                if (landing.slope) {
                    move_y_valid = false;
                    step_size_y = 0.0f;
                }
                else if ((step_size_y > 0.0f && final_pos_y <= m_pos_y) || (step_size_y < 0.0f && final_pos_y >= m_pos_y)) {
                    m_pos_y = final_pos_y;
                    move_y_valid = false;
                    step_size_y = 0.0f;
                }

                // update collision rects
                Update_Position_Rect();
            }
            // collision found
            else {
                step_size_y = 0.0f;
                move_y_valid = false;
            }

            if (!stop_on_internal) {
                auto& contacts = col_list_temp->objects;
                contacts.erase(std::remove_if(contacts.begin(), contacts.end(), [&](ObjectCollision* contact) {
                    if (contact->m_valid_type != COL_VTYPE_LIFT)
                        return false;
                    // Lifting is a movement effect, never a speculative query result.
                    if (!collision_found) {
                        auto* lifted = contact->m_obj;
                        if (auto* ball = dynamic_cast<Ball*>(lifted)) {
                            ball->Set_On_Top(this, false);
                        }
                        else if (auto* rider = dynamic_cast<MovingSprite*>(lifted)) {
                            rider->Track_Ground(*this);
                            sprite_list.erase(std::remove(sprite_list.begin(), sprite_list.end(), lifted), sprite_list.end());
                        }
                    }
                    delete contact;
                    return true;
                }), contacts.end());
            }

            if (col_list_temp->size()) {
                col_list->objects.insert(col_list->objects.end(), col_list_temp->objects.begin(), col_list_temp->objects.end());
                col_list_temp->objects.clear();
            }

            delete col_list_temp;
        }
    }

    return col_list;
}

void MovingSprite::Col_Move(float move_x, float move_y, bool real /* = false */, bool force /* = false */, bool check_on_ground /* = true */)
{
    // no need to move
    if (Is_Float_Equal(move_x, 0.0f) && Is_Float_Equal(move_y, 0.0f)) {
        return;
    }

    // invalid collision rect
    if (Is_Float_Equal(m_col_rect.m_w, 0.0f) || Is_Float_Equal(m_col_rect.m_h, 0.0f)) {
        return;
    }

    // use speedfactor
    if (!real) {
        move_x *= pFramerate->m_speed_factor;
        move_y *= pFramerate->m_speed_factor;
    }

    // Check for collisions only when the sprite belongs to a scene.
    if (!force && m_sprite_manager) {
        // get all possible colliding items
        GLRect complete_rect = m_col_rect;

        if (move_x > 0.0f) {
            complete_rect.m_w += move_x;
        }
        else {
            complete_rect.m_x += move_x;
            complete_rect.m_w -= move_x;
        }

        if (move_y > 0.0f) {
            complete_rect.m_h += move_y;
        }
        else {
            complete_rect.m_y += move_y;
            complete_rect.m_h -= move_y;
        }

        // A diagonal surface can raise or lower the mover during a horizontal step.
        if (m_gravity_direction == DIR_DOWN && m_can_be_on_ground && !m_passthrough_terrain && move_y >= 0.0f && move_x != 0.0f) {
            const float reach = std::abs(move_x);
            complete_rect.m_y -= reach;
            complete_rect.m_h += reach * 2.0f;
        }
        SpriteList sprite_list;
        m_sprite_manager->Get_Colliding_Objects(sprite_list, complete_rect, true, this);

        // step size
        float step_size_x = move_x;
        float step_size_y = move_y;

        // check if object collision rect is smaller as the position check size
        if (step_size_x > m_col_rect.m_w) {
            step_size_x = m_col_rect.m_w;
        }
        else if (step_size_x < -m_col_rect.m_w) {
            step_size_x = -m_col_rect.m_w;
        }

        if (step_size_y > m_col_rect.m_h) {
            step_size_y = m_col_rect.m_h;
        }
        else if (step_size_y < -m_col_rect.m_h) {
            step_size_y = -m_col_rect.m_h;
        }

        float final_pos_x = m_pos_x + move_x;
        float final_pos_y = m_pos_y + move_y;

        // move in big steps
        ObjectCollisionType* col_list = Col_Move_in_Steps(move_x, move_y, step_size_x, step_size_y, final_pos_x, final_pos_y, sprite_list, true);

        // if a collision is found enter pixel checking
        if (col_list && col_list->size()) {
            // change to pixel checking
            if (step_size_x < -1.0f) {
                step_size_x = -1.0f;
            }
            else if (step_size_x > 1.0f) {
                step_size_x = 1.0f;
            }

            if (step_size_y < -1.0f) {
                step_size_y = -1.0f;
            }
            else if (step_size_y > 1.0f) {
                step_size_y = 1.0f;
            }

            delete col_list;
            col_list = Col_Move_in_Steps(move_x, move_y, step_size_x, step_size_y, final_pos_x, final_pos_y, sprite_list);

            Add_Collisions(col_list, true);
        }

        if (col_list) {
            delete col_list;
        }
    }
    // don't check for collisions
    else {
        m_pos_x += move_x;
        m_pos_y += move_y;
        Update_Position_Rect();
    }

    // if check on ground
    if (check_on_ground) {
        Check_on_Ground();
    }

    // check/handle if moved out of level rect
    Check_And_Handle_Out_Of_Level(move_x, move_y);
}

void MovingSprite::Add_Velocity(const float x, const float y, const bool real /* = false */)
{
    if (real) {
        m_velx += x;
        m_vely += y;
    }
    else {
        m_velx += x * pFramerate->m_speed_factor;
        m_vely += y * pFramerate->m_speed_factor;
    }
}

void MovingSprite::Add_Velocity_X(const float x, const bool real /* = false */)
{
    if (real) {
        m_velx += x;
    }
    else {
        m_velx += x * pFramerate->m_speed_factor;
    }
}

void MovingSprite::Add_Velocity_Y(const float y, const bool real /* = false */)
{
    if (real) {
        m_vely += y;
    }
    else {
        m_vely += y * pFramerate->m_speed_factor;
    }
}

void MovingSprite::Turn_Around(ObjectDirection col_dir /* = DIR_UNDEFINED */)
{
    // check if the collision direction is not in front
    if (col_dir != DIR_UNDEFINED && m_direction != DIR_UNDEFINED && m_direction != col_dir) {
        return;
    }

    // reverse velocity
    if (m_direction == DIR_LEFT || m_direction == DIR_RIGHT) {
        m_velx *= -1;
    }
    else if (m_direction == DIR_UP || m_direction == DIR_DOWN) {
        m_vely *= -1;
    }
    else {
        m_velx *= -1;
        m_vely *= -1;
    }

    m_direction = Get_Opposite_Direction(m_direction);
}

void MovingSprite::Update(void)
{
    if (m_freeze_counter > 0.0f) {
        m_freeze_counter -= pFramerate->m_speed_factor;

        if (m_freeze_counter <= 0.0f) {
            // todo : Event_Freeze_Ended()
            m_freeze_counter = 0.0f;
            Update_Valid_Update();
        }
    }

    Update_Gravity();
}

bool MovingSprite::Set_Gravity_Direction(ObjectDirection direction)
{
    if (direction != DIR_DOWN && direction != DIR_UP && direction != DIR_LEFT && direction != DIR_RIGHT)
        return false;
    if (m_gravity_direction != direction) {
        m_gravity_direction = direction;
        Reset_On_Ground();
    }
    return true;
}

int MovingSprite::Gravity_Rotation() const
{
    switch (m_gravity_direction) {
    case DIR_LEFT: return 90;
    case DIR_UP: return 180;
    case DIR_RIGHT: return 270;
    default: return 0;
    }
}

ObjectDirection MovingSprite::To_Gravity_Local_Direction(ObjectDirection world_direction) const
{
    const ObjectDirection clockwise[] = {DIR_UP, DIR_RIGHT, DIR_DOWN, DIR_LEFT};
    const auto* index = std::find(std::begin(clockwise), std::end(clockwise), world_direction);
    if (index == std::end(clockwise))
        return world_direction;

    return clockwise[(index - std::begin(clockwise) + 4 - Gravity_Rotation() / 90) % 4];
}

void MovingSprite::Apply_Gravity(float acceleration)
{
    if (m_ignore_gravity || Is_Float_Equal(m_gravity_max, 0.0f) || m_gravity_scale == 0.0f)
        return;

    const float scene_scale = m_sprite_manager ? m_sprite_manager->Get_Gravity_Scale() : 1.0f;
    if (scene_scale == 0.0f)
        return;

    const double scale = static_cast<double>(m_gravity_scale) * scene_scale;
    const double largest = std::numeric_limits<float>::max();
    const float terminal_velocity = static_cast<float>(std::clamp(m_gravity_max * scale, -largest, largest));
    const bool horizontal = m_gravity_direction == DIR_LEFT || m_gravity_direction == DIR_RIGHT;
    const float sign = m_gravity_direction == DIR_UP || m_gravity_direction == DIR_LEFT ? -1.0f : 1.0f;
    float& velocity = horizontal ? m_velx : m_vely;
    if (velocity * sign < terminal_velocity) {
        const float scaled_acceleration = static_cast<float>(std::min(acceleration * scale, largest));
        velocity = sign * std::min(velocity * sign + scaled_acceleration * pFramerate->m_speed_factor,
                                   terminal_velocity);
    }
}

void MovingSprite::Update_Gravity(void)
{
    // Shortcut if this object is not subject to gravity at all
    if (Is_Float_Equal(m_gravity_max, 0.0f))
        return;

    if (!m_ground_object) {
        Apply_Gravity(1.5f);
    }
    // has ground object
    else {
        // Stop movement into the supporting surface while preserving tangential velocity.
        switch (m_gravity_direction) {
        case DIR_LEFT: m_velx = std::max(m_velx, 0.0f); break;
        case DIR_RIGHT: m_velx = std::min(m_velx, 0.0f); break;
        case DIR_UP: m_vely = std::max(m_vely, 0.0f); break;
        default: m_vely = std::min(m_vely, 0.0f); break;
        }
    }
}

void MovingSprite::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    bool create_request = false;

    if (!request) {
        create_request = true;
        // create request
        request = new SurfaceRequest();
    }

    Sprite::Draw(request);

    if (!editor_enabled) {
        // frozen
        if (m_freeze_counter) {
            request->m_combine_type = GL_ADD;

            float counter_add = m_freeze_counter;

            if (counter_add > 1000.0f) {
                counter_add = 1000.0f;
            }

            request->m_combine_color[0] = counter_add * 0.003f;
            request->m_combine_color[1] = counter_add * 0.003f;
            request->m_combine_color[2] = counter_add * 0.0099f;
        }
    }

    if (create_request) {
        // add request
        pRenderer->Add(request);
    }
}

ObjectCollisionType* MovingSprite::Collision_Check_Absolute(const float x, const float y, const float w /* = 0 */, const float h /* = 0 */, const ColCheckType check_type /* = COLLIDE_COMPLETE */, SpriteList* objects /* = NULL */)
{
    const GLRect new_rect(x, y, w > 0.0f ? w : m_col_rect.m_w,
                          h > 0.0f ? h : m_col_rect.m_h);

    // visual debugging
    if (game_debug) {
        // create request
        RectRequest* request = new RectRequest();

        pVideo->Draw_Rect(&new_rect, m_pos_z + 0.00001f, &green, request);
        request->m_no_camera = false;

        request->m_blend_sfactor = GL_SRC_COLOR;
        request->m_blend_dfactor = GL_DST_ALPHA;


        // add request
        pRenderer->Add(request);
    }

    // return collisions list
    return Collision_Check(new_rect, check_type, objects);
}

bool MovingSprite::Ignores_Terrain(const Sprite* sprite) const
{
    return m_passthrough_terrain && sprite &&
        (sprite->m_massive_type == MASS_MASSIVE || sprite->m_massive_type == MASS_HALFMASSIVE) &&
        (sprite->Is_Basic_Sprite() || dynamic_cast<const Slope*>(sprite));
}

ObjectCollisionType* MovingSprite::Collision_Check(const GLRect& new_rect, const ColCheckType check_type,
                                                   SpriteList* objects, bool include_lift_contacts)
{
    // blocking collisions list
    ObjectCollisionType* col_list = new ObjectCollisionType();

    // no width or height is invalid
    if (Is_Float_Equal(new_rect.m_w, 0.0f) || Is_Float_Equal(new_rect.m_h, 0.0f)) {
        return col_list;
    }

    Sprite* scene_player = nullptr;
    // Use the scene's objects unless the caller supplied a list.
    if (!objects) {
        if (!m_sprite_manager)
            return col_list;
        objects = &m_sprite_manager->objects;

        // Include the separately managed scene player, excluding self-contact.
        scene_player = m_sprite_manager->Get_Scene_Player();
        if (scene_player && scene_player != this && scene_player->m_active &&
            new_rect.Intersects(scene_player->m_col_rect)) {
            // validate
            CollisionValidType col_valid = Validate_Collision(scene_player);
            if (col_valid == COL_VTYPE_LIFT && !include_lift_contacts)
                col_valid = COL_VTYPE_NOT_VALID;

            // ignore internal collisions
            if (check_type == COLLIDE_ONLY_BLOCKING) {
                if (col_valid == COL_VTYPE_INTERNAL) {
                    col_valid = COL_VTYPE_NOT_VALID;
                }
            }
            // ignore blocking collisions
            else if (check_type == COLLIDE_ONLY_INTERNAL) {
                if (col_valid == COL_VTYPE_BLOCKING) {
                    col_valid = COL_VTYPE_NOT_VALID;
                }
            }

            // valid collision
            if (col_valid != COL_VTYPE_NOT_VALID) {
                // add to list
                col_list->Add(Create_Collision_Object(this, scene_player, col_valid));
            }
        }
    }

    // Check objects
    for (SpriteList::iterator itr = objects->begin(); itr != objects->end(); ++itr) {
        // get object pointer
        Sprite* level_object = (*itr);

        // Slopes are tested separately. Inactive objects do not participate in movement.
        if (this == level_object || scene_player == level_object || !level_object->m_active ||
            level_object->m_auto_destroy || Ignores_Terrain(level_object)) {
            continue;
        }

        // if rects don't touch
        if (!new_rect.Intersects(level_object->m_col_rect) || dynamic_cast<Slope*>(level_object)) {
            continue;
        }

        // if undefined, hud or animation
        if (level_object->m_sprite_array == ARRAY_UNDEFINED || level_object->m_sprite_array == ARRAY_HUD || level_object->m_sprite_array == ARRAY_ANIM) {
            continue;
        }

        // Ignore dead enemies, checking the class before reading enemy state.
        if (level_object->m_sprite_array == ARRAY_ENEMY) {
            if (const auto* enemy = dynamic_cast<const Enemy*>(level_object); enemy && enemy->m_dead)
                continue;
        }

        // validate
        CollisionValidType col_valid = Validate_Collision(level_object);

        // not a valid collision
        if (col_valid == COL_VTYPE_NOT_VALID || (col_valid == COL_VTYPE_LIFT && !include_lift_contacts)) {
            continue;
        }

        // ignore internal collisions
        if (check_type == COLLIDE_ONLY_BLOCKING) {
            if (col_valid == COL_VTYPE_INTERNAL) {
                continue;
            }
        }
        // ignore blocking collisions
        else if (check_type == COLLIDE_ONLY_INTERNAL) {
            if (col_valid == COL_VTYPE_BLOCKING) {
                continue;
            }
        }

        // add to list
        col_list->Add(Create_Collision_Object(this, level_object, col_valid));
    }

    return col_list;
}

void MovingSprite::Check_And_Handle_Out_Of_Level(const float move_x, const float move_y)
{
    if (Is_Out_Of_Level_Left(move_x)) {
        Handle_out_of_Level(DIR_LEFT);
    }
    else if (Is_Out_Of_Level_Right(move_x)) {
        Handle_out_of_Level(DIR_RIGHT);
    }

    if (Is_Out_Of_Level_Top(move_y)) {
        Handle_out_of_Level(DIR_TOP);
    }
    else if (Is_Out_Of_Level_Bottom(move_y)) {
        Handle_out_of_Level(DIR_BOTTOM);
    }
}

const GLRect* MovingSprite::Get_Movement_Bounds() const
{
    if (!m_sprite_manager)
        return nullptr;
    if (pActive_Camera && pActive_Camera->m_sprite_manager == m_sprite_manager)
        return &pActive_Camera->m_limit_rect;
    if (const auto* level = m_sprite_manager->Get_Owning_Level())
        return &level->Get_Camera_Limits();
    return nullptr;
}

bool MovingSprite::Constrain_To_Level_Side(ObjectDirection direction)
{
    const auto* bounds = Get_Movement_Bounds();
    if (!bounds)
        return false;

    if (direction == DIR_LEFT)
        Set_Pos_X(bounds->m_x - m_col_pos.m_x);
    else if (direction == DIR_RIGHT)
        Set_Pos_X(bounds->m_x + bounds->m_w - m_col_pos.m_x - m_col_rect.m_w - 0.01f);
    else
        return false;
    return true;
}

bool MovingSprite::Is_Out_Of_Level_Left(const float move_x) const
{
    const auto* bounds = Get_Movement_Bounds();
    return bounds && m_col_rect.m_x < bounds->m_x &&
           m_col_rect.m_x - (move_x - 0.00001f) >= bounds->m_x;
}

bool MovingSprite::Is_Out_Of_Level_Right(const float move_x) const
{
    const auto* bounds = Get_Movement_Bounds();
    if (!bounds)
        return false;
    const float right = bounds->m_x + bounds->m_w;
    const float edge = m_col_rect.m_x + m_col_rect.m_w;
    return edge > right && edge - (move_x + 0.00001f) <= right;
}

bool MovingSprite::Is_Out_Of_Level_Top(const float move_y) const
{
    const auto* bounds = Get_Movement_Bounds();
    if (!bounds)
        return false;
    const float top = bounds->m_y + bounds->m_h;
    return m_col_rect.m_y < top && m_col_rect.m_y - (move_y - 0.00001f) >= top;
}

bool MovingSprite::Is_Out_Of_Level_Bottom(const float move_y) const
{
    const auto* bounds = Get_Movement_Bounds();
    const float edge = m_col_rect.m_y + m_col_rect.m_h;
    return bounds && edge > bounds->m_y && edge - (move_y + 0.00001f) <= bounds->m_y;
}

void MovingSprite::Reset_On_Ground()
{
    if (!m_ground_object)
        return;

    auto& riders = m_ground_object->m_ground_riders;
    const auto rider = std::find(riders.begin(), riders.end(), this);
    if (rider != riders.end())
        riders.erase(rider);
    m_ground_object = nullptr;
}

void MovingSprite::Restore_Ground_Contact(bool grounded)
{
    Reset_On_Ground();
    if (grounded && m_active && !m_auto_destroy)
        Check_on_Ground();
}

void MovingSprite::Track_Ground(Sprite& support)
{
    if (m_ground_object == &support)
        return;

    Reset_On_Ground();
    support.m_ground_riders.push_back(this);
    m_ground_object = &support;
}

bool MovingSprite::Set_On_Ground(Sprite* obj, bool set_on_top /* = true */)
{
    // A ground contact may only bind live sprites in the same scene.
    if (!obj || !m_sprite_manager || obj->m_sprite_manager != m_sprite_manager ||
        !obj->m_active || obj->m_auto_destroy || !m_can_be_on_ground || Ignores_Terrain(obj)) {
        return false;
    }

    // if wanted object can't be ground object
    if (!obj->m_can_be_ground) {
        return false;
    }

    // set groundobject
    Track_Ground(*obj);
    // set on top
    if (set_on_top) {
        Set_On_Top(m_ground_object, false);
    }

    return true;
}

void MovingSprite::Check_on_Ground(void)
{
    // Ground contacts require a bound scene.
    if (!m_sprite_manager || !m_can_be_on_ground) {
        return;
    }

    if (m_sprite_array != ARRAY_ENEMY && m_sprite_array != ARRAY_ACTIVE && !dynamic_cast<LevelPlayer*>(this)) {
        return;
    }

    if (m_gravity_direction != DIR_DOWN) {
        Reset_On_Ground();
        if (m_state == STA_FLY || m_state == STA_OBJ_LINKED)
            return;

        GLRect contact = m_col_rect;
        switch (m_gravity_direction) {
        case DIR_LEFT:
            if (m_velx > 0.0f) return;
            contact.m_x -= 1.0f;
            contact.m_w = 1.0f;
            break;
        case DIR_RIGHT:
            if (m_velx < 0.0f) return;
            contact.m_x += contact.m_w;
            contact.m_w = 1.0f;
            break;
        default:
            if (m_vely > 0.0f) return;
            contact.m_y -= 1.0f;
            contact.m_h = 1.0f;
            break;
        }

        // Floors' one-way ramps and platforms only support downward gravity.
        SpriteList candidates;
        m_sprite_manager->Get_Colliding_Objects(candidates, contact, false, this);
        for (auto* candidate : candidates) {
            if (candidate->m_active && candidate->m_massive_type == MASS_MASSIVE &&
                !dynamic_cast<Slope*>(candidate) && Validate_Collision(candidate) == COL_VTYPE_BLOCKING &&
                Set_On_Ground(candidate, false))
                break;
        }
        return;
    }

    // A hitbox change can trigger this check while the sprite is still rising.
    if (m_vely < 0.0f) {
        Reset_On_Ground();
        return;
    }

    // if ground object
    if (m_ground_object && !dynamic_cast<Slope*>(m_ground_object)) {
        GLRect rect2(m_col_rect.m_x, m_col_rect.m_y + m_col_rect.m_h, m_col_rect.m_w, 1.0f);

        // if on ground object
        if (m_ground_object->m_col_rect.Intersects(rect2) && m_ground_object->m_can_be_ground) {
            return;
        }
    }

    // A slope's bounding box is not its supporting surface.
    if (!m_passthrough_terrain && m_state != STA_FLY && m_state != STA_OBJ_LINKED) {
        const float feet = m_col_rect.m_y + m_col_rect.m_h;
        const auto surface = Find_Slope_Surface(m_sprite_manager->objects, m_col_rect.m_x, m_col_rect.m_w,
                                                feet - slope_contact, feet + slope_contact);
        if (surface.slope && Set_On_Ground(surface.slope, false)) {
            m_vely = 0.0f;
            return;
        }
    }
    if (dynamic_cast<Slope*>(m_ground_object))
        Reset_On_Ground();

    // don't check if flying or linked
    if (m_state == STA_FLY || m_state == STA_OBJ_LINKED) {
        return;
    }

    // new onground check
    ObjectCollisionType* col_list = Collision_Check_Relative(0.0f, m_col_rect.m_h, 0.0f, 1.0f, COLLIDE_ONLY_BLOCKING);

    Reset_On_Ground();

    // possible ground objects
    for (ObjectCollisionList::iterator itr = col_list->objects.begin(); itr != col_list->objects.end(); ++itr) {
        ObjectCollision* col = (*itr);

        // ground collision found
        if (col->m_direction == DIR_BOTTOM) {
            if (Set_On_Ground(col->m_obj)) {
                // send collision ( needed for falling platform )
                Send_Collision(col);
                break;
            }
        }
    }

    delete col_list;
}

void MovingSprite::Update_Anti_Stuck(void)
{
    // collision count
    ObjectCollisionType* col_list = Collision_Check(&m_col_rect, COLLIDE_ONLY_BLOCKING);

    // check collisions
    for (ObjectCollisionList::iterator itr = col_list->objects.begin(); itr != col_list->objects.end(); ++itr) {
        ObjectCollision* collision = (*itr);
        Sprite* col_obj = collision->m_obj;

        if (collision->m_array == ARRAY_ENEMY || (collision->m_array == ARRAY_ACTIVE && (col_obj->m_massive_type == MASS_HALFMASSIVE || col_obj->m_massive_type == MASS_CLIMBABLE))) {
            continue;
        }

        TSC_DEBUG_LOG("Anti Stuck detected object " << col_obj->Create_Name() << " on "
                      << Get_Direction_Name(collision->m_direction) << " side\n");

        if (collision->m_direction == DIR_LEFT) {
            Col_Move(1.0f, 0.0f, false, true);
        }
        else if (collision->m_direction == DIR_RIGHT) {
            Col_Move(-1.0f, 0.0f, false, true);
        }
        else if (collision->m_direction == DIR_UP) {
            Col_Move(0.0f, 1.0f, false, true);
        }
        else if (collision->m_direction == DIR_DOWN) {
            Col_Move(0.0f, -1.0f, false, true);
        }
    }

    delete col_list;
}

void MovingSprite::Collide_Move(void)
{
    if (!Can_Update_In_Range()) {
        return;
    }

    // move and create collision data
    Col_Move(m_velx, m_vely);

    Move_With_Ground();
}

void MovingSprite::Move_With_Ground(void)
{
    if (m_ground_object && m_ground_object->Get_Conveyor_Speed() != 0.0f) {
        Check_on_Ground();
        if (m_ground_object && m_ground_object->m_active) {
            const float belt_speed = m_ground_object->Get_Conveyor_Speed();
            if (belt_speed != 0.0f) {
                Col_Move(belt_speed, 0.0f);
                return;
            }
        }
    }


    if (!m_ground_object || (m_ground_object->m_sprite_array != ARRAY_ACTIVE && m_ground_object->m_sprite_array != ARRAY_ENEMY)) {  // || m_ground_object->sprite_array == ARRAY_MASSIVE
        return;
    }

    MovingSprite* moving_ground_object = dynamic_cast<MovingSprite*>(m_ground_object);

    // invalid moving sprite
    if (!moving_ground_object) {
        return;
    }

    // does not move
    if (Is_Float_Equal(moving_ground_object->m_velx, 0.0f) && Is_Float_Equal(moving_ground_object->m_vely, 0.0f)) {
        return;
    }

    // Check support again before applying the platform's movement.
    Check_on_Ground();
    const bool lost_support = m_ground_object != moving_ground_object;
    if (lost_support) {
        if (m_ground_object || m_gravity_direction != DIR_DOWN || !m_can_be_on_ground ||
            m_state == STA_FLY || m_state == STA_OBJ_LINKED)
            return;

        // The platform may already have moved this frame. Follow it only if
        // applying the same movement would bring our feet back onto it.
        const float speed = pFramerate->m_speed_factor;
        const GLRect feet(m_col_rect.m_x + moving_ground_object->m_velx * speed,
                          m_col_rect.m_y + m_col_rect.m_h + moving_ground_object->m_vely * speed,
                          m_col_rect.m_w, 1.0f);
        if (!moving_ground_object->m_active || !moving_ground_object->m_can_be_ground ||
            !moving_ground_object->m_col_rect.Intersects(feet))
            return;
    }

    // Save the vertical position to detect a blocked upward move.
    const float posy_orig = m_pos_y;
    /* stop object from getting stopped of the moving object which did not yet move itself
     * for example the player always moves as last
    */
    bool is_massive = false;
    if (moving_ground_object->m_massive_type == MASS_MASSIVE) {
        moving_ground_object->m_massive_type = MASS_PASSIVE;
        is_massive = true;
    }
    // move
    Col_Move(moving_ground_object->m_velx, moving_ground_object->m_vely, false, false, false);

    if (is_massive) {
        moving_ground_object->m_massive_type = MASS_MASSIVE;
    }
    if (lost_support)
        Check_on_Ground();
    // if ground object is moving up
    if (moving_ground_object->m_vely < -0.01f) {
        // test if we could not move upwards because something did block us in Col_Move()
        if (Is_Float_Equal(m_pos_y, posy_orig)) {
            // massive
            if (moving_ground_object->m_massive_type == MASS_MASSIVE) {
                // got crunched
                DownGrade(true);
            }
            // halfmassive
            else if (moving_ground_object->m_massive_type == MASS_HALFMASSIVE) {
                // lost ground
                Move(0.0f, 1.9f, true);
                Reset_On_Ground();
            }
        }
    }
}

void MovingSprite::Freeze(float freeze_time /* = speedfactor_fps * 10 */)
{
    m_freeze_counter = freeze_time;

    // apply resistance
    if (m_ice_resistance > 0.0f) {
        m_freeze_counter *= (m_ice_resistance * -1) + 1;
    }

    Update_Valid_Update();
}

void MovingSprite::Update_Rotation_Hor(bool start_rotation /* = false */)
{
    switch (m_direction) {
    case DIR_LEFT: {
        Set_Facing_Mirror(false);
        break;
    }
    case DIR_RIGHT: {
        Set_Facing_Mirror(true);
        break;
    }
    case DIR_UP: {
        Set_Facing_Mirror(false);
        break;
    }
    case DIR_DOWN: {
        Set_Facing_Mirror(true);
        break;
    }
    case DIR_HORIZONTAL: {
        // left
        if (m_velx < 0.0f) {
            Set_Facing_Mirror(false);
        }
        // right
        else if (m_velx > 0.0f) {
            Set_Facing_Mirror(true);
        }
        break;
    }
    case DIR_VERTICAL: {
        // up
        if (m_vely < 0.0f) {
            Set_Facing_Mirror(false);
        }
        // down
        else if (m_vely > 0.0f) {
            Set_Facing_Mirror(true);
        }
        break;
    }
    default: {
        // not supported
        return;
    }
    }

    if (start_rotation) {
        Remember_Facing();
    }
}

void MovingSprite::Handle_Move_Object_Collision(const ObjectCollision* collision)
{
    // if not massive
    if (m_massive_type != MASS_MASSIVE) {
        return;
    }

    if (collision->m_array != ARRAY_ENEMY && collision->m_array != ARRAY_PLAYER) {
        return;
    }

    auto* obj = dynamic_cast<MovingSprite*>(collision->m_obj);
    if (!obj) {
        return;
    }

    // These enemy types handle their own contacts with moving terrain.
    if (collision->m_array == ARRAY_ENEMY &&
        (dynamic_cast<Thromp*>(obj) || dynamic_cast<Eato*>(obj) ||
         dynamic_cast<Flyon*>(obj) || dynamic_cast<StaticEnemy*>(obj))) {
        return;
    }

    // top collision is handled in MovingSprite::Collide_Move()
    if (collision->m_direction == DIR_BOTTOM) {
        if (obj->m_ground_object && obj->m_ground_object->m_massive_type == MASS_MASSIVE) {
            // got crunched
            obj->DownGrade(true);
        }
        else {
            // move
            obj->Col_Move(0.0f, m_vely, false, false, false);
        }
    }
    else if ((collision->m_direction == DIR_LEFT && m_velx < 0.0f) || (collision->m_direction == DIR_RIGHT && m_velx > 0.0f)) {
        // save posx for possible can not move test
        float posx_orig = obj->m_pos_x;
        // move with check on ground
        obj->Col_Move(m_velx, 0.0f, false, false);

        // A blocked sideways push crushes the object.
        if (Is_Float_Equal(obj->m_pos_x, posx_orig)) {
            // got crunched
            obj->DownGrade(true);
        }
    }
}

CollisionValidType MovingSprite::Validate_Collision(Sprite* obj)
{
    if (obj->m_massive_type == MASS_MASSIVE) {
        return COL_VTYPE_BLOCKING;
    }
    else if (obj->m_massive_type == MASS_HALFMASSIVE) {
        // if moving downwards and the object is on bottom
        if (m_vely >= 0.0f && Is_On_Top(obj)) {
            return COL_VTYPE_BLOCKING;
        }
    }

    return COL_VTYPE_NOT_VALID;
}

CollisionValidType MovingSprite::Validate_Collision_Ghost(Sprite* obj)
{
    auto* box = dynamic_cast<BaseBox*>(obj);
    if (box && box->m_box_invisible == BOX_GHOST) {
        // Enemies ignore ghost objects.
        // TODO: Allow ghost enemies to interact with ghost boxes.
        if (m_sprite_array == ARRAY_ENEMY) {
            return COL_VTYPE_NOT_VALID;
        }

        // Non-player objects follow ghost visibility in their own scene.
        if (!m_sprite_manager || m_sprite_manager != box->m_sprite_manager ||
            !m_sprite_manager->Has_Ghost_Player()) {
            return COL_VTYPE_NOT_VALID;
        }
    }

    return COL_VTYPE_NOT_POSSIBLE;
}

CollisionValidType MovingSprite::Validate_Rider_Collision(Sprite* sprite, CollisionValidType fallback)
{
    auto* player = dynamic_cast<LevelPlayer*>(sprite);
    MovingSprite* rider = player;
    if (!rider)
        rider = dynamic_cast<Enemy*>(sprite);
    if (!rider)
        return COL_VTYPE_NOT_POSSIBLE;

    // Avoid picking up a player at the start of a jump. See LevelPlayer::Handle_Collision_Massive.
    if (player && player->m_jump_power > 6.0f)
        return fallback;

    // A platform's artwork direction can differ from its velocity on a path.
    if (m_vely < 0.0f && rider->m_vely > m_vely && rider->m_gravity_direction == DIR_DOWN &&
        rider->m_can_be_on_ground && Is_Collision_Top(m_col_rect, rider->m_col_rect)) {
        // halfmassive
        if (m_massive_type == MASS_HALFMASSIVE) {
            // only if no ground
            if (!rider->m_ground_object) {
                return COL_VTYPE_BLOCKING;
            }
        }
        // massive
        else if (m_massive_type == MASS_MASSIVE) {
            // always pick up
            if (rider->m_ground_object != this)
                return COL_VTYPE_LIFT;
        }
    }

    return fallback;
}

void MovingSprite::Send_Collision(const ObjectCollision* collision, bool handle_now /* = false */)
{
    // Only a live sprite bound to a scene can forward a contact.
    if (!collision || !m_sprite_manager || !m_active || m_auto_destroy) {
        return;
    }

    /* if collision is received ignore it
     * a received collision can't create another received collision
     * only a self detected collision can create a received collision
    */
    if (collision->m_received) {
        return;
    }

    // The scene player has no object-array slot. Other player actors do.
    const bool scene_player = m_sprite_array == ARRAY_PLAYER && m_sprite_manager->Get_Scene_Player() == this;
    const int my_number = scene_player ? -1 : m_sprite_manager->Get_Array_Num(this);
    if (!scene_player && my_number < 0)
        return;

    ObjectCollision target = *collision;
    if (!target.Resolve_Target(m_sprite_manager))
        return;
    Sprite* target_obj = target.m_obj;

    // check if this is already in list
    if (target_obj->Is_Collision_Included(Get_Collision_Id())) {
        return;
    }

    // create the new collision
    ObjectCollision* new_collision = new ObjectCollision();
    // this is a received collision
    new_collision->m_received = true;
    new_collision->m_touch_notified = collision->m_touch_notified;

    new_collision->Set_Target(*this, my_number);

    // set direction
    if (collision->m_direction != DIR_UNDEFINED) {
        new_collision->m_direction = Get_Opposite_Direction(collision->m_direction);
    }

    // handle now
    if (handle_now) {
        target_obj->Handle_Collision(new_collision);
        delete new_collision;
    }
    // add collision to the list
    else {
        target_obj->Add_Collision(new_collision);
    }
}

void MovingSprite::Handle_Collision(ObjectCollision* collision)
{
    if (Ignores_Terrain(collision->m_obj))
        return;

    // ignore player/enemy if frozen
    if (collision->m_array == ARRAY_PLAYER || collision->m_array == ARRAY_ENEMY) {
        if (m_freeze_counter) {
            return;
        }
    }

    Sprite::Handle_Collision(collision);
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
