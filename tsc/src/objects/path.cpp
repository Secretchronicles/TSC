/***************************************************************************
 * path.h  -  movement along a defined path
 *
 * Copyright © 2008 - 2011 Florian Richter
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
#include "../objects/path.hpp"
#include "../objects/camera_path_trigger.hpp"
#include "../objects/level_exit.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../video/renderer.hpp"
#include "../input/mouse.hpp"
#include "../user/savegame/save.hpp"
#include "../level/level.hpp"
#include "../core/sprite_manager.hpp"
#include "../enemies/static.hpp"
#include "../objects/moving_platform.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include <CEGUI/widgets/Spinner.h>
#include <CEGUI/widgets/ToggleButton.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <set>

namespace TSC {

/* *** *** *** *** *** *** *** Path state class *** *** *** *** *** *** *** *** *** *** */

PathState::PathState(SpriteManager* sprite_manager)
{
    m_sprite_manager = sprite_manager;
    m_path = NULL;
    m_forward = true;
    m_pos_x = 0;
    m_pos_y = 0;

    m_current_segment_pos = 0;
    m_current_segment = 0;
}

PathState::~PathState(void)
{
    // remove link
    if (m_path) {
        m_path->Remove_Link(this);
    }
}

void PathState::Load_From_Savegame(SaveLevelObject* save_object)
{
    if (save_object->exists("path_state_identifier")) {
        const auto identifier = save_object->Get_Value("path_state_identifier");
        if (identifier != m_path_identifier || !m_path)
            Set_Path_Identifier(identifier);
    }

    // path position
    m_pos_x = save_object->Read_Float("new_pos_x").value_or(m_pos_x);
    m_pos_y = save_object->Read_Float("new_pos_y").value_or(m_pos_y);

    const auto segment = save_object->Read_Int("current_segment");
    const bool valid_segment = segment && *segment >= 0;
    if (valid_segment) {
        m_current_segment = *segment;
        // Check the restored cursor when the current route geometry is available.
        if (!m_path_identifier.empty())
            m_saved_cursor_pending = true;
    }
    if (valid_segment || !save_object->exists("current_segment")) {
        // Older saves used current_segmant_pos for the same offset.
        const auto* offset = save_object->exists("current_segment_pos") ? "current_segment_pos" : "current_segmant_pos";
        m_current_segment_pos = save_object->Read_Float(offset).value_or(m_current_segment_pos);
    }
    if (const auto forward = save_object->Read_Int("forward"); forward && (*forward == 0 || *forward == 1))
        m_forward = *forward == 1;
}

bool PathState::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    // Store empty identifiers too, so a script can detach a follower.
    Add_Property(p_element, "path_state_identifier", m_path_identifier);

    // path position
    SaveLevelObject::Write_Float(p_element, "new_pos_x", m_pos_x);
    SaveLevelObject::Write_Float(p_element, "new_pos_y", m_pos_y);

    // current segment
    Add_Property(p_element, "current_segment", int_to_string(m_current_segment));

    // current segment position
    SaveLevelObject::Write_Float(p_element, "current_segment_pos", m_current_segment_pos);

    // forward
    Add_Property(p_element, "forward", int_to_string(static_cast<int>(m_forward)));

    return true;
}

void PathState::Set_Sprite_Manager(SpriteManager* sprite_manager)
{
    if (m_sprite_manager == sprite_manager)
        return;

    m_sprite_manager = sprite_manager;
    Init_Link();
}

GLPoint PathState::Get_World_Position() const
{
    return GLPoint(m_path->m_col_rect.m_x + m_pos_x, m_path->m_col_rect.m_y + m_pos_y);
}

void PathState::Draw(void)
{
    if (!m_path) {
        return;
    }

    const auto position = Get_World_Position();
    pVideo->Draw_Rect(position.m_x - 4 - pActive_Camera->m_x, position.m_y - 4 - pActive_Camera->m_y,
                      8, 8, m_path->m_editor_pos_z + 0.00002f, &orange);
}

Path* PathState::Get_Path_Object(const std::string& identifier) const
{
    if (!m_sprite_manager || identifier.empty())
        return nullptr;

    // Search for path
    for (SpriteList::iterator itr = m_sprite_manager->objects.begin(); itr != m_sprite_manager->objects.end(); ++itr) {
        Sprite* obj = (*itr);

        auto* path = dynamic_cast<Path*>(obj);
        if (!path || path->m_auto_destroy) {
            continue;
        }

        // found
        if (path->m_identifier.compare(identifier) == 0) {
            return path;
        }
    }

    return NULL;
}

void PathState::Set_Path_Identifier(const std::string& path)
{
    m_path_identifier = path;
    m_saved_cursor_pending = false;
    Init_Link();
}

void PathState::Init_Link()
{
    // Remove the old link and look up the route in the current scene.
    if (m_path)
        m_path->Remove_Link(this);
    m_path = Get_Path_Object(m_path_identifier);
    if (!m_path)
        return;

    m_path->Create_Link(this);
    if (!m_saved_cursor_pending)
        Move_Reset();
}

void PathState::Path_Destroyed_Event(void)
{
    m_path = NULL;
}

void PathState::Move_Toggle(void)
{
    if (m_forward) {
        Move_Start_Backward();
    }
    else {
        Move_Start_Forward();
    }
}

void PathState::Move_Reset(void)
{
    if (m_forward) {
        Move_Start_Forward();
    }
    else {
        Move_Start_Backward();
    }
}

void PathState::Move_Reverse(void)
{
    m_forward = !m_forward;
}

void PathState::Move_Start_Forward(void)
{
    if (!m_path || m_path->m_segments.empty()) {
        return;
    }

    m_forward = true;
    Move_From_Segment(0);
}

void PathState::Move_Start_Backward(void)
{
    if (!m_path || m_path->m_segments.empty()) {
        return;
    }

    m_forward = false;
    Move_From_Segment(m_path->m_segments.size() - 1);
}

void PathState::Move_From_Segment(unsigned int segment)
{
    if (!m_path) {
        return;
    }

    // invalid segment
    if (segment >= m_path->m_segments.size()) {
        return;
    }

    m_current_segment = segment;

    if (m_forward) {
        m_current_segment_pos = 0;
        m_pos_x = m_path->m_segments[m_current_segment].m_x1;
        m_pos_y = m_path->m_segments[m_current_segment].m_y1;
    }
    // backward
    else {
        m_current_segment_pos = m_path->m_segments[m_current_segment].m_distance;
        m_pos_x = m_path->m_segments[m_current_segment].m_x2;
        m_pos_y = m_path->m_segments[m_current_segment].m_y2;
    }
}

bool PathState::Path_Move(float distance, float* camera_pause_seconds,
                          std::vector<unsigned int>* camera_waypoints, float* unused_distance)
{
    if (camera_pause_seconds)
        *camera_pause_seconds = 0.0f;
    if (unused_distance)
        *unused_distance = 0.0f;

    if (!m_path) {
        return false;
    }

    if (m_saved_cursor_pending && !m_path->m_segments.empty()) {
        m_saved_cursor_pending = false;
        // A saved segment may have been removed or shortened since saving.
        if (m_current_segment >= m_path->m_segments.size()) {
            Move_Reset();
        }
        else if (!std::isfinite(m_current_segment_pos)) {
            Move_From_Segment(m_current_segment);
        }
    }

    // invalid slot
    if (m_current_segment >= m_path->m_segments.size()) {
        return false;
    }

    // get current segment object
    PathSegment obj = m_path->m_segments[m_current_segment];
    // Edits can shorten a segment while a follower is still on it.
    m_current_segment_pos = std::clamp(m_current_segment_pos, 0.0f, obj.m_distance);

    // walk forward
    if (m_forward) {
        const bool camera_step = camera_waypoints && distance > 0.0f;
        while (true) {
            // Keep the movement budget in base-speed units when crossing segments.
            const float speed_scale = camera_waypoints ? obj.m_camera_speed_percent / 100.0f : 1.0f;
            const float remaining = (obj.m_distance - m_current_segment_pos) / speed_scale;

            // A zero-length cue at this endpoint belongs to the same camera step.
            const bool camera_arrival = camera_step && distance >= remaining;
            if (camera_arrival &&
                (remaining > 0.0f || obj.m_distance == 0.0f))
                camera_waypoints->push_back(m_current_segment + 1);

            const bool pause = camera_pause_seconds && obj.m_camera_pause_seconds > 0.0f &&
                distance >= remaining;
            const bool last_segment = m_current_segment + 1 >= m_path->m_segments.size();
            // Camera arrivals advance the cursor even when this step ends at the waypoint.
            if (distance > remaining || pause || camera_arrival) {
                if (pause)
                    *camera_pause_seconds = obj.m_camera_pause_seconds;
                if (unused_distance && (pause || last_segment))
                    *unused_distance = std::max(0.0f, distance - remaining);
                m_pos_x = obj.m_x2;
                m_pos_y = obj.m_y2;

                // finished
                if (last_segment) {
                    // rewind
                    if (m_path->m_rewind) {
                        m_current_segment = 0;
                        m_current_segment_pos = 0;
                    }
                    else {
                        // Keep the cursor at the endpoint for saves and reversals.
                        m_current_segment_pos = obj.m_distance;
                    }
                    return false;
                }

                // set current segment object
                m_current_segment++;
                obj = m_path->m_segments[m_current_segment];

                m_current_segment_pos = 0;
                distance -= remaining;
                if (pause || (camera_step && distance == 0.0f && obj.m_distance > 0.0f))
                    return true;
            }
            else {
                m_current_segment_pos += distance * speed_scale;
                m_pos_x = obj.m_x1 + obj.m_ux * m_current_segment_pos;
                m_pos_y = obj.m_y1 + obj.m_uy * m_current_segment_pos;

                return true;
            }
        }
    }
    // walk backward
    else {
        while (true) {
            // how much is left
            float remaining = m_current_segment_pos;

            if (distance > remaining) {
                m_pos_x = obj.m_x1;
                m_pos_y = obj.m_y1;

                // finished
                if (m_current_segment == 0) {
                    if (unused_distance)
                        *unused_distance = distance - remaining;
                    // rewind
                    if (m_path->m_rewind) {
                        m_current_segment = m_path->m_segments.size() - 1;
                        obj = m_path->m_segments[m_current_segment];
                        m_current_segment_pos = obj.m_distance;
                    }
                    else {
                        // Keep the cursor at the endpoint for saves and reversals.
                        m_current_segment_pos = 0.0f;
                    }
                    return false;
                }

                // set current segment object
                m_current_segment--;
                obj = m_path->m_segments[m_current_segment];

                m_current_segment_pos = obj.m_distance;
                distance -= remaining;
            }
            else {
                m_current_segment_pos -= distance;
                m_pos_x = obj.m_x1 + obj.m_ux * m_current_segment_pos;
                m_pos_y = obj.m_y1 + obj.m_uy * m_current_segment_pos;

                return true;
            }
        }
    }

    return false;
}

/* *** *** *** *** *** *** PathSegment *** *** *** *** *** *** *** *** *** *** *** */

PathSegment::PathSegment(void)
{
    m_x1 = 0;
    m_y1 = 0;
    m_x2 = 0;
    m_y2 = 0;

    m_ux = 0;
    m_uy = 0;
    m_distance = 0;
}

PathSegment::~PathSegment(void)
{

}

void PathSegment::Set_Pos(float x1, float y1, float x2, float y2)
{
    m_x1 = x1;
    m_y1 = y1;
    m_x2 = x2;
    m_y2 = y2;

    Update();
}

void PathSegment::Set_Pos_Start(float x1, float y1)
{
    m_x1 = x1;
    m_y1 = y1;

    Update();
}

void PathSegment::Set_Pos_End(float x2, float y2)
{
    m_x2 = x2;
    m_y2 = y2;

    Update();
}

void PathSegment::Set_Pos_Start_X(float x1)
{
    m_x1 = x1;

    Update();
}

void PathSegment::Set_Pos_Start_Y(float y1)
{
    m_y1 = y1;

    Update();
}

void PathSegment::Set_Pos_End_X(float x2)
{
    m_x2 = x2;

    Update();
}

void PathSegment::Set_Pos_End_Y(float y2)
{
    m_y2 = y2;

    Update();
}

void PathSegment::Update(void)
{
    float dx = m_x2 - m_x1;
    float dy = m_y2 - m_y1;
    // distance
    m_distance = sqrt(dx * dx + dy * dy);
    // unit vector
    if (m_distance != 0) {
        m_ux = dx / m_distance;
        m_uy = dy / m_distance;
    }
}

/* *** *** *** *** *** *** *** Path class *** *** *** *** *** *** *** *** *** *** */

Path::Path(SpriteManager* sprite_manager)
    : Sprite(sprite_manager, "path")
{
    // Set defaults
    Path::Init();
}

Path::Path(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : Sprite(sprite_manager, "path")
{
    Path::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    // Level loading links followers after all objects have been added.
    m_identifier = attributes["identifier"];

    // show line
    Set_Show_Line(attributes.fetch<bool>("show_line", m_show_line));

    // rewind
    Set_Rewind(attributes.fetch<bool>("rewind", m_rewind));

    Load_Segments(attributes);
}

void Path::Normalize_Segment_Sound_Paths(XmlAttributes& attributes)
{
    for (unsigned int index = 0; ; ++index) {
        const auto prefix = "segment_" + std::to_string(index);
        if (!attributes.exists(prefix + "_x1"))
            break;
        attributes.Normalize_Relative_Asset_Path(prefix + "_camera_sound", GAME_SOUNDS_DIR);
    }
}

bool Path::Load_Segments(XmlAttributes& attributes)
{
    Normalize_Segment_Sound_Paths(attributes);
    std::vector<PathSegment> segments;
    // Keep the existing route if one record has invalid geometry.
    for (unsigned int count = 0; ; ++count) {
        const auto str_pos = int_to_string(count);
        const auto key = "segment_" + str_pos;
        if (!attributes.exists(key + "_x1") && !attributes.exists(key + "_y1") &&
            !attributes.exists(key + "_x2") && !attributes.exists(key + "_y2"))
            break;

        const auto x1 = SaveLevelObject::Read_Float(attributes, key + "_x1");
        const auto y1 = SaveLevelObject::Read_Float(attributes, key + "_y1");
        const auto x2 = SaveLevelObject::Read_Float(attributes, key + "_x2");
        const auto y2 = SaveLevelObject::Read_Float(attributes, key + "_y2");
        if (!x1 || !y1 || !x2 || !y2) {
            std::cerr << "Ignoring path geometry with invalid coordinates in segment " << count << std::endl;
            return false;
        }

        PathSegment obj;
        obj.Set_Pos(*x1, *y1, *x2, *y2);
        if (!std::isfinite(obj.m_distance)) {
            std::cerr << "Ignoring path geometry with an invalid length in segment " << count << std::endl;
            return false;
        }

        if (const auto pause = SaveLevelObject::Read_Float(attributes, "segment_" + str_pos + "_camera_pause"))
            obj.m_camera_pause_seconds = std::clamp(*pause, 0.0f, 60.0f);
        // Older levels used one switch to ease both ends of a segment.
        const bool smooth = attributes.fetch<bool>("segment_" + str_pos + "_camera_smooth", false);
        obj.m_camera_ease_in = attributes.fetch<bool>("segment_" + str_pos + "_camera_ease_in", smooth);
        obj.m_camera_ease_out = attributes.fetch<bool>("segment_" + str_pos + "_camera_ease_out", smooth);
        obj.m_camera_speed_percent = std::clamp(SaveLevelObject::Read_Int(attributes, "segment_" + str_pos + "_camera_speed_percent").value_or(100), 10, 500);
        obj.m_camera_caption = attributes.fetch<std::string>("segment_" + str_pos + "_camera_caption", "");
        obj.m_camera_cue = attributes.fetch<std::string>("segment_" + str_pos + "_camera_cue", "");
        obj.m_camera_sound = attributes.fetch<std::string>("segment_" + str_pos + "_camera_sound", "");
        obj.m_camera_sound_percent = std::clamp(attributes.fetch<int>("segment_" + str_pos + "_camera_sound_percent", 100), 0, 100);
        obj.m_camera_actor_uid = std::max(-1, attributes.fetch<int>("segment_" + str_pos + "_camera_actor_uid", -1));
        obj.m_camera_actor_follows = attributes.fetch<bool>("segment_" + str_pos + "_camera_actor_follows", false);
        obj.m_camera_actor_group = attributes.fetch<bool>("segment_" + str_pos + "_camera_actor_group", false);
        obj.m_camera_actor_path = attributes.fetch<std::string>("segment_" + str_pos + "_camera_actor_path", "");
        const std::string track_prefix = "segment_" + str_pos + "_camera_actor_track_";
        if (attributes.exists(track_prefix + "count")) {
            const int stored_count = std::max(0, attributes.fetch<int>(track_prefix + "count", 0));
            const auto count = std::min(static_cast<size_t>(stored_count), attributes.size());
            for (size_t index = 0; index < count; ++index) {
                const auto key = track_prefix + std::to_string(index);
                const int uid = std::max(-1, attributes.fetch<int>(key + "_uid", -1));
                obj.m_camera_actor_tracks.push_back({uid, attributes.fetch<std::string>(key + "_path", ""),
                    attributes.fetch<bool>(key + "_follows", true)});
            }
        }
        else {
            const auto legacy = "segment_" + str_pos + "_camera_second_actor_";
            const int uid = std::max(-1, attributes.fetch<int>(legacy + "uid", -1));
            const auto path = attributes.fetch<std::string>(legacy + "path", "");
            if (uid >= 0 || !path.empty())
                obj.m_camera_actor_tracks.push_back({uid, path});
        }

        if (const auto rotation = SaveLevelObject::Read_Float(attributes, "segment_" + str_pos + "_camera_actor_rotation"))
            obj.m_camera_actor_rotation = std::fmod(*rotation, 360.0f);
        if (const auto scale = SaveLevelObject::Read_Float(attributes, "segment_" + str_pos + "_camera_actor_scale");
            scale && *scale > 0.0f)
            obj.m_camera_actor_scale = *scale;
        if (const auto opacity = SaveLevelObject::Read_Float(attributes, "segment_" + str_pos + "_camera_actor_opacity"))
            obj.m_camera_actor_opacity = std::clamp(*opacity, 0.0f, 100.0f);

        segments.push_back(std::move(obj));
    }
    m_segments = std::move(segments);
    return true;
}

Path::~Path(void)
{
    Remove_Links();
}

void Path::Init(void)
{
    m_sprite_array = ARRAY_ACTIVE;
    m_type = TYPE_PATH;
    m_massive_type = MASS_PASSIVE;
    m_editor_pos_z = 0.11f;
    m_show_line = false;

    m_name = _("Path");

    // size
    m_rect.m_w = 10;
    m_rect.m_h = 10;
    m_col_rect.m_w = m_rect.m_w;
    m_col_rect.m_h = m_rect.m_h;
    m_start_rect.m_w = m_rect.m_w;
    m_start_rect.m_h = m_rect.m_h;

    m_rewind = false;
    m_editor_color = Color(static_cast<uint8_t>(100), 150, 200, 128);
    m_editor_selected_segment = 0;

    mp_x1_box      = NULL;
    mp_x2_box      = NULL;
    mp_y1_box      = NULL;
    mp_y2_box      = NULL;
    mp_segment_box = NULL;
}

Path* Path::Create_Copy() const
{
    Path* path = new Path(m_sprite_manager);
    path->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    path->m_segments = m_segments;
    path->m_identifier = m_identifier;
    path->Set_Rewind(m_rewind);
    return path;
}

std::string Path::Get_XML_Type_Name()
{
    return "";
}

xmlpp::Element* Path::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Sprite::Save_To_XML_Node(p_element);

    Save_Path_Properties(p_node);
    return p_node;
}

void Path::Save_Path_Properties(xmlpp::Element* p_node) const
{
    // Attributes
    Add_Property(p_node, "identifier", m_identifier);
    Add_Property(p_node, "show_line", m_show_line);
    Add_Property(p_node, "rewind", m_rewind);

    // segments
    // This is ugly XML because TSC's loader does not support nested
    // XML tags currently.
    for (unsigned int i=0; i < m_segments.size(); i++) {
        std::string str_pos = int_to_string(i);

        Add_Property(p_node, "segment_" + str_pos + "_x1", float_to_roundtrip_string(m_segments[i].m_x1));
        Add_Property(p_node, "segment_" + str_pos + "_y1", float_to_roundtrip_string(m_segments[i].m_y1));
        Add_Property(p_node, "segment_" + str_pos + "_x2", float_to_roundtrip_string(m_segments[i].m_x2));
        Add_Property(p_node, "segment_" + str_pos + "_y2", float_to_roundtrip_string(m_segments[i].m_y2));
        if (m_segments[i].m_camera_pause_seconds > 0.0f)
            Add_Property(p_node, "segment_" + str_pos + "_camera_pause", float_to_roundtrip_string(m_segments[i].m_camera_pause_seconds));
        if (m_segments[i].m_camera_ease_in && m_segments[i].m_camera_ease_out)
            Add_Property(p_node, "segment_" + str_pos + "_camera_smooth", true);
        else if (m_segments[i].m_camera_ease_in)
            Add_Property(p_node, "segment_" + str_pos + "_camera_ease_in", true);
        else if (m_segments[i].m_camera_ease_out)
            Add_Property(p_node, "segment_" + str_pos + "_camera_ease_out", true);
        if (m_segments[i].m_camera_speed_percent != 100)
            Add_Property(p_node, "segment_" + str_pos + "_camera_speed_percent", m_segments[i].m_camera_speed_percent);
        if (!m_segments[i].m_camera_caption.empty())
            Add_Property(p_node, "segment_" + str_pos + "_camera_caption", m_segments[i].m_camera_caption);
        if (!m_segments[i].m_camera_cue.empty())
            Add_Property(p_node, "segment_" + str_pos + "_camera_cue", m_segments[i].m_camera_cue);
        if (!m_segments[i].m_camera_sound.empty())
            Add_Property(p_node, "segment_" + str_pos + "_camera_sound", m_segments[i].m_camera_sound);
        if (m_segments[i].m_camera_sound_percent != 100)
            Add_Property(p_node, "segment_" + str_pos + "_camera_sound_percent", m_segments[i].m_camera_sound_percent);
        if (m_segments[i].m_camera_actor_uid >= 0)
            Add_Property(p_node, "segment_" + str_pos + "_camera_actor_uid", m_segments[i].m_camera_actor_uid);
        if (m_segments[i].m_camera_actor_follows)
            Add_Property(p_node, "segment_" + str_pos + "_camera_actor_follows", true);
        if (m_segments[i].m_camera_actor_group)
            Add_Property(p_node, "segment_" + str_pos + "_camera_actor_group", true);
        if (!m_segments[i].m_camera_actor_path.empty())
            Add_Property(p_node, "segment_" + str_pos + "_camera_actor_path", m_segments[i].m_camera_actor_path);
        const auto& tracks = m_segments[i].m_camera_actor_tracks;
        if (!tracks.empty()) {
            const std::string track_prefix = "segment_" + str_pos + "_camera_actor_track_";
            Add_Property(p_node, track_prefix + "count", std::to_string(tracks.size()));
            for (size_t index = 0; index < tracks.size(); ++index) {
                const auto key = track_prefix + std::to_string(index);
                Add_Property(p_node, key + "_uid", tracks[index].uid);
                if (!tracks[index].path.empty())
                    Add_Property(p_node, key + "_path", tracks[index].path);
                if (!tracks[index].follows)
                    Add_Property(p_node, key + "_follows", false);
            }
        }
        if (m_segments[i].m_camera_actor_rotation)
            Add_Property(p_node, "segment_" + str_pos + "_camera_actor_rotation", float_to_roundtrip_string(*m_segments[i].m_camera_actor_rotation));
        if (m_segments[i].m_camera_actor_scale)
            Add_Property(p_node, "segment_" + str_pos + "_camera_actor_scale", float_to_roundtrip_string(*m_segments[i].m_camera_actor_scale));
        if (m_segments[i].m_camera_actor_opacity)
            Add_Property(p_node, "segment_" + str_pos + "_camera_actor_opacity", float_to_roundtrip_string(*m_segments[i].m_camera_actor_opacity));
    }
}

void Path::Load_From_Savegame(SaveLevelObject* save_object)
{
    const auto x = save_object->Read_Float("new_posx");
    const auto y = save_object->Read_Float("new_posy");
    if (x || y)
        Set_Pos(x.value_or(m_pos_x), y.value_or(m_pos_y));

    if (!save_object->exists("identifier"))
        return;

    auto attributes = save_object->m_properties;

    if (!Load_Segments(attributes))
        return;
    Set_Show_Line(attributes.fetch<bool>("show_line", m_show_line));
    Set_Rewind(attributes.fetch<bool>("rewind", m_rewind));
    if (m_identifier != attributes["identifier"])
        Set_Identifier(attributes["identifier"]);
}

bool Path::Save_To_Savegame_XML_Node(xmlpp::Element* node) const
{
    const bool moved = m_pos_x != m_start_pos_x || m_pos_y != m_start_pos_y;
    // Spawned paths already store their geometry in the spawned object XML.
    if (m_spawned && !moved)
        return false;
    Sprite::Save_To_Savegame_XML_Node(node);
    Save_Changed_Position(node);
    if (!m_spawned)
        Save_Path_Properties(node);
    return true;
}

void Path::Set_Identifier(const std::string& identifier)
{
    m_identifier = identifier;

    // remove linked objects
    Remove_Links();

    if (m_identifier.empty() || !m_sprite_manager)
        return;

    // Relink followers in this path's scene.
    for (auto* object : m_sprite_manager->objects) {
        if (object->m_auto_destroy)
            continue;

        if (auto* enemy = dynamic_cast<StaticEnemy*>(object)) {
            if (enemy->m_path_state.m_path_identifier == m_identifier)
                enemy->Init_Links();
        }
        else if (auto* platform = dynamic_cast<MovingPlatform*>(object)) {
            if (platform->m_path_state.m_path_identifier == m_identifier)
                platform->Init_Links();
        }
    }
}

void Path::Set_Show_Line(bool show)
{
    m_show_line = show;
}

void Path::Set_Rewind(bool rewind)
{
    // already set
    if (m_rewind == rewind) {
        return;
    }

    m_rewind = rewind;

    for (PathStateList::iterator itr = m_linked_path_states.begin(); itr != m_linked_path_states.end(); ++itr) {
        PathState* obj = (*itr);

        // reset backwards moving
        if (!obj->m_forward) {
            obj->Move_From_Segment(obj->m_current_segment);
        }
    }
}

void Path::Create_Link(PathState* path_state)
{
    if (!path_state) {
        return;
    }

    m_linked_path_states.push_back(path_state);
}

void Path::Remove_Link(PathState* path_state)
{
    if (!path_state) {
        return;
    }

    // get iterator
    PathStateList::iterator itr = std::find(m_linked_path_states.begin(), m_linked_path_states.end(), path_state);

    // if available
    if (itr != m_linked_path_states.end()) {
        // erase
        m_linked_path_states.erase(itr);
    }
}

void Path::Remove_Links(void)
{
    for (PathStateList::iterator itr = m_linked_path_states.begin(); itr != m_linked_path_states.end(); ++itr) {
        PathState* obj = (*itr);

        obj->Path_Destroyed_Event();
    }
    m_linked_path_states.clear();
}

void Path::Update(void)
{
    if (!m_valid_update) {
        return;
    }
}

void Path::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // Draw the color rect (the path’s clickable area in the editor).
    // When ingame path drawing has been requested, don’t do so as it
    // doesn’t belong to the real path.
    if (!m_show_line || editor_enabled || game_debug)
        pVideo->Draw_Rect(m_col_rect.m_x - pActive_Camera->m_x, m_col_rect.m_y - pActive_Camera->m_y, m_col_rect.m_w, m_col_rect.m_h, m_editor_pos_z, &m_editor_color);

    // draw segments
    int count = 0;
    for (PathList::iterator itr = m_segments.begin(); itr != m_segments.end(); ++itr) {
        PathSegment obj = (*itr);

        Color line_color = m_editor_color;

        if (count % 2 != 1) {
            line_color.blue = 255;
        }

        // create request
        LineRequest* line_request = new LineRequest();
        pVideo->Draw_Line(m_col_rect.m_x + obj.m_x1 - pActive_Camera->m_x, m_col_rect.m_y + obj.m_y1 - pActive_Camera->m_y, m_col_rect.m_x + obj.m_x2 - pActive_Camera->m_x, m_col_rect.m_y + obj.m_y2 - pActive_Camera->m_y, m_editor_pos_z + 0.00001f, &line_color, line_request);
        line_request->m_line_width = 2;
        // add request
        pRenderer->Add(line_request);

        count++;
    }
}

bool Path::Is_Draw_Valid(void)
{
    // if editor not enabled, line drawing hasn’t been requested
    // manually and debug mode is not active
    if (!editor_enabled && !m_show_line && !game_debug) {
        return false;
    }

    // if not active on the screen or not mouse object
    if (!m_active || (!Is_Visible_On_Screen() && pMouseCursor->m_active_object != this)) {
        return false;
    }

    return true;
}

void Path::Add_Editor_Path_Items(CEGUI::Combobox& chooser, const SpriteManager& sprites)
{
    std::set<std::string> identifiers;
    for (const auto* sprite : sprites.objects) {
        const auto* route = dynamic_cast<const Path*>(sprite);
        if (route && !route->m_auto_destroy && !route->m_spawned && !route->m_identifier.empty())
            identifiers.insert(route->m_identifier);
    }
    for (const auto& identifier : identifiers)
        chooser.addItem(new CEGUI::ListboxTextItem(reinterpret_cast<const CEGUI::utf8*>(identifier.c_str())));
}

void Path::Add_Editor_Actor_Items(CEGUI::Combobox& chooser, const SpriteManager& sprites, const Sprite* excluded)
{
    chooser.setReadOnly(true);
    // Offset item IDs so that "No actor" (-1) and Alex (0) both have unsigned IDs.
    chooser.addItem(new CEGUI::ListboxTextItem(UTF8_("No actor"), 0));
    chooser.addItem(new CEGUI::ListboxTextItem(UTF8_("Alex"), 1));
    std::set<int> listed_actors;
    for (const auto* sprite : sprites.objects) {
        if (sprite == excluded || sprite->m_auto_destroy || sprite->m_spawned || sprite->m_uid <= 0 ||
            !listed_actors.insert(sprite->m_uid).second)
            continue;
        const auto name = sprite->Create_Name();
        const auto label = (name.empty() ? sprite->m_type_name : name) +
                           " (#" + int_to_string(sprite->m_uid) + ")";
        chooser.addItem(new CEGUI::ListboxTextItem(
            reinterpret_cast<const CEGUI::utf8*>(label.c_str()), static_cast<unsigned int>(sprite->m_uid) + 1));
    }
}

void Path::Select_Editor_Actor(CEGUI::Combobox& chooser, int uid)
{
    const auto id = static_cast<unsigned int>(uid + 1LL);
    for (size_t index = 0; index < chooser.getItemCount(); ++index) {
        auto* item = chooser.getListboxItemFromIndex(index);
        if (item->getID() == id) {
            chooser.setItemSelectState(item, true);
            chooser.setText(item->getText());
            return;
        }
    }
    chooser.getDropList()->clearAllSelections();
    chooser.setText(int_to_string(uid));
}

void Path::Editor_Activate(void)
{
    // A legacy or unfinished level can contain a path without any segments.
    if (m_segments.empty()) {
        m_segments.emplace_back().Set_Pos(0.0f, 0.0f, 0.0f, 200.0f);
        for (auto* state : m_linked_path_states)
            state->Move_Reset();
    }
    if (m_editor_selected_segment >= m_segments.size())
        m_editor_selected_segment = 0;

    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // identifier
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "path_identifier"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Identifier"), UTF8_("Enter a unique path name, then press Enter or leave the field to update its references."), editbox);

    editbox->setText(reinterpret_cast<const CEGUI::utf8*>(m_identifier.c_str()));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextAccepted, CEGUI::Event::Subscriber(&Path::Editor_Commit_Identifier, this));
    editbox->subscribeEvent(CEGUI::Window::EventDeactivated, CEGUI::Event::Subscriber(&Path::Editor_Commit_Identifier, this));

    // show path moving line
    CEGUI::Combobox* combobox_line = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "path_show_line"));

    combobox_line->addItem(new CEGUI::ListboxTextItem("show"));
    combobox_line->addItem(new CEGUI::ListboxTextItem("hide"));

    if (m_show_line)
        combobox_line->setText("show");
    else
        combobox_line->setText("hide");

    combobox_line->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Path::Editor_Show_Line_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Show Line"), UTF8_("Wether or not to show the path's moving line ingame."), combobox_line);

    // move type
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "path_move_type"));

    combobox->addItem(new CEGUI::ListboxTextItem("mirror"));
    combobox->addItem(new CEGUI::ListboxTextItem("rewind"));

    if (m_rewind) {
        combobox->setText("rewind");
    }
    else {
        combobox->setText("mirror");
    }

    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Path::Editor_Move_Type_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Move Type"), UTF8_("Movement type. Mirror moves forth and back and rewind starts from the beginning again."), combobox);

    // selected segment
    mp_segment_box = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "path_selected_segment"));

    for (unsigned int count = 0; count < m_segments.size(); count++) {
        mp_segment_box->addItem(new CEGUI::ListboxTextItem(int_to_string(count)));
    }

    mp_segment_box->setText(int_to_string(m_editor_selected_segment));

    mp_segment_box->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Path::Editor_Selected_Segment_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Segment"), UTF8_("Select the Segment to edit."), mp_segment_box);

    auto* focus = static_cast<CEGUI::PushButton*>(wmgr.createWindow("TSCLook256/Button", "path_focus_waypoint"));
    focus->setText(UTF8_("Go to waypoint"));
    const auto focus_waypoint = [this] {
        if (!pActive_Camera || m_editor_selected_segment >= m_segments.size())
            return false;
        const auto& segment = m_segments[m_editor_selected_segment];
        pActive_Camera->Set_Pos(m_col_rect.m_x + segment.m_x2 - game_res_w * 0.5f,
                                m_col_rect.m_y + segment.m_y2 - game_res_h * 0.5f);
        return true;
    };
    focus->subscribeEvent(CEGUI::PushButton::EventClicked, [focus_waypoint](const CEGUI::EventArgs&) {
        return focus_waypoint();
    });
    pLevel_Editor->Add_Config_Widget("-", UTF8_("Center the editor view on the selected segment's endpoint."), focus);

    const auto select_and_focus = [this, focus_waypoint](unsigned int segment) {
        if (!Select_Editor_Segment(segment))
            return false;
        Editor_State_Update();
        focus_waypoint();
        return true;
    };
    mp_previous_waypoint = static_cast<CEGUI::PushButton*>(wmgr.createWindow("TSCLook256/Button", "path_previous_waypoint"));
    mp_previous_waypoint->setText(UTF8_("Previous waypoint"));
    mp_previous_waypoint->setEnabled(m_editor_selected_segment > 0);
    mp_previous_waypoint->subscribeEvent(CEGUI::PushButton::EventClicked, [this, select_and_focus](const CEGUI::EventArgs&) {
        return m_editor_selected_segment > 0 && select_and_focus(m_editor_selected_segment - 1);
    });
    pLevel_Editor->Add_Config_Widget("-", UTF8_("Edit and center the preceding waypoint."), mp_previous_waypoint);

    mp_next_waypoint = static_cast<CEGUI::PushButton*>(wmgr.createWindow("TSCLook256/Button", "path_next_waypoint"));
    mp_next_waypoint->setText(UTF8_("Next waypoint"));
    mp_next_waypoint->setEnabled(m_editor_selected_segment + 1 < m_segments.size());
    mp_next_waypoint->subscribeEvent(CEGUI::PushButton::EventClicked, [this, select_and_focus](const CEGUI::EventArgs&) {
        return select_and_focus(m_editor_selected_segment + 1);
    });
    pLevel_Editor->Add_Config_Widget("-", UTF8_("Edit and center the following waypoint."), mp_next_waypoint);

    // button add
    CEGUI::PushButton* pushbutton = static_cast<CEGUI::PushButton*>(wmgr.createWindow("TSCLook256/Button", "path_segment_add"));
    pLevel_Editor->Add_Config_Widget("-", UTF8_("Add a Segment after the selected one."), pushbutton);

    pushbutton->setText(UTF8_("Add"));
    pushbutton->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&Path::Editor_Button_Add_Segment_Clicked, this));

    // button delete
    pushbutton = static_cast<CEGUI::PushButton*>(wmgr.createWindow("TSCLook256/Button", "path_segment_delete"));
    pLevel_Editor->Add_Config_Widget("-", UTF8_("Delete the selected Segment."), pushbutton);

    pushbutton->setText(UTF8_("Delete"));
    pushbutton->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&Path::Editor_Button_Delete_Segment_Clicked, this));

    // selected segment x1
    mp_x1_box = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "path_segment_x1"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Pos X1"), UTF8_("Line position X1"), mp_x1_box);

    // mp_x1_box->setValidationString("[-+]?[0-9]*\\.?[0-9]*");
    mp_x1_box->setText(int_to_string(static_cast<int>(m_segments[m_editor_selected_segment].m_x1)));
    mp_x1_box->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Path::Editor_Pos_X1_Text_Changed, this));

    // selected segment y1
    mp_y1_box = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "path_segment_y1"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Y1"), UTF8_("Line position Y1"), mp_y1_box);

    // mp_y1_box->setValidationString("[-+]?[0-9]*\\.?[0-9]*");
    mp_y1_box->setText(int_to_string(static_cast<int>(m_segments[m_editor_selected_segment].m_y1)));
    mp_y1_box->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Path::Editor_Pos_Y1_Text_Changed, this));

    // selected segment x2
    mp_x2_box = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "path_segment_x2"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Pos X2"), UTF8_("Line position X2"), mp_x2_box);

    // mp_x2_box->setValidationString("[-+]?[0-9]*\\.?[0-9]*");
    mp_x2_box->setText(int_to_string(static_cast<int>(m_segments[m_editor_selected_segment].m_x2)));
    mp_x2_box->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Path::Editor_Pos_X2_Text_Changed, this));

    // selected segment y2
    mp_y2_box = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "path_segment_y2"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Y2"), UTF8_("Line position Y2"), mp_y2_box);

    // mp_y2_box->setValidationString("[-+]?[0-9]*\\.?[0-9]*");
    mp_y2_box->setText(int_to_string(static_cast<int>(m_segments[m_editor_selected_segment].m_y2)));
    mp_y2_box->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Path::Editor_Pos_Y2_Text_Changed, this));

    mp_camera_pause = static_cast<CEGUI::Spinner*>(wmgr.createWindow("TSCLook256/Spinner", "path_segment_camera_pause"));
    mp_camera_pause->setTextInputMode(CEGUI::Spinner::FloatingPoint);
    mp_camera_pause->setMinimumValue(0.0f);
    mp_camera_pause->setMaximumValue(60.0f);
    mp_camera_pause->setStepSize(0.25f);
    mp_camera_pause->setCurrentValue(m_segments[m_editor_selected_segment].m_camera_pause_seconds);
    mp_camera_pause->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this](const CEGUI::EventArgs&) {
        m_segments[m_editor_selected_segment].m_camera_pause_seconds = static_cast<float>(mp_camera_pause->getCurrentValue());
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Camera pause"), UTF8_("Seconds to hold the cinematic camera at the end of this segment."), mp_camera_pause);

    mp_camera_speed_percent = static_cast<CEGUI::Spinner*>(wmgr.createWindow("TSCLook256/Spinner", "path_segment_camera_speed_percent"));
    mp_camera_speed_percent->setTextInputMode(CEGUI::Spinner::Integer);
    mp_camera_speed_percent->setMinimumValue(10);
    mp_camera_speed_percent->setMaximumValue(500);
    mp_camera_speed_percent->setStepSize(10);
    mp_camera_speed_percent->setCurrentValue(m_segments[m_editor_selected_segment].m_camera_speed_percent);
    mp_camera_speed_percent->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this](const CEGUI::EventArgs&) {
        m_segments[m_editor_selected_segment].m_camera_speed_percent = static_cast<int>(mp_camera_speed_percent->getCurrentValue());
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Camera speed"), UTF8_("Percentage of the trigger speed used on this segment."), mp_camera_speed_percent);

    const auto add_easing = [this, &wmgr](const char* name, const CEGUI::String& label,
                                         const CEGUI::String& tooltip, bool PathSegment::* setting) {
        auto* field = static_cast<CEGUI::ToggleButton*>(wmgr.createWindow("TSCLook256/Checkbox", name));
        field->setSelected(m_segments[m_editor_selected_segment].*setting);
        field->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this, field, setting](const CEGUI::EventArgs&) {
            m_segments[m_editor_selected_segment].*setting = field->isSelected();
            return true;
        });
        pLevel_Editor->Add_Config_Widget(label, tooltip, field);
        return field;
    };
    mp_camera_ease_in = add_easing("path_segment_camera_ease_in", UTF8_("Ease in"),
        UTF8_("Start the cinematic camera and following actor smoothly on this segment."), &PathSegment::m_camera_ease_in);
    mp_camera_ease_out = add_easing("path_segment_camera_ease_out", UTF8_("Ease out"),
        UTF8_("Stop the cinematic camera and following actor smoothly on this segment."), &PathSegment::m_camera_ease_out);

    mp_camera_caption = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "path_segment_camera_caption"));
    mp_camera_caption->setText(reinterpret_cast<const CEGUI::utf8*>(
        m_segments[m_editor_selected_segment].m_camera_caption.c_str()));
    mp_camera_caption->subscribeEvent(CEGUI::Editbox::EventTextChanged, [this](const CEGUI::EventArgs&) {
        m_segments[m_editor_selected_segment].m_camera_caption = mp_camera_caption->getText().c_str();
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Camera caption"), UTF8_("Message shown when the cinematic camera reaches the end of this segment."), mp_camera_caption);

    mp_camera_cue = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "path_segment_camera_cue"));
    mp_camera_cue->setText(reinterpret_cast<const CEGUI::utf8*>(
        m_segments[m_editor_selected_segment].m_camera_cue.c_str()));
    mp_camera_cue->subscribeEvent(CEGUI::Editbox::EventTextChanged, [this](const CEGUI::EventArgs&) {
        m_segments[m_editor_selected_segment].m_camera_cue = mp_camera_cue->getText().c_str();
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Script cue"), UTF8_("Optional name sent to the trigger's on_cue callback at this waypoint."), mp_camera_cue);

    mp_camera_sound = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "path_segment_camera_sound"));
    mp_camera_sound->setText(reinterpret_cast<const CEGUI::utf8*>(
        m_segments[m_editor_selected_segment].m_camera_sound.c_str()));
    mp_camera_sound->subscribeEvent(CEGUI::Editbox::EventTextChanged, [this](const CEGUI::EventArgs&) {
        m_segments[m_editor_selected_segment].m_camera_sound = mp_camera_sound->getText().c_str();
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Camera sound"), UTF8_("Sound file relative to the sounds directory, played at the end of this segment."), mp_camera_sound);

    mp_camera_sound_percent = static_cast<CEGUI::Spinner*>(wmgr.createWindow("TSCLook256/Spinner", "path_segment_camera_sound_percent"));
    mp_camera_sound_percent->setTextInputMode(CEGUI::Spinner::Integer);
    mp_camera_sound_percent->setMinimumValue(0);
    mp_camera_sound_percent->setMaximumValue(100);
    mp_camera_sound_percent->setCurrentValue(m_segments[m_editor_selected_segment].m_camera_sound_percent);
    mp_camera_sound_percent->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this](const CEGUI::EventArgs&) {
        m_segments[m_editor_selected_segment].m_camera_sound_percent = static_cast<int>(mp_camera_sound_percent->getCurrentValue());
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Camera sound volume"), UTF8_("Percentage of the player's sound volume. Zero skips the sound."), mp_camera_sound_percent);

    auto* actor_choice = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "path_segment_actor_choice"));
    Add_Editor_Actor_Items(*actor_choice, *m_sprite_manager, this);
    actor_choice->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, [this, actor_choice](const CEGUI::EventArgs&) {
        if (const auto* item = actor_choice->getSelectedItem())
            mp_camera_actor->setCurrentValue(static_cast<double>(item->getID()) - 1);
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Actor"), UTF8_("Choose which level object moves in this segment."), actor_choice);

    mp_camera_actor = static_cast<CEGUI::Spinner*>(wmgr.createWindow("TSCLook256/Spinner", "path_segment_camera_actor"));
    mp_camera_actor->setTextInputMode(CEGUI::Spinner::Integer);
    mp_camera_actor->setMinimumValue(-1);
    mp_camera_actor->setMaximumValue(std::numeric_limits<int>::max());
    mp_camera_actor->setCurrentValue(m_segments[m_editor_selected_segment].m_camera_actor_uid);
    Select_Editor_Actor(*actor_choice, m_segments[m_editor_selected_segment].m_camera_actor_uid);
    mp_camera_actor->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this, actor_choice](const CEGUI::EventArgs&) {
        const int uid = static_cast<int>(mp_camera_actor->getCurrentValue());
        m_segments[m_editor_selected_segment].m_camera_actor_uid = uid;
        Select_Editor_Actor(*actor_choice, uid);
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Actor UID"), UTF8_("Enter an object UID directly. Use 0 for Alex or -1 to leave actors in place."), mp_camera_actor);

    mp_camera_actor_follows = static_cast<CEGUI::ToggleButton*>(wmgr.createWindow("TSCLook256/Checkbox", "path_segment_camera_actor_follows"));
    mp_camera_actor_follows->setSelected(m_segments[m_editor_selected_segment].m_camera_actor_follows);
    mp_camera_actor_follows->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this](const CEGUI::EventArgs&) {
        m_segments[m_editor_selected_segment].m_camera_actor_follows = mp_camera_actor_follows->isSelected();
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Actor follows segment"), UTF8_("Move the selected object while the camera crosses this segment."), mp_camera_actor_follows);

    mp_camera_actor_group = static_cast<CEGUI::ToggleButton*>(wmgr.createWindow("TSCLook256/Checkbox", "path_segment_camera_actor_group"));
    mp_camera_actor_group->setSelected(m_segments[m_editor_selected_segment].m_camera_actor_group);
    mp_camera_actor_group->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this](const CEGUI::EventArgs&) {
        m_segments[m_editor_selected_segment].m_camera_actor_group = mp_camera_actor_group->isSelected();
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Move actor group"), UTF8_("Translate the other objects in the selected actor's editor group by the same amount."), mp_camera_actor_group);

    auto* actor_path = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "path_segment_camera_actor_path"));
    Add_Editor_Path_Items(*actor_path, *m_sprite_manager);
    mp_camera_actor_path = actor_path->getEditbox();
    mp_camera_actor_path->setText(reinterpret_cast<const CEGUI::utf8*>(
        m_segments[m_editor_selected_segment].m_camera_actor_path.c_str()));
    mp_camera_actor_path->subscribeEvent(CEGUI::Editbox::EventTextChanged, [this](const CEGUI::EventArgs&) {
        m_segments[m_editor_selected_segment].m_camera_actor_path = mp_camera_actor_path->getText().c_str();
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Actor path"), UTF8_("Identifier of a separate path for the actor. Leave empty to use this camera segment."), actor_path);

    mp_camera_actor_rotation = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "path_segment_camera_actor_rotation"));
    const auto rotation = m_segments[m_editor_selected_segment].m_camera_actor_rotation;
    mp_camera_actor_rotation->setText(rotation ? float_to_string(*rotation, 6, false) : "");
    mp_camera_actor_rotation->subscribeEvent(CEGUI::Editbox::EventTextChanged, [this](const CEGUI::EventArgs&) {
        auto& rotation = m_segments[m_editor_selected_segment].m_camera_actor_rotation;
        const std::string text = mp_camera_actor_rotation->getText().c_str();
        if (text.empty()) {
            rotation.reset();
        }
        else if (Is_Valid_Number(text)) {
            const float value = string_to_float(text);
            if (std::isfinite(value))
                rotation = std::fmod(value, 360.0f);
        }
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Actor rotation"), UTF8_("Degrees of rotation at this waypoint. Leave empty to keep the actor's current rotation."), mp_camera_actor_rotation);

    mp_camera_actor_scale = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "path_segment_camera_actor_scale"));
    const auto scale = m_segments[m_editor_selected_segment].m_camera_actor_scale;
    mp_camera_actor_scale->setText(scale ? float_to_string(*scale, 6, false) : "");
    mp_camera_actor_scale->subscribeEvent(CEGUI::Editbox::EventTextChanged, [this](const CEGUI::EventArgs&) {
        auto& scale = m_segments[m_editor_selected_segment].m_camera_actor_scale;
        const std::string text = mp_camera_actor_scale->getText().c_str();
        if (text.empty()) {
            scale.reset();
        }
        else if (Is_Valid_Number(text)) {
            const float value = string_to_float(text);
            if (std::isfinite(value) && value > 0.0f)
                scale = value;
        }
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Actor scale"), UTF8_("Size multiplier at this waypoint. Leave empty to keep the actor's current scale."), mp_camera_actor_scale);

    mp_camera_actor_opacity = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "path_segment_camera_actor_opacity"));
    const auto opacity = m_segments[m_editor_selected_segment].m_camera_actor_opacity;
    mp_camera_actor_opacity->setText(opacity ? float_to_string(*opacity, 6, false) : "");
    mp_camera_actor_opacity->subscribeEvent(CEGUI::Editbox::EventTextChanged, [this](const CEGUI::EventArgs&) {
        auto& opacity = m_segments[m_editor_selected_segment].m_camera_actor_opacity;
        const std::string text = mp_camera_actor_opacity->getText().c_str();
        if (text.empty()) {
            opacity.reset();
        }
        else if (Is_Valid_Number(text)) {
            const float value = string_to_float(text);
            if (std::isfinite(value))
                opacity = std::clamp(value, 0.0f, 100.0f);
        }
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Actor opacity"), UTF8_("Opacity at this waypoint from 0 to 100 percent. Leave empty to keep the actor's current opacity."), mp_camera_actor_opacity);

    // init
    Editor_Init();
}

void Path::Editor_Deactivate(void)
{
    Sprite::Editor_Deactivate();

    // Clear pointers for debugging sanetity
    mp_x1_box      = NULL;
    mp_x2_box      = NULL;
    mp_y1_box      = NULL;
    mp_y2_box      = NULL;
    mp_camera_pause = nullptr;
    mp_camera_ease_in = nullptr;
    mp_camera_ease_out = nullptr;
    mp_camera_speed_percent = nullptr;
    mp_camera_caption = nullptr;
    mp_camera_cue = nullptr;
    mp_camera_sound = nullptr;
    mp_camera_sound_percent = nullptr;
    mp_camera_actor = nullptr;
    mp_camera_actor_follows = nullptr;
    mp_camera_actor_group = nullptr;
    mp_camera_actor_path = nullptr;
    mp_camera_actor_rotation = nullptr;
    mp_camera_actor_scale = nullptr;
    mp_camera_actor_opacity = nullptr;
    mp_previous_waypoint = nullptr;
    mp_next_waypoint = nullptr;
    mp_segment_box = NULL;
}

void Path::Editor_State_Update(void)
{
    // selected segment
    mp_segment_box->resetList();

    for (unsigned int count = 0; count < m_segments.size(); count++) {
        mp_segment_box->addItem(new CEGUI::ListboxTextItem(int_to_string(count)));
    }

    mp_segment_box->setText(int_to_string(m_editor_selected_segment));
    mp_previous_waypoint->setEnabled(m_editor_selected_segment > 0);
    mp_next_waypoint->setEnabled(m_editor_selected_segment + 1 < m_segments.size());

    // Refresh the coordinates without treating selection as a geometry edit.
    const auto refresh_coordinate = [](CEGUI::Editbox* field, float value) {
        const bool muted = field->isMuted();
        field->setMutedState(true);
        field->setText(float_to_string(value, 6, false));
        field->setMutedState(muted);
    };
    const auto& segment = m_segments[m_editor_selected_segment];
    refresh_coordinate(mp_x1_box, segment.m_x1);
    refresh_coordinate(mp_y1_box, segment.m_y1);
    refresh_coordinate(mp_x2_box, segment.m_x2);
    refresh_coordinate(mp_y2_box, segment.m_y2);

    mp_camera_pause->setCurrentValue(m_segments[m_editor_selected_segment].m_camera_pause_seconds);
    mp_camera_speed_percent->setCurrentValue(m_segments[m_editor_selected_segment].m_camera_speed_percent);
    mp_camera_ease_in->setSelected(m_segments[m_editor_selected_segment].m_camera_ease_in);
    mp_camera_ease_out->setSelected(m_segments[m_editor_selected_segment].m_camera_ease_out);
    mp_camera_caption->setText(reinterpret_cast<const CEGUI::utf8*>(
        m_segments[m_editor_selected_segment].m_camera_caption.c_str()));
    mp_camera_cue->setText(reinterpret_cast<const CEGUI::utf8*>(
        m_segments[m_editor_selected_segment].m_camera_cue.c_str()));
    mp_camera_sound->setText(reinterpret_cast<const CEGUI::utf8*>(
        m_segments[m_editor_selected_segment].m_camera_sound.c_str()));
    mp_camera_sound_percent->setCurrentValue(m_segments[m_editor_selected_segment].m_camera_sound_percent);
    mp_camera_actor->setCurrentValue(m_segments[m_editor_selected_segment].m_camera_actor_uid);
    mp_camera_actor_follows->setSelected(m_segments[m_editor_selected_segment].m_camera_actor_follows);
    mp_camera_actor_group->setSelected(m_segments[m_editor_selected_segment].m_camera_actor_group);
    mp_camera_actor_path->setText(reinterpret_cast<const CEGUI::utf8*>(
        m_segments[m_editor_selected_segment].m_camera_actor_path.c_str()));
    const auto rotation = m_segments[m_editor_selected_segment].m_camera_actor_rotation;
    mp_camera_actor_rotation->setText(rotation ? float_to_string(*rotation, 6, false) : "");
    const auto scale = m_segments[m_editor_selected_segment].m_camera_actor_scale;
    mp_camera_actor_scale->setText(scale ? float_to_string(*scale, 6, false) : "");
    const auto opacity = m_segments[m_editor_selected_segment].m_camera_actor_opacity;
    mp_camera_actor_opacity->setText(opacity ? float_to_string(*opacity, 6, false) : "");

    // do not allow to change the start point position
    if (m_editor_selected_segment == 0) {
        mp_x1_box->setEnabled(false);
        mp_y1_box->setEnabled(false);
    }
    else {
        mp_x1_box->setEnabled(true);
        mp_y1_box->setEnabled(true);
    }
}

bool Path::Editor_Commit_Identifier(const CEGUI::EventArgs& event)
{
    const auto& args = static_cast<const CEGUI::WindowEventArgs&>(event);
    auto* field = static_cast<CEGUI::Editbox*>(args.window);
    const std::string identifier = field->getText().c_str();
    if (identifier == m_identifier)
        return true;

    const auto used_by_another_path = [this](const std::string& name) {
        return std::any_of(m_sprite_manager->objects.begin(), m_sprite_manager->objects.end(),
            [this, &name](const Sprite* sprite) {
                const auto* path = dynamic_cast<const Path*>(sprite);
                return path && path != this && !path->m_auto_destroy && path->m_identifier == name;
            });
    };
    if (!identifier.empty() && used_by_another_path(identifier)) {
        field->setText(reinterpret_cast<const CEGUI::utf8*>(m_identifier.c_str()));
        return true;
    }

    if (!identifier.empty() && !m_identifier.empty() && !used_by_another_path(m_identifier)) {
        for (auto* state : m_linked_path_states)
            state->m_path_identifier = identifier;

        const auto* level = m_sprite_manager->Get_Owning_Level();
        const std::string level_name = level ? level->Get_Level_Name() : std::string();
        for (auto* object : m_sprite_manager->objects) {
            if (object->m_auto_destroy)
                continue;
            if (auto* trigger = dynamic_cast<CameraPathTrigger*>(object))
                trigger->Update_Path_Reference(m_identifier, identifier);
            // Ghost routes may still be waiting for their first movement update.
            if (auto* enemy = dynamic_cast<Enemy*>(object))
                enemy->Update_Ghost_Path_Reference(m_identifier, identifier);
            if (auto* exit = dynamic_cast<LevelExit*>(object); exit && level)
                exit->Update_Local_Path_Reference(level_name, m_identifier, identifier);
            if (auto* path = dynamic_cast<Path*>(object)) {
                for (auto& segment : path->m_segments) {
                    if (segment.m_camera_actor_path == m_identifier)
                        segment.m_camera_actor_path = identifier;
                    for (auto& track : segment.m_camera_actor_tracks) {
                        if (track.path == m_identifier)
                            track.path = identifier;
                    }
                }
            }
        }
    }

    Set_Identifier(identifier);
    return true;
}

bool Path::Editor_Show_Line_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    if (item->getText() == "show")
        Set_Show_Line(true);
    else
        Set_Show_Line(false);

    return true;
}

bool Path::Editor_Move_Type_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();
    std::string str_text = item->getText().c_str();

    if (str_text.compare("mirror") == 0) {
        Set_Rewind(false);
    }
    else {
        Set_Rewind(true);
    }

    return true;
}

bool Path::Select_Editor_Segment(unsigned int segment)
{
    if (segment >= m_segments.size())
        return false;
    m_editor_selected_segment = segment;
    return true;
}

bool Path::Editor_Selected_Segment_Select(const CEGUI::EventArgs& event)
{
    const auto& window_event = static_cast<const CEGUI::WindowEventArgs&>(event);
    const auto* item = static_cast<CEGUI::Combobox*>(window_event.window)->getSelectedItem();
    if (!item || !Select_Editor_Segment(string_to_uint(item->getText().c_str())))
        return false;
    Editor_State_Update();
    return true;
}

bool Path::Editor_Button_Add_Segment_Clicked(const CEGUI::EventArgs& event)
{
    const auto old_count = m_segments.size();
    if (m_editor_selected_segment >= old_count)
        return true;

    const auto inserted = m_editor_selected_segment + 1;
    PathSegment new_segment = m_segments[m_editor_selected_segment];
    new_segment.m_camera_pause_seconds = 0.0f;
    new_segment.m_camera_ease_in = false;
    new_segment.m_camera_ease_out = false;
    new_segment.m_camera_speed_percent = 100;
    new_segment.m_camera_caption.clear();
    new_segment.m_camera_cue.clear();
    new_segment.m_camera_sound.clear();
    new_segment.m_camera_sound_percent = 100;
    new_segment.m_camera_actor_uid = -1;
    new_segment.m_camera_actor_follows = false;
    new_segment.m_camera_actor_group = false;
    new_segment.m_camera_actor_path.clear();
    new_segment.m_camera_actor_tracks.clear();
    new_segment.m_camera_actor_rotation.reset();
    new_segment.m_camera_actor_scale.reset();
    new_segment.m_camera_actor_opacity.reset();
    new_segment.Set_Pos(new_segment.m_x2, new_segment.m_y2, new_segment.m_x2 + 20, new_segment.m_y2 - 20);
    m_segments.insert(m_segments.begin() + inserted, new_segment);

    // Followers on existing segments retain their distance and direction.
    for (auto* state : m_linked_path_states) {
        if (state->m_current_segment >= inserted && state->m_current_segment < old_count)
            ++state->m_current_segment;
    }

    m_editor_selected_segment = inserted;
    Editor_State_Update();

    return true;
}

bool Path::Editor_Button_Delete_Segment_Clicked(const CEGUI::EventArgs& event)
{
    // Always keep one segment and leave the nearest surviving segment selected.
    const auto deleted = m_editor_selected_segment;
    if (m_segments.size() <= 1 || deleted >= m_segments.size())
        return true;

    m_segments.erase(m_segments.begin() + deleted);
    m_editor_selected_segment = deleted > 0 ? deleted - 1 : 0;

    for (auto* state : m_linked_path_states) {
        if (state->m_current_segment == deleted) {
            state->Move_From_Segment(m_editor_selected_segment);
        }
        else if (state->m_current_segment > deleted) {
            // The same segment moved one index earlier. Keep its progress.
            --state->m_current_segment;
        }
    }

    Editor_State_Update();

    return true;
}

bool Path::Editor_Pos_X1_Text_Changed(const CEGUI::EventArgs& event)
{
    return Editor_Set_Segment_Coordinate(event, &PathSegment::Set_Pos_Start_X);
}

bool Path::Editor_Pos_Y1_Text_Changed(const CEGUI::EventArgs& event)
{
    return Editor_Set_Segment_Coordinate(event, &PathSegment::Set_Pos_Start_Y);
}

bool Path::Editor_Pos_X2_Text_Changed(const CEGUI::EventArgs& event)
{
    return Editor_Set_Segment_Coordinate(event, &PathSegment::Set_Pos_End_X);
}

bool Path::Editor_Pos_Y2_Text_Changed(const CEGUI::EventArgs& event)
{
    return Editor_Set_Segment_Coordinate(event, &PathSegment::Set_Pos_End_Y);
}

bool Path::Editor_Set_Segment_Coordinate(const CEGUI::EventArgs& event, void (PathSegment::*setter)(float))
{
    if (m_editor_selected_segment >= m_segments.size())
        return false;

    const auto& window_event = static_cast<const CEGUI::WindowEventArgs&>(event);
    const auto* field = static_cast<CEGUI::Editbox*>(window_event.window);
    auto& segment = m_segments[m_editor_selected_segment];
    const float previous_distance = segment.m_distance;
    (segment.*setter)(string_to_float(field->getText().c_str()));

    for (auto* state : m_linked_path_states) {
        if (state->m_current_segment != m_editor_selected_segment)
            continue;

        // Preserve the fraction travelled along the edited segment.
        const float progress = previous_distance > 0.0f && std::isfinite(state->m_current_segment_pos)
            ? std::clamp(state->m_current_segment_pos / previous_distance, 0.0f, 1.0f)
            : (state->m_forward ? 0.0f : 1.0f);
        state->m_current_segment_pos = progress * segment.m_distance;
        state->m_pos_x = segment.m_x1 + segment.m_ux * state->m_current_segment_pos;
        state->m_pos_y = segment.m_y1 + segment.m_uy * state->m_current_segment_pos;
    }

    return true;
}

GLPoint Path::Position_At_Progress(float progress) const
{
    if (m_segments.empty())
        return GLPoint(0.0f, 0.0f);
    if (progress <= 0.0f)
        return GLPoint(m_segments.front().m_x1, m_segments.front().m_y1);
    if (progress < 1.0f) {
        const float total = std::accumulate(m_segments.begin(), m_segments.end(), 0.0f,
            [](float distance, const PathSegment& segment) { return distance + segment.m_distance; });
        float distance = total * progress;
        for (const auto& segment : m_segments) {
            if (distance < segment.m_distance)
                return GLPoint(segment.m_x1 + segment.m_ux * distance, segment.m_y1 + segment.m_uy * distance);
            distance -= segment.m_distance;
        }
    }
    return GLPoint(m_segments.back().m_x2, m_segments.back().m_y2);
}

void Path::Add_Segment(PathSegment segment)
{
    m_segments.push_back(segment);
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

std::vector<Sprite*> Create_Paths_From_XML(XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // if V.1.9 and lower : move y coordinate bottom to 0
    attributes.Upgrade_Level_Y_Property(engine_version);

    result.push_back(new Path(attributes, p_sprite_manager));
    return result;
}

const bool registered_path = Register_Level_Object("path", "", Create_Paths_From_XML);

} // namespace
} // namespace TSC
