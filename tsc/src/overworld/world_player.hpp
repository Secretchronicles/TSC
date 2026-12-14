/***************************************************************************
 * world_player.h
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

#ifndef TSC_WORLD_PLAYER_HPP
#define TSC_WORLD_PLAYER_HPP

#include "../core/global_basic.hpp"
#include "../gui/hud.hpp"
#include "../overworld/world_layer.hpp"
#include "../level/level_player.hpp"
#include "../overworld/world_waypoint.hpp"

namespace TSC {

    /* *** *** *** *** *** *** *** OverworldPlayer *** *** *** *** *** *** *** *** *** *** */

    class OverworldPlayer : public MovingSprite {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_PLAYER; }

        OverworldPlayer(SpriteManager* sprite_manager, Overworld* overworld);
        virtual ~OverworldPlayer(void);

        // Load images
        void Load_Images(void);
        // Unload images
        void Unload_Images(void);

        // Set the parent overworld
        void Set_Overworld(Overworld* overworld);
        /* Set the direction
         * if new_start_direction is set also set the start/editor direction
        */
        virtual void Set_Direction(const ObjectDirection dir, bool new_start_direction = false);

        // Set the Type
        void Set_Type(AlexType new_type);

        // Update
        virtual void Update(void);
        // Draw
        virtual void Draw(SurfaceRequest* request = NULL);
        // Draw debug text
        void Draw_Debug_Text(void);

        // Reset
        void Reset(void);

        // General input interact event
        void Action_Interact(InputIdentifier key_type);
        // Stop Interacting event
        void Action_Stop_Interact(InputIdentifier key_type);

        // Set the velocity for the current direction
        void Update_Vel(void);

        // Activates the current Waypoint
        void Activate_Waypoint(void);

        /* Start walking into the given direction
         * returns 0 if the next level is not accessible or not available
        */
        bool Start_Walk(ObjectDirection new_direction);
        bool Start_Direct_Walk(const Waypoint& target, ObjectDirection direction);
        /* Updates walking
         * checks for new line contacts and updates the Animation
        */
        void Update_Walk(void);
        // Start fixed walking into the given Waypoint
        void Start_Waypoint_Walk(int new_waypoint);
        /* Fixed walking into the Waypoint
         * moves alex smoothly into the found Waypoint
        */
        void Update_Waypoint_Walk(void);

        // Set Alex to the given Waypoint position
        bool Set_Waypoint(int waypoint, bool new_startpos = false);
        // Get current Waypoint
        Waypoint* Get_Waypoint(void);
        // The last waypoint reached is the save position during line walks.
        int Get_Waypoint_For_Save() const;

        // Returns the current Waypoint front line
        LayerLinePointStart* Get_Front_Line(ObjectDirection dir) const;
        // Find the line that has a point with the given UID.
        LayerLinePointStart* Get_Line_By_UID(int uid);

        /* Checks how much Alex can walk into all directions
         * and sets the size into the path directions
        */
        void Update_Path_Diff(unsigned int check_size = 25);

        // Alex changes direction if a near path is found or turns around
        void Change_Direction(void);

        /* Automatically corrects Alex's position to the walkable Layer Line
         * with the given size and the minimal distance to not-walkable area
        */
        void Auto_Pos_Correction(float size = 1.7f, float min_distance = 5.0f);

        // parent overworld
        Overworld* m_overworld;
        // state
        AlexType m_alex_state;
        // current waypoint
        int m_current_waypoint;
        bool m_preload_waypoint = false;
        // line waypoint
        unsigned int m_line_waypoint;
        // current line ( if walking )
        int m_current_line;

        // if touched a Waypoint use fixed walking
        bool m_fixed_walking;

        // valid path detection lines
        Linecollision m_line_hor;
        Linecollision m_line_ver;

    private:
        // Debug last set data
        int m_debug_current_line_last;
        int m_debug_lines_last;
        int m_debug_current_waypoint_last;

        // Debug text sprites
        HudSprite* m_debug_current_waypoint;
        HudSprite* m_debug_lines;
        HudSprite* m_debug_current_line;

        bool check_access_to_waypoint(Waypoint* p_wp);
        void Update_Direct_Walk();

        int m_direct_target_uid = -1;
        int m_last_waypoint = -1;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

// Overworld Player
    extern OverworldPlayer* pOverworld_Player;

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
