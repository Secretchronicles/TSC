/***************************************************************************
 * camera.cpp  -  class for handling screen camera movement
 *
 * Copyright © 2006 - 2011 Florian Richter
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

#include "../core/camera.hpp"
#include "../core/game_core.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../level/level_player.hpp"
#include "../core/framerate.hpp"
#include "../input/mouse.hpp"
#include "../overworld/world_manager.hpp"
#include "../level/level.hpp"
#include "../objects/path.hpp"
#include "../overworld/overworld.hpp"
#include "../core/main.hpp"
#include "../audio/audio.hpp"
#include "../gui/menu.hpp"
#include "../gui/hud.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <utility>

namespace TSC {

/* *** *** *** *** *** *** *** Camera *** *** *** *** *** *** *** *** *** *** */

const GLRect Camera::m_default_limits = GLRect(0, 0, 20000, -4000);

Camera::Camera(SpriteManager* sprite_manager)
{
    m_sprite_manager = sprite_manager;
    m_x = 0.0f;
    m_y = -game_res_h;

    m_x_offset = 0.0f;
    m_hor_offset_speed = 0.3f;
    m_ver_offset_speed = 0.2f;

    m_fixed_hor_vel = 0.0f;

    // default camera limit
    Reset_Limits();
}

Camera::~Camera(void)
{

}

void Camera::Set_Sprite_Manager(SpriteManager* sprite_manager)
{
    if (m_sprite_manager != sprite_manager) {
        Stop_Editor_Path_Preview();
        Clear_Path_Playback();
    }
    m_sprite_manager = sprite_manager;
}

void Camera::Set_Pos(float x, float y)
{
    // level mode
    if (Game_Mode == MODE_LEVEL || Game_Mode == MODE_OVERWORLD) {
        if (!editor_enabled) {
            // camera offset
            x += m_x_offset;

            // camera limits
            Update_Limit(x, y);
        }
    }

    m_x = x;
    m_y = y;

    Update_Position();
}

void Camera::Set_Pos_X(float x)
{
    // level mode
    if (Game_Mode == MODE_LEVEL || Game_Mode == MODE_OVERWORLD) {
        if (!editor_enabled) {
            // camera offset
            x += m_x_offset;

            // camera limits
            Update_Limit_X(x);
        }
    }

    m_x = x;

    Update_Position();
}

void Camera::Set_Pos_Y(float y)
{
    // level mode
    if (Game_Mode == MODE_LEVEL || Game_Mode == MODE_OVERWORLD) {
        if (!editor_enabled) {
            // camera limits
            Update_Limit_Y(y);
        }
    }

    m_y = y;

    Update_Position();
}

void Camera::Reset_Pos(void)
{
    m_x = m_limit_rect.m_x;
    m_y = m_limit_rect.m_y - static_cast<float>(game_res_h);

    m_x_offset = 0.0f;

    Update_Position();
}

void Camera::Move(const float move_x, const float move_y)
{
    if ((Game_Mode == MODE_LEVEL || Game_Mode == MODE_OVERWORLD) && !editor_enabled) {
        Set_Pos(m_x + move_x - m_x_offset, m_y + move_y);
    }
    else {
        Set_Pos(m_x + move_x, m_y + move_y);
    }
}

bool Camera::Move_to_Position_Gradually(const float pos_x, const float pos_y, const unsigned int frames /* = 200 */)
{
    if (!m_sprite_manager)
        return false;

    for (float i = 0.0f; i < frames; i += pFramerate->m_speed_factor) {
        if (Step_to_Position_Gradually(pos_x, pos_y) == 0) {
            return false;
        }

        // keep particles on screen
        for (SpriteList::iterator itr = m_sprite_manager->objects.begin(); itr != m_sprite_manager->objects.end(); ++itr) {
            Sprite* obj = (*itr);

            if (auto* emitter = dynamic_cast<ParticleEmitter*>(obj)) {
                emitter->Update_Position();
            }
        }

        // update audio
        pAudio->Update();
        // draw
        Draw_Game();

        pVideo->Render();
        pFramerate->Update();
    }

    return true;
}

bool Camera::Step_to_Position_Gradually(const float pos_x, const float pos_y)
{
    // limit to nearest possible position
    float pos_x_final = pos_x + m_x_offset;
    float pos_y_final = pos_y;
    Update_Limit(pos_x_final, pos_y_final);

    // check distance to new position
    float distance_x = pos_x_final - m_x;
    float distance_y = pos_y_final - m_y;
    // velocity
    float vel_x = (distance_x * 0.04f) * pFramerate->m_speed_factor;
    float vel_y = (distance_y * 0.04f) * pFramerate->m_speed_factor;
    // true if reached position
    bool reached_x = false;
    bool reached_y = false;

    if (distance_x > 2.0f) {
        if (vel_x < 2.0f) {
            vel_x = 2.0f;
        }
    }
    else if (distance_x < -2.0f) {
        if (vel_x > -2.0f) {
            vel_x = -2.0f;
        }
    }
    // reached destination position x
    else {
        reached_x = true;
    }

    if (distance_y > 2.0f) {
        if (vel_y < 2.0f) {
            vel_y = 2.0f;
        }
    }
    else if (distance_y < -2.0f) {
        if (vel_y > -2.0f) {
            vel_y = -2.0f;
        }
    }
    // reached destination position y
    else {
        reached_y = true;
    }

    // reached position
    if (reached_x && reached_y) {
        return false;
    }
    // move
    else {
        Move(vel_x, vel_y);
    }

    // position not reached
    return true;
}

Sprite* Camera::Get_Scene_Player() const
{
    return m_sprite_manager ? m_sprite_manager->Get_Scene_Player() : nullptr;
}

void Camera::Center(const ObjectDirection direction /* = DIR_ALL */)
{
    if (!Get_Scene_Player())
        return;

    // Center camera on a not changing player position
    if (direction == DIR_VERTICAL) {
        Set_Pos_X(Get_Center_Pos_X());
    }
    else if (direction == DIR_HORIZONTAL) {
        Set_Pos_Y(Get_Center_Pos_Y());
    }
    else if (direction == DIR_ALL) {
        Set_Pos(Get_Center_Pos_X(), Get_Center_Pos_Y());
    }
}

float Camera::Get_Center_Pos_X(void) const
{
    const auto* player = Get_Scene_Player();
    return player ? player->m_col_rect.m_x + 5.0f - (game_res_w * 0.5f) : m_x;
}

float Camera::Get_Center_Pos_Y(void) const
{
    const float ground_fraction = Game_Mode == MODE_LEVEL ? 0.70f : 0.50f;
    const auto* player = Get_Scene_Player();
    return player ? player->m_col_rect.m_y + player->m_col_rect.m_h - 5.0f - game_res_h * ground_fraction : m_y;
}

GLRect Camera::Get_Rect(void) const
{
    return GLRect(m_x, m_y, static_cast<float>(game_res_w), static_cast<float>(game_res_h));
}

float Camera::Get_View_Zoom() const
{
    const bool paused_level = Game_Mode == MODE_MENU && pLevel_Manager &&
                              pLevel_Manager->m_camera == this;
    if (Game_Mode != MODE_LEVEL && !paused_level)
        return 1.0f;
    if (editor_enabled)
        return m_editor_zoom;
    const auto* level = m_sprite_manager ? m_sprite_manager->Get_Owning_Level() : nullptr;
    if (!level)
        return 1.0f;

    const float minimum = std::min(1.0f, std::max(
        game_res_w / std::max(1.0f, m_limit_rect.m_w),
        game_res_h / std::max(1.0f, -m_limit_rect.m_h)));
    return std::max(level->Get_Camera_Zoom(), minimum);
}

GLRect Camera::Get_View_Rect() const
{
    const float zoom = Get_View_Zoom();
    if (zoom == 1.0f && !m_split_focus)
        return Get_Rect();

    const float width = game_res_w / zoom;
    const float height = game_res_h / zoom;
    if (editor_enabled)
        return GLRect(m_x + (game_res_w - width) * 0.5f,
                      m_y + (game_res_h - height) * 0.5f, width, height);

    const float left = m_limit_rect.m_x;
    const float bottom = m_limit_rect.m_y;
    const float top = bottom + m_limit_rect.m_h;
    const float view_x = m_split_focus
        ? std::clamp(*m_split_focus - width * 0.25f, left,
                     std::max(left, left + m_limit_rect.m_w - width * 0.5f)) - width * 0.25f
        : std::clamp(m_x + (game_res_w - width) * 0.5f, left,
                     std::max(left, left + m_limit_rect.m_w - width));
    return GLRect(view_x,
        std::clamp(m_y + (game_res_h - height) * 0.5f, top,
                   std::max(top, bottom - height)),
        width, height);
}

GLPoint Camera::Screen_To_World(float x, float y) const
{
    const auto view = Get_View_Rect();
    const float zoom = Get_View_Zoom();
    return GLPoint(view.m_x + x / zoom, view.m_y + y / zoom);
}

void Camera::Zoom_Editor(float wheel_delta, float screen_x, float screen_y)
{
    if (Game_Mode != MODE_LEVEL || !editor_enabled || !std::isfinite(wheel_delta))
        return;

    const auto before = Screen_To_World(screen_x, screen_y);
    m_editor_zoom = std::clamp(m_editor_zoom * std::pow(1.25f, wheel_delta), 0.25f, 4.0f);
    const auto after = Screen_To_World(screen_x, screen_y);
    Set_Pos(m_x + before.m_x - after.m_x, m_y + before.m_y - after.m_y);
}

void Camera::Set_Limits(const GLRect& rect)
{
    m_limit_rect = rect;

    // minimal size
    if (m_limit_rect.m_w < m_limit_rect.m_x + game_res_w) {
        m_limit_rect.m_w = m_limit_rect.m_x + game_res_w;
    }
    if (m_limit_rect.m_h > m_limit_rect.m_y - game_res_h) {
        m_limit_rect.m_h = m_limit_rect.m_y - game_res_h;
    }
}

void Camera::Update_Limit_X(float& x) const
{
    // left
    if (x < m_limit_rect.m_x) {
        x = m_limit_rect.m_x;
    }
    // right
    else if (x + game_res_w > m_limit_rect.m_x + m_limit_rect.m_w) {
        x = m_limit_rect.m_x + m_limit_rect.m_w - game_res_w;
    }
}

void Camera::Update_Limit_Y(float& y) const
{
    // down
    if (y > m_limit_rect.m_y - game_res_h) {
        y = m_limit_rect.m_y - game_res_h;
    }
    // up
    else if (y < m_limit_rect.m_y + m_limit_rect.m_h) {
        y = m_limit_rect.m_y + m_limit_rect.m_h;
    }
}

bool Camera::Play_Path(const std::string& identifier, float speed, float hold_ticks,
                       std::function<void()> completed, std::function<void(unsigned int, const std::string&)> waypoint,
                       unsigned int start_segment, const Sprite* owner, const CameraPathPlayback* restore,
                       float elapsed_ticks)
{
    if (m_path || !m_sprite_manager || !std::isfinite(speed) || speed <= 0.0f ||
        !std::isfinite(hold_ticks) || hold_ticks < 0.0f)
        return false;

    auto path = std::make_unique<PathState>(m_sprite_manager);
    path->Set_Path_Identifier(identifier);
    if (restore)
        start_segment = restore->segment;
    if (!path->m_path || start_segment >= path->m_path->m_segments.size())
        return false;

    path->Move_From_Segment(start_segment);
    m_path = std::move(path);
    ++m_path_generation;
    m_path_owner_id = owner ? owner->Get_Collision_Id() : 0;
    m_path_speed = speed;
    m_path_elapsed_ticks = elapsed_ticks;
    m_path_hold_ticks = hold_ticks;
    m_path_segment_hold_ticks = 0.0f;
    m_path_at_end = false;
    m_path_completed = std::move(completed);
    m_path_waypoint = std::move(waypoint);
    m_x_offset = 0.0f;
    if (restore) {
        const auto& segments = m_path->m_path->m_segments;
        const auto& segment = segments[start_segment];
        m_path->m_current_segment_pos = std::clamp(restore->distance, 0.0f, segment.m_distance);
        m_path->m_pos_x = segment.m_x1 + segment.m_ux * m_path->m_current_segment_pos;
        m_path->m_pos_y = segment.m_y1 + segment.m_uy * m_path->m_current_segment_pos;
        // The cursor advances to the next segment before a waypoint hold starts.
        const auto* waypoint = restore->at_end ? &segments.back()
            : start_segment > 0 ? &segments[start_segment - 1] : nullptr;
        const float waypoint_hold_ticks = waypoint ? waypoint->m_camera_pause_seconds * speedfactor_fps : 0.0f;
        m_path_segment_hold_ticks = std::min(restore->segment_hold_ticks, waypoint_hold_ticks);
        m_path_hold_ticks = std::min(restore->end_hold_ticks, hold_ticks);
        m_path_at_end = restore->at_end;
        Set_Pos(restore->x, restore->y);
    }
    else {
        const auto& origin = m_path->m_path->m_col_rect;
        Set_Pos(origin.m_x + m_path->m_pos_x - game_res_w * 0.5f,
                origin.m_y + m_path->m_pos_y - game_res_h * 0.5f);
    }
    return true;
}

void Camera::Clear_Path_Playback()
{
    m_path.reset();
    m_path_owner_id = 0;
    m_path_elapsed_ticks = 0.0f;
    m_path_completed = {};
    m_path_waypoint = {};
}

bool Camera::Stop_Path(const Sprite& owner)
{
    if (!m_path || m_path_owner_id != owner.Get_Collision_Id())
        return false;
    Clear_Path_Playback();
    return true;
}

bool Camera::Has_Playable_Path() const
{
    return m_path && m_path->m_path && !m_path->m_path->m_auto_destroy &&
        m_path->m_current_segment < m_path->m_path->m_segments.size();
}

std::optional<CameraPathPlayback> Camera::Get_Path_Playback(const Sprite& owner) const
{
    if (!Has_Playable_Path() || m_path_owner_id != owner.Get_Collision_Id())
        return std::nullopt;

    return CameraPathPlayback{m_path->m_current_segment, m_path->m_current_segment_pos,
        m_path_segment_hold_ticks, m_path_hold_ticks, m_x, m_y, m_path_at_end};
}

bool Camera::Toggle_Editor_Path_Preview(const std::string& path, float speed, float hold_ticks,
                                        unsigned int start_segment, bool preview_actors, float delay_ticks, bool preview_sound)
{
    if (m_editor_preview_origin) {
        Stop_Editor_Path_Preview();
        return true;
    }
    if (Game_Mode != MODE_LEVEL || !editor_enabled)
        return false;

    const GLPoint origin(m_x, m_y);
    const float offset = m_x_offset;
    if (!Play_Path(path, speed, hold_ticks, {}, {}, start_segment))
        return false;

    if (gp_hud)
        gp_hud->Clear_Editor_Cinematic_Caption();
    if (pAudio)
        pAudio->Stop_Sounds(RID_CINEMATIC_PREVIEW);
    m_editor_preview_origin = origin;
    m_editor_preview_offset = offset;
    m_preview_actors = preview_actors;
    m_preview_sound = preview_sound;
    m_editor_preview_delay = delay_ticks;
    if (m_editor_preview_delay > 0.0f)
        Set_Pos(origin.m_x, origin.m_y);
    return true;
}

bool Camera::Is_Previewing_Actor(const Sprite& actor) const
{
    if (!m_editor_preview_origin || actor.m_sprite_manager != m_sprite_manager)
        return false;

    const auto id = actor.Get_Collision_Id();
    return std::any_of(m_preview_actor_poses.begin(), m_preview_actor_poses.end(),
        [id](const PreviewActorPose& pose) { return pose.actor_id == id; });
}

void Camera::Stop_Editor_Path_Preview()
{
    if (gp_hud)
        gp_hud->Clear_Editor_Cinematic_Caption();
    if (pAudio)
        pAudio->Stop_Sounds(RID_CINEMATIC_PREVIEW);
    Restore_Editor_Path_Preview();
}

void Camera::Restore_Editor_Path_Preview()
{
    if (!m_editor_preview_origin)
        return;

    for (const auto& pose : m_preview_actor_poses) {
        auto* actor = pose.uid == 0 ? m_sprite_manager->Get_Scene_Player() : m_sprite_manager->Get_by_UID(pose.uid);
        if (!actor || actor->Get_Collision_Id() != pose.actor_id || actor->m_auto_destroy)
            continue;
        actor->Set_Rotation_Z(pose.rotation);
        actor->Set_Scale_X(pose.scale_x);
        actor->Set_Scale_Y(pose.scale_y);
        actor->Set_Runtime_Pos(pose.position.m_x, pose.position.m_y, false);
        actor->m_color.alpha = pose.alpha;
    }
    m_preview_actor_poses.clear();
    m_preview_actors = false;
    m_preview_sound = false;
    m_editor_preview_delay = 0.0f;
    Clear_Path_Playback();
    m_x = m_editor_preview_origin->m_x;
    m_y = m_editor_preview_origin->m_y;
    m_x_offset = m_editor_preview_offset;
    m_editor_preview_origin.reset();
    Update_Position();
}

void Camera::Update(void)
{
    // A trigger can spend part of this update waiting for its start delay.
    const float elapsed_ticks = std::exchange(m_path_elapsed_ticks, 0.0f);
    if (m_editor_preview_origin && (!editor_enabled || Game_Mode != MODE_LEVEL))
        Stop_Editor_Path_Preview();

    // level
    if (Game_Mode == MODE_LEVEL) {
        // In the editor only an explicit preview advances the camera path.
        const bool preview = m_editor_preview_origin.has_value();
        if (!editor_enabled || preview) {
            auto* player = dynamic_cast<LevelPlayer*>(Get_Scene_Player());
            if (Has_Playable_Path() && (preview || (player && player->m_alex_type != ALEX_DEAD))) {
                // Spend only the remaining hold time before continuing this update.
                float ticks = std::max(0.0f, pFramerate->m_speed_factor - elapsed_ticks);
                if (preview && m_editor_preview_delay > 0.0f) {
                    const float elapsed = std::min(ticks, m_editor_preview_delay);
                    m_editor_preview_delay -= elapsed;
                    ticks -= elapsed;
                    if (m_editor_preview_delay > 0.0f)
                        return;
                    const auto& origin = m_path->m_path->m_col_rect;
                    Set_Pos(origin.m_x + m_path->m_pos_x - game_res_w * 0.5f,
                            origin.m_y + m_path->m_pos_y - game_res_h * 0.5f);
                }
                while (ticks > 0.0f) {
                    if (m_path_segment_hold_ticks > 0.0f) {
                        const float held = std::min(ticks, m_path_segment_hold_ticks);
                        m_path_segment_hold_ticks -= held;
                        ticks -= held;
                        if (ticks <= 0.0f)
                            break;
                    }
                    if (m_path_at_end) {
                        m_path_hold_ticks = std::max(0.0f, m_path_hold_ticks - ticks);
                        break;
                    }

                    const auto& origin = m_path->m_path->m_col_rect;
                    float waypoint_pause;
                    float unused_distance;
                    std::vector<unsigned int> waypoints;
                    m_path_at_end = !m_path->Path_Move(m_path_speed * ticks,
                        &waypoint_pause, &waypoints, &unused_distance);
                    ticks = std::min(ticks, unused_distance / m_path_speed);
                    m_path_segment_hold_ticks = waypoint_pause * speedfactor_fps;
                    const auto generation = m_path_generation;
                    const auto* path = m_path.get();
                    const auto* route = path->m_path;
                    bool in_segment = false;
                    float progress = 0.0f;
                    float x = path->m_pos_x;
                    float y = path->m_pos_y;
                    if (!m_path_at_end && path->m_current_segment < route->m_segments.size()) {
                        const auto& segment = route->m_segments[path->m_current_segment];
                        // Leave authored endpoints and waypoint holds intact.
                        if (path->m_current_segment_pos > 0.0f &&
                            path->m_current_segment_pos < segment.m_distance) {
                            in_segment = true;
                            progress = path->m_current_segment_pos / segment.m_distance;
                            if (segment.m_camera_ease_in || segment.m_camera_ease_out) {
                                if (segment.m_camera_ease_in && segment.m_camera_ease_out)
                                    progress = progress * progress * (3.0f - 2.0f * progress);
                                else if (segment.m_camera_ease_in)
                                    progress *= progress;
                                else
                                    progress *= 2.0f - progress;
                                x = segment.m_x1 + (segment.m_x2 - segment.m_x1) * progress;
                                y = segment.m_y1 + (segment.m_y2 - segment.m_y1) * progress;
                            }
                        }
                    }
                    const auto place_camera = [&](float x, float y) {
                        Set_Pos(origin.m_x + x - game_res_w * 0.5f,
                                origin.m_y + y - game_res_h * 0.5f);
                    };
                    const auto place_actor = [&](int uid, const std::string& actor_path, bool move_group,
                                                 float progress, float x, float y,
                                                 std::optional<float> rotation, std::optional<float> scale,
                                                 std::optional<float> opacity) {
                        if (uid < 0)
                            return;
                        auto* actor = uid == 0 ? m_sprite_manager->Get_Scene_Player()
                                              : m_sprite_manager->Get_by_UID(uid);
                        if (!actor || actor == route || actor->m_auto_destroy)
                            return;

                        GLPoint position(origin.m_x + x, origin.m_y + y);
                        if (!actor_path.empty()) {
                            const auto* actor_route = path->Get_Path_Object(actor_path);
                            if (!actor_route || actor_route == actor || actor_route->m_segments.empty())
                                return;
                            position = actor_route->Position_At_Progress(progress);
                            position.m_x += actor_route->m_col_rect.m_x;
                            position.m_y += actor_route->m_col_rect.m_y;
                        }

                        const auto move_actor = [this, preview](Sprite* sprite, float x, float y) {
                            if (preview) {
                                const auto actor_id = sprite->Get_Collision_Id();
                                const auto existing = std::find_if(m_preview_actor_poses.begin(), m_preview_actor_poses.end(),
                                    [actor_id](const PreviewActorPose& pose) { return pose.actor_id == actor_id; });
                                if (existing == m_preview_actor_poses.end()) {
                                    const int uid = sprite == m_sprite_manager->Get_Scene_Player() ? 0 : sprite->m_uid;
                                    m_preview_actor_poses.push_back({actor_id, uid, GLPoint(sprite->m_pos_x, sprite->m_pos_y),
                                        sprite->m_rotation, sprite->m_scale_x, sprite->m_scale_y, sprite->m_color.alpha});
                                }
                            }
                            else {
                                if (auto* moving = dynamic_cast<MovingSprite*>(sprite))
                                    moving->Reset_On_Ground();
                                sprite->m_has_cinematic_pose = true;
                            }
                            sprite->Set_Runtime_Pos(x, y, !preview);
                        };
                        if (move_group && actor->m_editor_group > 0) {
                            const GLPoint displacement(position.m_x - actor->m_pos_x,
                                                       position.m_y - actor->m_pos_y);
                            for (auto* member : m_sprite_manager->objects) {
                                // Keep group motion from moving the path itself.
                                if (member == actor || member->m_auto_destroy ||
                                    member->m_editor_group != actor->m_editor_group || dynamic_cast<Path*>(member))
                                    continue;
                                move_actor(member, member->m_pos_x + displacement.m_x,
                                                   member->m_pos_y + displacement.m_y);
                            }
                        }
                        move_actor(actor, position.m_x, position.m_y);
                        if (rotation)
                            actor->Set_Rotation_Z(*rotation);
                        if (scale)
                            actor->Set_Scale(*scale);
                        if (opacity)
                            actor->m_color.alpha = static_cast<std::uint8_t>(std::lround(*opacity * 255.0f / 100.0f));
                    };

                    const auto place_additional_actors = [&](const PathSegment& segment, float progress, float x, float y, bool reached_waypoint) {
                        if (segment.m_camera_actor_tracks.empty())
                            return;
                        std::unordered_set<int> actors;
                        actors.insert(segment.m_camera_actor_uid);
                        for (const auto& track : segment.m_camera_actor_tracks) {
                            if (track.uid >= 0 && actors.insert(track.uid).second && (track.follows || reached_waypoint))
                                place_actor(track.uid, track.path, false, progress, x, y, {}, {}, {});
                        }
                    };
                    const bool move_actors = !preview || m_preview_actors;
                    if (!waypoints.empty()) {
                        const auto notify = preview ? decltype(m_path_waypoint){} : m_path_waypoint;
                        for (const auto waypoint : waypoints) {
                            std::string cue;
                            if (waypoint <= route->m_segments.size()) {
                                const auto& segment = route->m_segments[waypoint - 1];
                                if (notify)
                                    cue = segment.m_camera_cue;
                                // Let each waypoint callback observe its own camera position.
                                if (notify)
                                    place_camera(segment.m_x2, segment.m_y2);
                                if (move_actors) {
                                    place_actor(segment.m_camera_actor_uid, segment.m_camera_actor_path,
                                                segment.m_camera_actor_group, 1.0f, segment.m_x2, segment.m_y2,
                                                segment.m_camera_actor_rotation, segment.m_camera_actor_scale,
                                                segment.m_camera_actor_opacity);
                                    place_additional_actors(segment, 1.0f, segment.m_x2, segment.m_y2, true);
                                }
                                if (gp_hud && !segment.m_camera_caption.empty()) {
                                    if (preview)
                                        gp_hud->Set_Editor_Cinematic_Caption(segment.m_camera_caption);
                                    else
                                        gp_hud->Set_Text(segment.m_camera_caption);
                                }
                                if ((!preview || m_preview_sound) && pAudio && !segment.m_camera_sound.empty() &&
                                    segment.m_camera_sound_percent > 0) {
                                    auto filename = segment.m_camera_sound;
                                    Normalize_Relative_Game_Asset_Path(filename, GAME_SOUNDS_DIR);
                                    const auto sound = utf8_to_path(filename);
                                    if (!sound.has_root_path() &&
                                        std::find(sound.begin(), sound.end(), fs::path("..")) == sound.end()) {
                                        const int volume = (pAudio->m_sound_volume * segment.m_camera_sound_percent + 50) / 100;
                                        const int channel = preview ? RID_CINEMATIC_PREVIEW : -1;
                                        pAudio->Play_Sound(pResource_Manager->Get_Game_Sounds_Directory() / sound, channel, volume);
                                    }
                                }
                            }
                            if (notify)
                                notify(waypoint, cue);
                            // A callback can start a different shot using the same route.
                            if (m_path_generation != generation || !m_path || m_path->m_path != route)
                                return;
                            if (!Has_Playable_Path()) {
                                Clear_Path_Playback();
                                return;
                            }
                        }
                    }

                    place_camera(x, y);
                    if (move_actors && in_segment && path->m_current_segment < route->m_segments.size()) {
                        const auto& segment = route->m_segments[path->m_current_segment];
                        if (segment.m_camera_actor_follows) {
                            std::optional<float> rotation;
                            std::optional<float> scale;
                            std::optional<float> opacity;
                            if (path->m_current_segment > 0) {
                                const auto& previous = route->m_segments[path->m_current_segment - 1];
                                if (previous.m_camera_actor_uid == segment.m_camera_actor_uid) {
                                    if (previous.m_camera_actor_rotation && segment.m_camera_actor_rotation) {
                                        const float start = *previous.m_camera_actor_rotation;
                                        const float delta = std::remainder(*segment.m_camera_actor_rotation - start, 360.0f);
                                        rotation = start + delta * progress;
                                    }
                                    if (previous.m_camera_actor_scale && segment.m_camera_actor_scale) {
                                        const float start = *previous.m_camera_actor_scale;
                                        scale = start + (*segment.m_camera_actor_scale - start) * progress;
                                    }
                                    if (previous.m_camera_actor_opacity && segment.m_camera_actor_opacity) {
                                        const float start = *previous.m_camera_actor_opacity;
                                        opacity = start + (*segment.m_camera_actor_opacity - start) * progress;
                                    }
                                }
                            }
                            place_actor(segment.m_camera_actor_uid, segment.m_camera_actor_path,
                                        segment.m_camera_actor_group, progress, x, y, rotation, scale, opacity);
                        }
                        place_additional_actors(segment, progress, x, y, false);
                    }
                }

                if (m_path_at_end && m_path_segment_hold_ticks <= 0.0f && m_path_hold_ticks <= 0.0f) {
                    if (preview) {
                        // Allow the last caption to finish after the camera returns.
                        Restore_Editor_Path_Preview();
                        return;
                    }
                    auto completed = std::move(m_path_completed);
                    Clear_Path_Playback();
                    if (completed)
                        completed();
                }
                return;
            }
            if (preview) {
                Stop_Editor_Path_Preview();
                return;
            }
            Clear_Path_Playback();

            if (!player)
                return;
            const auto& player_rect = player->m_col_rect;
            const float feet = player_rect.m_y + player_rect.m_h;
            const float screen_feet = feet - m_y;
            const float distance = screen_feet -
                std::clamp(screen_feet, game_res_h * 0.25f, game_res_h * 0.78f);
            const float response = std::clamp(
                (0.08f + std::max(0.0f, m_ver_offset_speed)) *
                    pFramerate->m_speed_factor, 0.0f, 1.0f);
            float next_y = m_y + distance * response;

            // Fast motion can outpace the easing near the viewport edges.
            if (player_rect.m_h <= game_res_h) {
                next_y = std::clamp(next_y, feet - game_res_h, player_rect.m_y);
            }

            if (m_fixed_hor_vel) {
                // todo : remove hackiness
                m_x += m_fixed_hor_vel * pFramerate->m_speed_factor;
                // check limit
                Update_Limit_X(m_x);
                Set_Pos_Y(next_y);

                // scrolls to the right
                if (m_fixed_hor_vel > 0.0f) {
                    // out of camera on the left side
                    if (player->m_col_rect.m_x + player->m_col_rect.m_w < m_x) {
                        player->DownGrade_Player(true, true);
                    }
                }
                // scrolls to the left
                else {
                    // out of camera on the right side
                    if (player->m_col_rect.m_x - game_res_w > m_x) {
                        player->DownGrade_Player(true, true);
                    }
                }
            }
            else {
                // player is moving horizontal
                if (player->m_velx != 0 && m_hor_offset_speed > 0.0f) {
                    player->m_no_velx_counter = 0.0f;

                    if ((m_x_offset < 200.0f && player->m_velx > 0.0f) || (m_x_offset > -200.0f && player->m_velx < 0.0f)) {
                        m_x_offset += (player->m_velx * m_hor_offset_speed) * pFramerate->m_speed_factor;
                    }
                }
                // slowly remove offset
                else {
                    player->m_no_velx_counter += pFramerate->m_speed_factor;

                    if (player->m_no_velx_counter > 10.0f && (m_x_offset > 40.0f || m_x_offset < -40.0f)) {
                        m_x_offset += -(m_x_offset / 50) * pFramerate->m_speed_factor;
                    }
                }

                Set_Pos(Get_Center_Pos_X(), next_y);
            }
        }
    }
    // world
    else if (Game_Mode == MODE_OVERWORLD) {
        const auto* player = Get_Scene_Player();
        if (!player)
            return;

        // Left
        if (player->m_pos_x - m_x < game_res_w * 0.4f) {
            Set_Pos_X(player->m_pos_x - game_res_w * 0.4f);
        }
        // Right
        else if (player->m_pos_x - m_x > game_res_w * 0.6f) {
            Set_Pos_X(player->m_pos_x - game_res_w * 0.6f);
        }

        // Up
        if (player->m_pos_y - m_y < game_res_h * 0.4f) {
            Set_Pos_Y(player->m_pos_y - game_res_h * 0.4f);
        }
        // Down
        else if (player->m_pos_y - m_y > game_res_h * 0.6f) {
            Set_Pos_Y(player->m_pos_y - game_res_h * 0.6f);
        }
    }
}

void Camera::Update_Position(void) const
{
    if (pActive_Camera != this)
        return;

    // Reproject the last pointer sample when the camera moves, including
    // during a queued mouse-wheel event whose coordinates are already known.
    if (pMouseCursor)
        pMouseCursor->Refresh_Position_From_Last_Input();

    if (m_sprite_manager && (Game_Mode == MODE_LEVEL || Game_Mode == MODE_OVERWORLD || Game_Mode == MODE_MENU)) {
        if (auto* player = Get_Scene_Player())
            player->Update_Valid_Draw();
        m_sprite_manager->Update_Items_Valid_Draw();
    }
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
