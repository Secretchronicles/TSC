/***************************************************************************
 * camera.h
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

#ifndef TSC_CAMERA_HPP
#define TSC_CAMERA_HPP

#include "../core/global_game.hpp"
#include "../core/math/rect.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace TSC {

    class PathState;
    class Sprite;

    struct CameraPathPlayback {
        unsigned int segment;
        float distance;
        float segment_hold_ticks;
        float end_hold_ticks;
        float x;
        float y;
        bool at_end;
    };

    /* *** *** *** *** *** *** *** How to move the camera *** *** *** *** *** *** *** *** */
    enum CameraMovement {
        CAMERA_MOVE_NONE = 0,   // No movement
        CAMERA_MOVE_FLY = 1,    // Move the camera to the destination position
        CAMERA_MOVE_BLINK = 2,  // Fade out at the current position and fade back in at the destination position
        CAMERA_MOVE_ALONG_PATH = 3, // Move the camera along a path
        CAMERA_MOVE_ALONG_PATH_BACKWARDS = 4 // Move the camera along a path backwards
    };

    /* *** *** *** *** *** Camera *** *** *** *** *** *** *** *** *** *** *** *** */

    class Camera {
    public:
        Camera(SpriteManager* sprite_manager);
        ~Camera(void);

        // Set the parent sprite manager
        void Set_Sprite_Manager(SpriteManager* sprite_manager);

        // set camera position
        void Set_Pos(float x, float y);
        void Set_Pos_X(float x);
        void Set_Pos_Y(float y);
        // set start position
        void Reset_Pos(void);
        // move the camera
        void Move(const float move_x, const float move_y);
        /* moves to the given position with the given frames gradually
         * returns 0 if reached the nearest possible position
        */
        bool Move_to_Position_Gradually(const float pos_x, const float pos_y, const unsigned int frames = 200);
        /* move one step to the given position gradually
         * returns 0 if reached the nearest possible position
        */
        bool Step_to_Position_Gradually(const float pos_x, const float pos_y);

        // update
        void Update(void);
        bool Play_Path(const std::string& identifier, float speed, float hold_ticks = 0.0f,
                       std::function<void()> completed = {},
                       std::function<void(unsigned int, const std::string&)> waypoint = {}, unsigned int start_segment = 0,
                       const Sprite* owner = nullptr, const CameraPathPlayback* restore = nullptr,
                       float elapsed_ticks = 0.0f);
        bool Stop_Path(const Sprite& owner);
        std::optional<CameraPathPlayback> Get_Path_Playback(const Sprite& owner) const;
        bool Toggle_Editor_Path_Preview(const std::string& path, float speed, float hold_ticks,
                                        unsigned int start_segment, bool preview_actors = false, float delay_ticks = 0.0f,
                                        bool preview_sound = false);
        bool Has_Editor_Path_Preview() const { return m_editor_preview_origin.has_value(); }
        void Stop_Editor_Path_Preview();
        bool Is_Previewing_Actor(const Sprite& actor) const;

        // center on the player with the given direction ( DIR_HORIZONTAL, DIR_VERTICAL and DIR_ALL )
        void Center(const ObjectDirection direction = DIR_ALL);
        // get centered player position x
        float Get_Center_Pos_X(void) const;
        // get centered player position y
        float Get_Center_Pos_Y(void) const;
        // get camera rect
        GLRect Get_Rect(void) const;
        float Get_View_Zoom() const;
        GLRect Get_View_Rect() const;
        void Set_Split_Focus(std::optional<float> x) { m_split_focus = x; }
        GLPoint Screen_To_World(float x, float y) const;
        void Zoom_Editor(float wheel_delta, float screen_x, float screen_y);

        // reset limits
        inline void Reset_Limits(void)
        {
            m_limit_rect = m_default_limits;
        };
        // set limits
        void Set_Limits(const GLRect& rect);
        inline void Set_Limit_X(const float val)
        {
            m_limit_rect.m_x = val;
        };
        inline void Set_Limit_Y(const float val)
        {
            m_limit_rect.m_y = val;
        };
        inline void Set_Limit_W(const float val)
        {
            m_limit_rect.m_w = val;
        };
        inline void Set_Limit_H(const float val)
        {
            m_limit_rect.m_h = val;
        };
        // update limit with the given position
        inline void Update_Limit(float& x, float& y) const
        {
            Update_Limit_X(x);
            Update_Limit_Y(y);
        };
        void Update_Limit_X(float& x) const;
        void Update_Limit_Y(float& y) const;
        // update if position changed
        void Update_Position(void) const;

        // the parent sprite manager
        SpriteManager* m_sprite_manager;
        // position
        float m_x, m_y;
        // additional position offset
        float m_x_offset;
        // horizontal look-ahead and vertical follow speeds
        float m_hor_offset_speed, m_ver_offset_speed;
        // limits
        GLRect m_limit_rect;

        // fixed horizontal scrolling velocity
        float m_fixed_hor_vel;

        // default limits
        static const GLRect m_default_limits;

    private:
        Sprite* Get_Scene_Player() const;
        void Restore_Editor_Path_Preview();
        void Clear_Path_Playback();
        bool Has_Playable_Path() const;

        std::optional<float> m_split_focus;
        float m_editor_zoom = 1.0f;
        std::optional<GLPoint> m_editor_preview_origin;
        float m_editor_preview_offset = 0.0f;
        float m_editor_preview_delay = 0.0f;
        bool m_preview_sound = false;
        struct PreviewActorPose {
            std::uint64_t actor_id;
            int uid;
            GLPoint position;
            float rotation, scale_x, scale_y;
            uint8_t alpha;
        };
        bool m_preview_actors = false;
        std::vector<PreviewActorPose> m_preview_actor_poses;
        std::unique_ptr<PathState> m_path;
        std::uint64_t m_path_generation = 0;
        std::uint64_t m_path_owner_id = 0;
        float m_path_speed = 0.0f;
        float m_path_elapsed_ticks = 0.0f;
        float m_path_hold_ticks = 0.0f;
        float m_path_segment_hold_ticks = 0.0f;
        bool m_path_at_end = false;
        std::function<void()> m_path_completed;
        std::function<void(unsigned int, const std::string&)> m_path_waypoint;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
