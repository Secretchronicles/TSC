/***************************************************************************
 * moving_platform.cpp  -  default moving platforms handler
 *
 * Copyright © 2005 - 2011 Florian Richter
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

#include "../level/object_factory.hpp"
#include "../objects/moving_platform.hpp"
#include "../core/camera.hpp"
#include "../core/game_core.hpp"
#include "../video/gl_surface.hpp"
#include "../core/framerate.hpp"
#include "../video/renderer.hpp"
#include "../user/savegame/save.hpp"
#include "../core/i18n.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../level/level_player.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../objects/path.hpp"
#include "../input/mouse.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/filesystem/relative.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include <cmath>

namespace TSC {

static constexpr float fall_support_limit = 15.0f;

/* *** *** *** *** *** *** *** MovingPlatform *** *** *** *** *** *** *** *** *** *** */

MovingPlatform::MovingPlatform(SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "moving_platform"), m_path_state(sprite_manager)
{
    MovingPlatform::Init();
}

MovingPlatform::MovingPlatform(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "moving_platform"), m_path_state(sprite_manager)
{
    MovingPlatform::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    // move type
    Set_Move_Type(static_cast<MovingPlatformType>(attributes.fetch<int>("move_type", m_move_type)));

    // massive type
    Set_Massive_Type(Get_Massive_Type_Id(attributes.fetch("massive_type", Get_Massive_Type_Name(m_massive_type))));

    // if move type is line or circle
    if (m_move_type == MOVING_PLATFORM_TYPE_LINE || m_move_type == MOVING_PLATFORM_TYPE_CIRCLE) {
        // direction
        Set_Direction(Get_Direction_Id(attributes.fetch("direction", Get_Direction_Name(m_start_direction))), true);

        // max distance
        Set_Max_Distance(attributes.fetch<int>("max_distance", m_max_distance));
    }

    // path identifier
    if (m_move_type == MOVING_PLATFORM_TYPE_PATH || m_move_type == MOVING_PLATFORM_TYPE_PATH_BACKWARDS)
        Set_Path_Identifier(attributes["path_identifier"]);

    // speed
    Set_Speed(attributes.fetch<float>("speed", m_speed));

    // touch_time
    Set_Touch_Time(attributes.fetch<float>("touch_time", m_touch_time));

    // shake time
    Set_Shake_Time(attributes.fetch<float>("shake_time", m_shake_time));

    // touch move time
    Set_Touch_Move_Time(attributes.fetch<float>("touch_move_time", m_touch_move_time));

    // middle image count
    Set_Middle_Count(attributes.fetch<int>("middle_img_count", m_middle_count));

    // image top left
    Set_Image_Top_Left(utf8_to_path(attributes.fetch("image_top_left", path_to_utf8(m_left_filename))));

    // image top middle
    Set_Image_Top_Middle(utf8_to_path(attributes.fetch("image_top_middle", path_to_utf8(m_middle_filename))));

    // image top right
    Set_Image_Top_Right(utf8_to_path(attributes.fetch("image_top_right", path_to_utf8(m_right_filename))));
}

MovingPlatform::~MovingPlatform(void)
{
    //
}

void MovingPlatform::Init(void)
{
    m_sprite_array = ARRAY_ACTIVE;
    m_type = TYPE_MOVING_PLATFORM;
    m_name = "Moving Platform";
    m_pos_z = 0.085f;
    m_gravity_max = 25.0f;
    m_can_be_on_ground = false;

    m_camera_range = 3000;
    m_can_be_ground = true;

    m_move_type = MOVING_PLATFORM_TYPE_LINE;
    m_platform_state = MOVING_PLATFORM_STAY;
    m_moving_angle = 0.0f;
    m_touch_counter = 0.0f;
    m_shake_dir_counter = 0.0f;
    m_shake_dir = false;
    m_shake_counter = 0.0f;

    m_max_distance_slow_down_pos = 0.0f;
    m_lowest_speed = 0.0f;
    m_editor_color = Color(static_cast<uint8_t>(100), 150, 200, 128);

    Set_Massive_Type(MASS_HALFMASSIVE);
    Set_Max_Distance(150);
    Set_Speed(3.0f);
    Set_Touch_Time(0.0f);
    Set_Shake_Time(16.0f);
    Set_Touch_Move_Time(0.0f);

    Set_Direction(DIR_RIGHT, true);

    Set_Middle_Count(4);
    // create default images
    Set_Image_Top_Left(utf8_to_path("ground/green_1/slider/1/brown/left.png"));
    Set_Image_Top_Middle(utf8_to_path("ground/green_1/slider/1/brown/middle.png"));
    Set_Image_Top_Right(utf8_to_path("ground/green_1/slider/1/brown/right.png"));
    Set_Image(m_left_image.m_image, true);

    mp_path_box      = NULL;
    mp_distance_box  = NULL;
    mp_direction_box = NULL;

    Update_Rect();
}

void MovingPlatform::Init_Links(void)
{
    // link to parent path
    m_path_state.Set_Path_Identifier(m_path_state.m_path_identifier);
}

MovingPlatform* MovingPlatform::Create_Copy() const
{
    MovingPlatform* moving_platform = new MovingPlatform(m_sprite_manager);
    moving_platform->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    moving_platform->Set_Move_Type(m_move_type);
    moving_platform->Set_Path_Identifier(m_path_state.m_path_identifier);
    moving_platform->Set_Massive_Type(m_massive_type);
    moving_platform->Set_Direction(m_start_direction, true);
    moving_platform->Set_Max_Distance(m_max_distance);
    moving_platform->Set_Speed(m_speed);
    moving_platform->Set_Touch_Time(m_touch_time);
    moving_platform->Set_Shake_Time(m_shake_time);
    moving_platform->Set_Touch_Move_Time(m_touch_move_time);
    moving_platform->Set_Middle_Count(m_middle_count);
    moving_platform->Set_Image_Top_Left(m_left_filename);
    moving_platform->Set_Image_Top_Middle(m_middle_filename);
    moving_platform->Set_Image_Top_Right(m_right_filename);
    return moving_platform;
}

std::string MovingPlatform::Get_XML_Type_Name()
{
    return int_to_string(m_move_type);
}

xmlpp::Element* MovingPlatform::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = MovingSprite::Save_To_XML_Node(p_element);

    // massive type
    Add_Property(p_node, "massive_type", Get_Massive_Type_Name(m_massive_type));

    // Move type
    Add_Property(p_node, "move_type", m_move_type);

    switch (m_move_type) {
    // path identifier
    case MOVING_PLATFORM_TYPE_PATH: // fallthrough
    case MOVING_PLATFORM_TYPE_PATH_BACKWARDS:
        if (!m_path_state.m_path_identifier.empty())
            Add_Property(p_node, "path_identifier", m_path_state.m_path_identifier);
        break;
    // if move type is line or circle
    case MOVING_PLATFORM_TYPE_LINE: // fallthrough
    case MOVING_PLATFORM_TYPE_CIRCLE:
        Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));
        Add_Property(p_node, "max_distance", m_max_distance);
        break;
    }

    // Other properties
    Add_Property(p_node, "speed", m_speed);
    Add_Property(p_node, "touch_time", m_touch_time);
    Add_Property(p_node, "shake_time", m_shake_time);
    Add_Property(p_node, "touch_move_time", m_touch_move_time);
    Add_Property(p_node, "middle_img_count", m_middle_count);

    fs::path rel;
    // image top left
    Add_Property(p_node, "image_top_left", path_to_utf8(m_left_filename));
    // image top middle
    Add_Property(p_node, "image_top_middle", path_to_utf8(m_middle_filename));
    // image top right
    Add_Property(p_node, "image_top_right", path_to_utf8(m_right_filename));

    return p_node;
}


void MovingPlatform::Set_Sprite_Manager(SpriteManager* sprite_manager)
{
    Sprite::Set_Sprite_Manager(sprite_manager);
    m_path_state.Set_Sprite_Manager(sprite_manager);
}

void MovingPlatform::Load_From_Savegame(SaveLevelObject* save_object)
{
    if (save_object->exists("platform_move_type")) {
        const int type = string_to_int(save_object->Get_Value("platform_move_type"));
        if (type >= MOVING_PLATFORM_TYPE_LINE && type <= MOVING_PLATFORM_TYPE_PATH_BACKWARDS)
            Set_Move_Type(static_cast<MovingPlatformType>(type));
    }
    if (save_object->exists("platform_speed")) {
        const float speed = string_to_float(save_object->Get_Value("platform_speed"));
        if (std::isfinite(speed))
            Set_Speed(speed);
    }
    if (save_object->exists("platform_middle_count")) {
        const int count = string_to_int(save_object->Get_Value("platform_middle_count"));
        if (count >= 0)
            Set_Middle_Count(count);
    }

    MovingSprite::Load_From_Savegame(save_object);

    // platform state
    if (save_object->exists("platform_state")) {
        m_platform_state = static_cast<MovingPlatformState>(string_to_int(save_object->Get_Value("platform_state")));
    }

    if (m_move_type == MOVING_PLATFORM_TYPE_CIRCLE && save_object->exists("moving_angle")) {
        const float angle = string_to_float(save_object->Get_Value("moving_angle"));
        if (std::isfinite(angle))
            m_moving_angle = angle;
    }

    const auto restore_counter = [save_object](const char* name, float& counter) {
        if (save_object->exists(name)) {
            const float value = string_to_float(save_object->Get_Value(name));
            if (std::isfinite(value))
                counter = value;
        }
    };
    restore_counter("touch_counter", m_touch_counter);
    restore_counter("shake_counter", m_shake_counter);
    restore_counter("shake_dir_counter", m_shake_dir_counter);
    if (save_object->exists("shake_dir"))
        m_shake_dir = string_to_int(save_object->Get_Value("shake_dir")) != 0;

    if (m_platform_state == MOVING_PLATFORM_FALL) {
        if (save_object->exists("fall_rotation")) {
            const float rotation = string_to_float(save_object->Get_Value("fall_rotation"));
            if (std::isfinite(rotation))
                Set_Rotation_Z(rotation);
        }
        if (save_object->exists("fall_can_be_ground"))
            m_can_be_ground = string_to_int(save_object->Get_Value("fall_can_be_ground")) != 0;
        else if (m_vely > fall_support_limit)
            m_can_be_ground = false;
    }

    // path state
    m_path_state.Load_From_Savegame(save_object);
}

bool MovingPlatform::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    MovingSprite::Save_To_Savegame_XML_Node(p_element);

    Add_Property(p_element, "platform_move_type", static_cast<int>(m_move_type));
    Add_Property(p_element, "platform_speed", m_speed);
    Add_Property(p_element, "platform_middle_count", m_middle_count);

    // Applying speed on load may set velocity even when the platform was stopped.
    if (Is_Float_Equal(m_velx, 0.0f) && Is_Float_Equal(m_vely, 0.0f)) {
        Add_Property(p_element, "velx", m_velx);
        Add_Property(p_element, "vely", m_vely);
    }

    // platform state
    Add_Property(p_element, "platform_state", int_to_string(m_platform_state));

    if (m_move_type == MOVING_PLATFORM_TYPE_CIRCLE)
        Add_Property(p_element, "moving_angle", m_moving_angle);

    if (m_touch_time > 0.0f || m_touch_move_time > 0.0f)
        Add_Property(p_element, "touch_counter", m_touch_counter);
    if (m_platform_state == MOVING_PLATFORM_SHAKE) {
        Add_Property(p_element, "shake_counter", m_shake_counter);
        Add_Property(p_element, "shake_dir_counter", m_shake_dir_counter);
        Add_Property(p_element, "shake_dir", static_cast<int>(m_shake_dir));
    }

    if (m_platform_state == MOVING_PLATFORM_FALL) {
        Add_Property(p_element, "fall_rotation", m_rotation);
        Add_Property(p_element, "fall_can_be_ground", m_can_be_ground);
    }

    // path state
    m_path_state.Save_To_Savegame_XML_Node(p_element);

    return true;
}

void MovingPlatform::Set_Move_Type(MovingPlatformType move_type)
{
    m_move_type = move_type;

    if (m_move_type == MOVING_PLATFORM_TYPE_CIRCLE) {
        if (m_start_direction == DIR_UP) {
            Set_Direction(DIR_LEFT, true);
        }
        else if (m_start_direction == DIR_DOWN) {
            Set_Direction(DIR_RIGHT, true);
        }
    }
}

void MovingPlatform::Set_Path_Identifier(const std::string& identifier)
{
    m_path_state.Set_Path_Identifier(identifier);
    Set_Velocity(0, 0);
}

void MovingPlatform::Set_Massive_Type(MassiveType new_type)
{
    m_massive_type = new_type;

    if (m_massive_type == MASS_MASSIVE) {
        m_can_be_ground = true;
    }
    else if (m_massive_type == MASS_PASSIVE) {
        m_can_be_ground = false;
    }
    else if (m_massive_type == MASS_HALFMASSIVE) {
        m_can_be_ground = true;
    }
    else if (m_massive_type == MASS_CLIMBABLE) {
        m_can_be_ground = false;
    }
}

void MovingPlatform::Set_Direction(const ObjectDirection dir, bool new_start_direction /* = false */)
{
    // save old direction
    ObjectDirection start_direction_old = m_start_direction;
    // set direction
    MovingSprite::Set_Direction(dir, new_start_direction);

    if (new_start_direction) {
        // changed direction
        if (start_direction_old != m_start_direction) {
            // set back to start position
            Set_Pos(m_start_pos_x, m_start_pos_y);
            // reset velocity
            Set_Velocity(0.0f, 0.0f);
        }
    }

    // Set new velocity
    Update_Velocity();
}

void MovingPlatform::Set_Max_Distance(int new_max_distance)
{
    if (new_max_distance < 0) {
        new_max_distance = 0;
    }

    m_max_distance = new_max_distance;
    // set slow down position
    m_max_distance_slow_down_pos = m_max_distance * 0.2f;
}

void MovingPlatform::Set_Speed(float val)
{
    m_speed = val;
    m_lowest_speed = m_speed * 0.3f;

    // set velocity
    Update_Velocity();
}

void MovingPlatform::Set_Touch_Time(float val)
{
    m_touch_time = val;

    if (m_touch_time < 0) {
        m_touch_time = 0;
    }
}

void MovingPlatform::Set_Shake_Time(float val)
{
    m_shake_time = val;

    if (m_shake_time < 0) {
        m_shake_time = 0;
    }
}

void MovingPlatform::Set_Touch_Move_Time(float val)
{
    m_touch_move_time = val;

    if (m_touch_move_time < 0) {
        m_touch_move_time = 0;
    }

    // set back start position
    Set_Pos(m_start_pos_x, m_start_pos_y);
    // reset velocity
    Set_Velocity(0, 0);
}

void MovingPlatform::Set_Middle_Count(const unsigned int val)
{
    m_middle_count = val;

    if (m_middle_count > 128) {
        m_middle_count = 128;
    }
    Update_Rect();
}

void MovingPlatform::Set_Image_Top_Left(const fs::path& path)
{
    m_left_filename = path;
    m_left_image.Clear_Images();
    m_left_image.Add_Image_Set("main", path);
    m_left_image.Set_Image_Set("main");
    Set_Image(m_left_image.m_image, true);

    Update_Rect();
}

void MovingPlatform::Set_Image_Top_Middle(const fs::path& path)
{
    m_middle_filename = path;
    m_middle_image.Clear_Images();
    m_middle_image.Add_Image_Set("main", path);
    m_middle_image.Set_Image_Set("main");

    Update_Rect();
}

void MovingPlatform::Set_Image_Top_Right(const fs::path& path)
{
    m_right_filename = path;
    m_right_image.Clear_Images();
    m_right_image.Add_Image_Set("main", path);
    m_right_image.Set_Image_Set("main");

    Update_Rect();
}

void MovingPlatform::Update(void)
{
    if (!Can_Update_In_Range()) {
        return;
    }

    m_left_image.Update_Animation();
    m_middle_image.Update_Animation();
    m_right_image.Update_Animation();

    // move time should be smaller than touch time
    // because it should start moving (if it is moving) before shaking starts.
    // if larger than touch time then the platform state will change
    // and touch_counter will never be more than move_time
    if (m_touch_time > 0.0f || m_touch_move_time > 0.0f) {
        if (m_platform_state == MOVING_PLATFORM_TOUCHED) {
            m_touch_counter += pFramerate->m_speed_factor;
        }
    }

    // if able to fall
    if (m_touch_time > 0.0f) {
        if (m_platform_state == MOVING_PLATFORM_TOUCHED && m_touch_counter > m_touch_time) {
            m_platform_state = MOVING_PLATFORM_SHAKE;
            m_shake_dir = false;
        }
        else if (m_platform_state == MOVING_PLATFORM_SHAKE) {
            m_shake_counter += pFramerate->m_speed_factor;

            // move right
            if (m_shake_dir == 0) {
                m_shake_dir_counter += 8 * pFramerate->m_speed_factor;

                if (m_shake_dir_counter > 3.0f) {
                    m_shake_dir_counter = 3.0f;
                    // reverse
                    m_shake_dir = !m_shake_dir;
                }
            }
            // move left
            else {
                m_shake_dir_counter -= 8 * pFramerate->m_speed_factor;

                if (m_shake_dir_counter < -3.0f) {
                    m_shake_dir_counter = -3.0f;
                    // reverse
                    m_shake_dir = !m_shake_dir;
                }
            }

            if (m_shake_counter > m_shake_time) {
                m_platform_state = MOVING_PLATFORM_FALL;
                // todo : change massivetype so no object can collide with it anymore but this needs a start_massivetype for saving
            }
        }
        else if (m_platform_state == MOVING_PLATFORM_FALL) {
            Apply_Gravity(2.1f);

            // drop objects when falling fast
            if (m_can_be_ground && m_vely > fall_support_limit) {
                m_can_be_ground = false;
            }

            if (m_pos_x > m_start_pos_x) {
                Add_Rotation_Z(1.5f * pFramerate->m_speed_factor);
            }
            else {
                Add_Rotation_Z(-1.5f * pFramerate->m_speed_factor);
            }

            // below screen (+300 to be sure nothing can collide with it anymore)
            if (m_col_rect.m_y > pActive_Camera->m_limit_rect.m_y + game_res_h + 300.0f) {
                m_platform_state = MOVING_PLATFORM_STAY;
                m_can_be_ground = false;
                Set_Active(false);
            }
        }
    }

    // if moving
    if (m_speed && m_platform_state != MOVING_PLATFORM_FALL && (!m_touch_move_time || m_touch_counter > m_touch_move_time)) {
        if (m_move_type == MOVING_PLATFORM_TYPE_LINE) {
            // distance to final position
            float dist_to_final_pos = 0.0f;

            if (m_start_direction == DIR_LEFT) {
                if (m_direction == DIR_LEFT) {
                    dist_to_final_pos = m_max_distance - (m_start_pos_x - m_pos_x);
                }
                else if (m_direction == DIR_RIGHT) {
                    dist_to_final_pos = m_start_pos_x - m_pos_x;
                }
            }
            else if (m_start_direction == DIR_RIGHT) {
                if (m_direction == DIR_LEFT) {
                    dist_to_final_pos = 0 - (m_start_pos_x - m_pos_x);
                }
                else if (m_direction == DIR_RIGHT) {
                    dist_to_final_pos = m_max_distance + (m_start_pos_x - m_pos_x);
                }
            }
            if (m_start_direction == DIR_UP) {
                if (m_direction == DIR_UP) {
                    dist_to_final_pos = m_max_distance - (m_start_pos_y - m_pos_y);
                }
                else if (m_direction == DIR_DOWN) {
                    dist_to_final_pos = m_start_pos_y - m_pos_y;
                }
            }
            else if (m_start_direction == DIR_DOWN) {
                if (m_direction == DIR_UP) {
                    dist_to_final_pos = 0 - (m_start_pos_y - m_pos_y);
                }
                else if (m_direction == DIR_DOWN) {
                    dist_to_final_pos = m_max_distance + (m_start_pos_y - m_pos_y);
                }
            }

            // reached final position
            if (dist_to_final_pos <= 0) {
                // unset velocity
                Set_Velocity(0, 0);
                // set new direction
                Set_Direction(Get_Opposite_Direction(m_direction));
            }
            // slow down near final position
            else if (dist_to_final_pos < m_max_distance_slow_down_pos) {
                if (m_direction == DIR_DOWN) {
                    if (m_vely > 0.0f) {
                        // slow down
                        if (m_vely > m_lowest_speed) {
                            m_vely *= 1 - (0.05f * pFramerate->m_speed_factor);

                            // reached lowest value
                            if (m_vely <= m_lowest_speed) {
                                m_vely = m_lowest_speed;
                            }
                        }
                    }
                    else {
                        // set lowest value
                        m_vely = m_lowest_speed;
                    }
                }
                else if (m_direction == DIR_UP) {
                    if (m_vely < 0.0f) {
                        // slow down
                        if (m_vely < -m_lowest_speed) {
                            m_vely *= 1 - (0.05f * pFramerate->m_speed_factor);

                            // reached lowest value
                            if (m_vely >= -m_lowest_speed) {
                                m_vely = -m_lowest_speed;
                            }
                        }
                    }
                    else {
                        // set lowest value
                        m_vely = -m_lowest_speed;
                    }
                }
                else if (m_direction == DIR_LEFT) {
                    if (m_velx < 0.0f) {
                        // slow down
                        if (m_velx < -m_lowest_speed) {
                            m_velx *= 1 - (0.05f * pFramerate->m_speed_factor);

                            // reached lowest value
                            if (m_velx >= -m_lowest_speed) {
                                m_velx = -m_lowest_speed;
                            }
                        }
                    }
                    else {
                        // set lowest value
                        m_velx = -m_lowest_speed;
                    }
                }
                else if (m_direction == DIR_RIGHT) {
                    if (m_velx > 0.0f) {
                        // slow down
                        if (m_velx > m_lowest_speed) {
                            m_velx *= 1 - (0.05f * pFramerate->m_speed_factor);

                            // reached lowest value
                            if (m_velx <= m_lowest_speed) {
                                m_velx = m_lowest_speed;
                            }
                        }
                    }
                    else {
                        // set lowest value
                        m_velx = m_lowest_speed;
                    }
                }
            }
            // not near final position
            else {
                Update_Velocity();
            }
        }
        else if (m_move_type == MOVING_PLATFORM_TYPE_CIRCLE) {
            // increase angle
            if (m_direction == DIR_RIGHT) {
                m_moving_angle += m_speed * pFramerate->m_speed_factor;

                if (m_moving_angle > 360.0f) {
                    m_moving_angle -= 360.0f;
                }
            }
            else {
                m_moving_angle -= m_speed * pFramerate->m_speed_factor;

                if (m_moving_angle < 0.0f) {
                    m_moving_angle += 360.0f;
                }
            }

            // get difference to new position
            float diff_x = (m_start_pos_x + (m_max_distance * sin(m_moving_angle * deg_to_rad))) - m_pos_x;
            float diff_y = (m_start_pos_y - m_max_distance + (m_max_distance * cos(m_moving_angle * deg_to_rad))) - m_pos_y;

            // move to position
            Set_Velocity(diff_x, diff_y);
        }
        else if (m_move_type == MOVING_PLATFORM_TYPE_PATH || m_move_type == MOVING_PLATFORM_TYPE_PATH_BACKWARDS) {
            if (m_path_state.m_path) {
                // move along path
                if (m_path_state.Path_Move(m_speed * pFramerate->m_speed_factor) == 0) {
                    if (!m_path_state.m_path->m_rewind) {
                        // if we can not move further along the path, reverse the direction
                        m_path_state.Move_Toggle();
                    }
                }

                // get difference
                float diff_x = (m_path_state.m_path->m_start_pos_x + m_path_state.m_pos_x) - m_pos_x;
                float diff_y = (m_path_state.m_path->m_start_pos_y + m_path_state.m_pos_y) - m_pos_y;

                // move to position
                Set_Velocity(diff_x, diff_y);
            }
        }
    }
}

void MovingPlatform::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // current path state position
    if (game_debug) {
        m_path_state.Draw();
    }

    // platform images
    SurfaceRequest* surface_request;
    float x = 0;

    if (!editor_level_enabled) {
        // shake
        x += m_shake_dir_counter;
    }

    // top left
    if (m_left_image.m_image) {
        // Start
        m_image = m_left_image.m_image;
        m_start_image = m_image;
        // create request

        surface_request = new SurfaceRequest();
        // draw only first image complete
        MovingSprite::Draw(surface_request);
        surface_request->m_pos_x += x;
        x += m_left_image.m_image->m_w;
        // add request
        pRenderer->Add(surface_request);
    }

    // top middle
    if (m_middle_image.m_image) {
        // Middle
        m_image = m_middle_image.m_image;
        m_start_image = m_image;
        for (unsigned int i = 0; i < m_middle_count; i++) {
            // create request
            surface_request = new SurfaceRequest();
            MovingSprite::Draw_Image(surface_request);
            surface_request->m_pos_x += x;
            x += m_middle_image.m_image->m_w;
            // add request
            pRenderer->Add(surface_request);
        }
    }

    // top right
    if (m_right_image.m_image) {
        // End
        m_image = m_right_image.m_image;
        m_start_image = m_image;
        // create request
        surface_request = new SurfaceRequest();
        MovingSprite::Draw_Image(surface_request);
        surface_request->m_pos_x += x;
        //x += m_images[2]->w;
        // add request
        pRenderer->Add(surface_request);
    }

    Update_Rect();
    Update_Position_Rect();

    // draw distance rect
    if (editor_level_enabled && m_speed) {
        if (m_move_type == MOVING_PLATFORM_TYPE_LINE) {
            if (m_start_direction == DIR_RIGHT) {
                pVideo->Draw_Rect(m_start_pos_x - pActive_Camera->m_x, m_start_pos_y - pActive_Camera->m_y, m_max_distance + m_col_rect.m_w, 2, m_pos_z - 0.0001f, &m_editor_color);
            }
            else if (m_start_direction == DIR_DOWN) {
                pVideo->Draw_Rect(m_start_pos_x - pActive_Camera->m_x, m_start_pos_y - pActive_Camera->m_y, 2, m_max_distance + m_col_rect.m_h, m_pos_z - 0.0001f, &m_editor_color);
            }
            // added in version 1.7
            else if (m_start_direction == DIR_UP) {
                pVideo->Draw_Rect(m_start_pos_x - pActive_Camera->m_x, m_start_pos_y - pActive_Camera->m_y - m_max_distance, 2, m_max_distance + m_col_rect.m_h, m_pos_z - 0.0001f, &m_editor_color);
            }
            // added in version 1.7
            else if (m_start_direction == DIR_LEFT) {
                pVideo->Draw_Rect(m_start_pos_x - pActive_Camera->m_x - m_max_distance, m_start_pos_y - pActive_Camera->m_y, m_max_distance + m_col_rect.m_w, 2, m_pos_z - 0.0001f, &m_editor_color);
            }
        }
        else if (m_move_type == MOVING_PLATFORM_TYPE_CIRCLE) {
            // circle
            CircleRequest* circle_request = new CircleRequest();
            pVideo->Draw_Circle(m_start_pos_x - pActive_Camera->m_x, m_start_pos_y - m_max_distance - pActive_Camera->m_y, static_cast<float>(m_max_distance), m_pos_z - 0.0001f, &m_editor_color, circle_request);
            circle_request->m_line_width = 2;
            // add request
            pRenderer->Add(circle_request);
        }
    }
}

void MovingPlatform::Update_Rect(void)
{
    // clear
    m_col_rect.m_w = 0;
    m_rect.m_w = 0;

    m_col_rect.m_h = 0;
    m_rect.m_h = 0;

    // get width and height
    if (m_left_image.m_image) {
        // don't add left of collision rectangle
        m_rect.m_w += (m_left_image.m_image->m_w - m_left_image.m_image->m_col_pos.m_x);
        m_rect.m_h = m_left_image.m_image->m_h;
    }
    if (m_middle_image.m_image) {
        m_rect.m_w += m_middle_image.m_image->m_w * m_middle_count;
        if(m_middle_image.m_image->m_h > m_rect.m_h) {
            m_rect.m_h = m_middle_image.m_image->m_h;
        }
    }
    if (m_right_image.m_image) {
        // don't add right of collision rectangle
        m_rect.m_w += (m_right_image.m_image->m_col_pos.m_x + m_right_image.m_image->m_col_w);
        if(m_right_image.m_image->m_h > m_rect.m_h) {
            m_rect.m_h = m_right_image.m_image->m_h;
        }
    }

    // set width
    m_col_rect.m_w = m_rect.m_w;
    m_start_rect.m_w = m_rect.m_w;

    // set height
    m_col_rect.m_h = m_rect.m_h;
    m_start_rect.m_h = m_rect.m_h;
}

void MovingPlatform::Update_Velocity(void)
{
    if (m_move_type != MOVING_PLATFORM_TYPE_LINE) {
        return;
    }

    // set velocity
    if (m_speed > 0 && (!m_touch_move_time || m_touch_counter > m_touch_move_time)) {
        if (m_direction == DIR_UP) {
            if (m_vely > -m_speed) {
                m_vely += -m_speed * 0.1f * pFramerate->m_speed_factor;
            }
        }
        else if (m_direction == DIR_DOWN) {
            if (m_vely < m_speed) {
                m_vely += m_speed * 0.1f * pFramerate->m_speed_factor;
            }
        }
        else if (m_direction == DIR_LEFT) {
            if (m_velx > -m_speed) {
                m_velx += -m_speed * 0.1f * pFramerate->m_speed_factor;
            }
        }
        else if (m_direction == DIR_RIGHT) {
            if (m_velx < m_speed) {
                m_velx += m_speed * 0.1f * pFramerate->m_speed_factor;
            }
        }
    }
    else {
        // unset velocity
        Set_Velocity(0, 0);
    }
}

bool MovingPlatform::Is_Update_Valid()
{
    // if not visible
    if (!m_active) {
        return false;
    }

    return true;
}

bool MovingPlatform::Is_Draw_Valid(void)
{
    bool valid = MovingSprite::Is_Draw_Valid();

    // if editor enabled
    if (editor_enabled) {
        // if active mouse object
        if (pMouseCursor->m_active_object == this) {
            return true;
        }
    }

    return valid;
}

CollisionValidType MovingPlatform::Validate_Collision(Sprite* obj)
{
    const auto fallback = m_massive_type == MASS_MASSIVE ? COL_VTYPE_INTERNAL : COL_VTYPE_NOT_VALID;
    const auto validation = Validate_Rider_Collision(obj, fallback);
    if (validation != COL_VTYPE_NOT_POSSIBLE)
        return validation;

    if (obj->m_type == TYPE_BALL) {
        if (obj->Is_On_Top(this)) {
            obj->Set_On_Top(this, false);

            return COL_VTYPE_INTERNAL;
        }

        return COL_VTYPE_NOT_VALID;
    }

    return COL_VTYPE_NOT_VALID;
}

void MovingPlatform::Handle_Collision_Player(ObjectCollision* collision)
{
    if (collision->m_direction == DIR_TOP) {
        // set to touched
        if ((m_touch_time > 0.0f || m_touch_move_time > 0.0f) && m_platform_state == MOVING_PLATFORM_STAY) {
            m_platform_state = MOVING_PLATFORM_TOUCHED;
        }

        // send collision
        Send_Collision(collision);
    }

    Handle_Move_Object_Collision(collision);
}

void MovingPlatform::Handle_Collision_Enemy(ObjectCollision* collision)
{
    // send collision
    Send_Collision(collision);

    Handle_Move_Object_Collision(collision);
}

void MovingPlatform::Editor_Activate(void)
{
    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // move type
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_moving_platform_move_type"));

    combobox->addItem(new CEGUI::ListboxTextItem("line"));
    combobox->addItem(new CEGUI::ListboxTextItem("circle"));
    combobox->addItem(new CEGUI::ListboxTextItem("path"));
    //combobox->addItem( new CEGUI::ListboxTextItem( "path backwards" ) );

    if (m_move_type == MOVING_PLATFORM_TYPE_LINE) {
        combobox->setText("line");
    }
    else if (m_move_type == MOVING_PLATFORM_TYPE_CIRCLE) {
        combobox->setText("circle");
    }
    else if (m_move_type == MOVING_PLATFORM_TYPE_PATH_BACKWARDS) {
        combobox->setText("path backwards");
    }
    else {
        combobox->setText("path");
    }

    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MovingPlatform::Editor_Move_Type_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Move Type"), UTF8_("Movement type."), combobox);

    // path identifier
    mp_path_box = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_moving_platform_path_identifier"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Path Identifier"), UTF8_("Name of the Path to move along."), mp_path_box);

    mp_path_box->setText(reinterpret_cast<const CEGUI::utf8*>(m_path_state.m_path_identifier.c_str()));
    mp_path_box->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&MovingPlatform::Editor_Path_Identifier_Text_Changed, this));

    // direction
    mp_direction_box = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_moving_platform_direction"));

    mp_direction_box->addItem(new CEGUI::ListboxTextItem("up"));
    mp_direction_box->addItem(new CEGUI::ListboxTextItem("down"));
    mp_direction_box->addItem(new CEGUI::ListboxTextItem("left"));
    mp_direction_box->addItem(new CEGUI::ListboxTextItem("right"));

    mp_direction_box->setText(Get_Direction_Name(m_start_direction));
    mp_direction_box->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MovingPlatform::Editor_Direction_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Starting direction."), mp_direction_box);

    // max distance
    mp_distance_box = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_moving_platform_max_distance"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Distance"), UTF8_("Movable distance into its direction if type is line or radius if circle."), mp_distance_box);

    // mp_distance_box->setValidationString("^[+]?\\d*$");
    mp_distance_box->setText(int_to_string(m_max_distance));
    mp_distance_box->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&MovingPlatform::Editor_Max_Distance_Text_Changed, this));

    // speed
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_moving_platform_speed"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Speed"), UTF8_("Maximum speed"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_speed, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&MovingPlatform::Editor_Speed_Text_Changed, this));

    // touch time
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_moving_platform_touch_time"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Touch time"), UTF8_("Time when touched until shaking starts"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_touch_time, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&MovingPlatform::Editor_Touch_Time_Text_Changed, this));

    // shake time
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_moving_platform_shake_time"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Shake time"), UTF8_("Time it's shaking until falling"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_shake_time, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&MovingPlatform::Editor_Shake_Time_Text_Changed, this));

    // touch move time
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_moving_platform_move_time"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Touch move time"), UTF8_("If set does not move until this time has elapsed after touched"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_touch_move_time, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&MovingPlatform::Editor_Touch_Move_Time_Text_Changed, this));

    // horizontal middle image count
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_moving_platform_hor_middle_count"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Hor image count"), UTF8_("Horizontal middle image count"), editbox);

    // editbox->setValidationString("^[+]?\\d*$");
    editbox->setText(int_to_string(m_middle_count));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&MovingPlatform::Editor_Hor_Middle_Count_Text_Changed, this));

    fs::path rel;

    // image top left
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_moving_platform_image_top_left"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Image top left"), UTF8_("Image top left"), editbox);

    editbox->setText(path_to_utf8(m_left_filename));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&MovingPlatform::Editor_Image_Top_Left_Text_Changed, this));

    // image top middle
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_moving_platform_image_top_middle"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Image top middle"), UTF8_("Image top middle"), editbox);

    editbox->setText(path_to_utf8(m_middle_filename));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&MovingPlatform::Editor_Image_Top_Middle_Text_Changed, this));

    // image top right
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_moving_platform_image_top_right"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Image top right"), UTF8_("Image top right"), editbox);

    editbox->setText(path_to_utf8(m_right_filename));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&MovingPlatform::Editor_Image_Top_Right_Text_Changed, this));

    // init
    Editor_Init();
}

void MovingPlatform::Editor_Deactivate(void)
{
    MovingSprite::Editor_Deactivate();

    // Clear pointers for debugging sanety
    mp_path_box      = NULL;
    mp_distance_box  = NULL;
    mp_direction_box = NULL;
}

void MovingPlatform::Editor_State_Update(void)
{
    if (m_move_type == MOVING_PLATFORM_TYPE_PATH || m_move_type == MOVING_PLATFORM_TYPE_PATH_BACKWARDS) {
        mp_path_box->setEnabled(true);
        mp_direction_box->setEnabled(false);
        mp_distance_box->setEnabled(false);
    }
    else {
        mp_path_box->setEnabled(false);
        mp_direction_box->setEnabled(true);
        mp_distance_box->setEnabled(true);

        // remove invalid directions
        if (m_move_type == MOVING_PLATFORM_TYPE_CIRCLE) {
            CEGUI::ListboxItem* item = mp_direction_box->findItemWithText("up", NULL);

            if (item) {
                mp_direction_box->removeItem(item);
                item = NULL;
            }

            item = mp_direction_box->findItemWithText("down", NULL);

            if (item) {
                mp_direction_box->removeItem(item);
            }
        }
        // add usable direction
        else {
            CEGUI::ListboxItem* item = mp_direction_box->findItemWithText("up", NULL);

            if (!item) {
                mp_direction_box->addItem(new CEGUI::ListboxTextItem("up"));
            }

            item = mp_direction_box->findItemWithText("down", NULL);

            if (!item) {
                mp_direction_box->addItem(new CEGUI::ListboxTextItem("down"));
            }
        }
    }
}

bool MovingPlatform::Editor_Move_Type_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();
    std::string str_text = item->getText().c_str();

    if (str_text.compare("line") == 0) {
        Set_Move_Type(MOVING_PLATFORM_TYPE_LINE);
    }
    else if (str_text.compare("circle") == 0) {
        Set_Move_Type(MOVING_PLATFORM_TYPE_CIRCLE);
    }
    else if (str_text.compare("path backwards") == 0) {
        Set_Move_Type(MOVING_PLATFORM_TYPE_PATH_BACKWARDS);
    }
    else {
        Set_Move_Type(MOVING_PLATFORM_TYPE_PATH);
    }

    Editor_State_Update();

    return true;
}

bool MovingPlatform::Editor_Path_Identifier_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Path_Identifier(str_text);

    return true;
}


bool MovingPlatform::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    Set_Direction(Get_Direction_Id(item->getText().c_str()), true);

    return true;
}

bool MovingPlatform::Editor_Max_Distance_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Max_Distance(string_to_int(str_text));

    return true;
}

bool MovingPlatform::Editor_Speed_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Speed(string_to_float(str_text));

    return true;
}

bool MovingPlatform::Editor_Touch_Time_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Touch_Time(string_to_float(str_text));

    return true;
}

bool MovingPlatform::Editor_Shake_Time_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Shake_Time(string_to_float(str_text));

    return true;
}

bool MovingPlatform::Editor_Touch_Move_Time_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Touch_Move_Time(string_to_float(str_text));

    return true;
}

bool MovingPlatform::Editor_Hor_Middle_Count_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Middle_Count(string_to_int(str_text));

    return true;
}

bool MovingPlatform::Editor_Image_Top_Left_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Image_Top_Left(utf8_to_path(str_text));       // Automatically converted to absolute path by Get_Surface()

    return true;
}

bool MovingPlatform::Editor_Image_Top_Middle_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Image_Top_Middle(utf8_to_path(str_text));       // Automatically converted to absolute path by Get_Surface()

    return true;
}

bool MovingPlatform::Editor_Image_Top_Right_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Image_Top_Right(utf8_to_path(str_text));       // Automatically converted to absolute path by Get_Surface()

    return true;
}

std::string MovingPlatform::Create_Name(void) const
{
    std::string name;

    if (m_touch_time) {
        name = _("Falling ");
    }
    if (m_touch_move_time) {
        name += _("Delayed ");
    }
    if (m_speed) {
        name += _("Moving ");
    }

    name += _("Platform - ") + Get_Direction_Name(m_start_direction) + " - " + Get_Massive_Type_Name(m_massive_type);
    return name;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

std::vector<Sprite*> Create_Moving_Platforms_From_XML(XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // if V.1.7 and lower : change slider grey_1 to green_1 brown slider image paths
    if (engine_version < 32)
        attributes.Upgrade_Grey_Slider_Artwork(true);
    // if V.1.9 and lower : move y coordinate bottom to 0
    attributes.Upgrade_Level_Y_Property(engine_version);

    MovingPlatform* p_moving_platform = new MovingPlatform(attributes, p_sprite_manager);

    // if V.1.7 and lower : change new slider middle count because start and end image is now half the width
    if (engine_version < 32) {
        if ( !(p_moving_platform->m_left_filename.empty() && p_moving_platform->m_middle_filename.empty() && p_moving_platform->m_right_filename.empty())) {
            if (p_moving_platform->m_left_filename.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/left.png")) == 0)
                p_moving_platform->Set_Middle_Count(p_moving_platform->m_middle_count + 1);
            else if (p_moving_platform->m_left_filename.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/right.png")) == 0)
                p_moving_platform->Set_Middle_Count(p_moving_platform->m_middle_count + 1);
        }
    }

    result.push_back(p_moving_platform);
    return result;
}

const bool registered_moving_platform = Register_Level_Object("moving_platform", "", Create_Moving_Platforms_From_XML);

std::vector<Sprite*> Create_Falling_Platforms_From_XML(XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // it's not moving
    attributes["speed"] = "0";

    // renamed time_fall to touch_time and change to the new value
    if (attributes.exists("time_fall")) {
        attributes["touch_time"] = float_to_string(string_to_float(attributes["time_fall"]) * speedfactor_fps);
        attributes.erase("time_fall");
    }
    else
        attributes["touch_time"] = "48";

    // enable falling
    attributes["shake_time"] = "12";

    // if V.1.7 and lower : change slider grey_1 to green_1 brown slider image paths
    if (engine_version < 32)
        attributes.Upgrade_Grey_Slider_Artwork(true);

    // if V.1.9 and lower : move y coordinate bottom to 0
    attributes.Upgrade_Level_Y_Property(engine_version);

    MovingPlatform* p_moving_platform = new MovingPlatform(attributes, p_sprite_manager);

    // if V.1.7 and lower : change new slider middle count because start and end image is now half the width
    if (engine_version < 32) {
        if (p_moving_platform->m_left_filename.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/left.png")) == 0)
            p_moving_platform->Set_Middle_Count(p_moving_platform->m_middle_count + 1);
        else if (p_moving_platform->m_left_filename.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/right.png")) == 0)
            p_moving_platform->Set_Middle_Count(p_moving_platform->m_middle_count + 1);
    }

    result.push_back(p_moving_platform);
    return result;
}

const bool registered_falling_platform = Register_Level_Object("falling_platform", "", Create_Falling_Platforms_From_XML);

} // namespace
} // namespace TSC
