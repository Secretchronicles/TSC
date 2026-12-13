/***************************************************************************
 * overworld.h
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

#ifndef TSC_OVERWORLD_HPP
#define TSC_OVERWORLD_HPP

#include "../overworld/world_manager.hpp"
#include "../overworld/world_waypoint.hpp"
#include "../overworld/world_layer.hpp"
#include "../overworld/world_player.hpp"
#include "../overworld/world_sprite_manager.hpp"
#include "../audio/random_sound.hpp"

namespace TSC {

    /* *** *** *** *** *** *** *** *** Overworlddescription *** *** *** *** *** *** *** *** *** */

    class Overworlddescription {
    public:
        // Set the world directory and its user-directory flag at construction.
        Overworlddescription(const fs::path& directory, int user_dir);
        virtual ~Overworlddescription(void);

        const fs::path& Get_Path() const { return m_path; }
        const std::string& Get_Name() const { return m_name; }
        void Set_Name(std::string name) { m_name = std::move(name); }
        bool Is_Visible() const { return m_visible; }
        void Set_Visible(bool visible) { m_visible = visible; }
        int Get_Source() const { return m_user; }
        void Note_Source(bool user_dir);
        const std::string& Get_Comment() const { return m_comment; }

    private:
        // World path without the XML extension (also the legacy directory path)
        // FIXME: This should really be in Overworld itself as it has
        // exactly NOTHING to do with the description stuff handled by
        // this object.
        boost::filesystem::path m_path;
        // world name
        std::string m_name;
        // is visible on selection
        bool m_visible;
        /* 0 if only in game directory
         * 1 if only in user directory
         * 2 if in both
        */
        int m_user;

        // world comment
        std::string m_comment;
    };

    /* *** *** *** *** *** *** *** *** Overworld *** *** *** *** *** *** *** *** *** */

// forward declare
    class AnimationManager;

    typedef vector<Waypoint*> WaypointList;

    class Overworld {
    public:
        // Create a new world with the given name and initial path.
        explicit Overworld(const std::string& name);

        /// Read a combined XML file or a legacy world directory.
        /// The returned instance must be freed by the caller.
        static Overworld* Load_From_Path(const fs::path& path, int user_dir = 0);

        virtual ~Overworld(void);

        // Unload
        void Unload(void);
        // Save
        void Save(void);

        /// Save the complete world as an XML file.
        void Save_To_File(const fs::path& path);

        // Enter
        void Enter(const GameMode old_mode = MODE_NOTHING);
        // Leave
        void Leave(const GameMode next_mode = MODE_NOTHING);

        // Draw
        void Draw(void);
        // Draw Layer 1 ( Backgrounds, World objects and Animations )
        void Draw_Layer_1(void);

        // Update
        void Update(void);
        // Updates the Camera
        void Update_Camera(void);

        void Process_Input();

        /* handle key down event
         * returns true if processed
        */
        void Move_From_Input(InputIdentifier direction);

        bool Key_Down(const sf::Event& evt);
        /* handle key up event
         * returns true if processed
        */
        bool Key_Up(const sf::Event& evt);
        /* handle mouse button down event
         * returns true if processed
        */
        bool Mouse_Down(sf::Mouse::Button button);
        /* handle mouse button up event
         * returns true if processed
        */
        bool Mouse_Up(sf::Mouse::Button button);
        /* handle joystick button down event
         * returns true if processed
        */
        bool Joy_Button_Down(unsigned int button);
        /* handle joystick button up event
         * returns true if processed
        */
        bool Joy_Button_Up(unsigned int button);

        /* Returns a pointer to the Waypoint
         * if not found returns NULL
        */
        Waypoint* Get_Waypoint(const std::string& name);
        Waypoint* Get_Waypoint(unsigned int num);
        /* Returns the Waypoint array number if the level name matches
         * if not found returns -1
        */
        int Get_Level_Waypoint_Num(std::string level_name);
        /* Returns the Waypoint array number if the destination name matches
         * if not found returns -1
        */
        int Get_Waypoint_Num(const std::string& world_name);

        /* Check if the rect collides with a Waypoint
         * if no collision found returns -1
        */
        int Get_Waypoint_Collision(const GLRect& rect_2);
        // returns the last accessible Waypoint
        int Get_Last_Valid_Waypoint(void);
        // update the Waypoint text
        void Update_Waypoint_text(void);

        // Use the line associated with the level exit name passed
        // and enable the next level on that line. If an empty
        // string is passed, legacy behaviour of forward direction
        // is used.
        bool Goto_Next_Level(std::string taken_exit = "");
        // Resets the Waypoint access to the default
        void Reset_Waypoints(void);

        // Return true if a world is loaded
        bool Is_Loaded(void) const;

        const fs::path& Get_Path() const { return m_description.Get_Path(); }
        const std::string& Get_Name() const { return m_description.Get_Name(); }
        const char* Get_Display_Name() const;
        bool Is_Visible() const { return m_description.Is_Visible(); }
        int Get_Source() const { return m_description.Get_Source(); }
        void Note_Source(bool user_dir) { m_description.Note_Source(user_dir); }
        const std::string& Get_Comment() const { return m_description.Get_Comment(); }

        // map objects
        WorldSpriteManager* m_sprite_manager;
        // animation manager
        AnimationManager* m_animation_manager;
        // waypoints
        WaypointList m_waypoints;
        // current Layer for collision checking
        Layer* m_layer;

        /* *** *** *** Settings *** *** *** *** */

        // world engine version
        int m_engine_version;
        // last save time
        time_t m_last_saved;

        // background color
        Color m_background_color;
        // music filename
        // FIXME: Should be boost::filesystem::path
        std::string m_musicfile;

        float m_cheat_counter;

        // settings
        unsigned int m_player_start_waypoint;
        MovingSpriteState m_player_moving_state;

        /* *** *** ***  *** *** *** *** */

        // goto next level on overworld enter
        bool m_next_level;
        // which level exit was taken for m_next_level
        std::string m_exit_for_next_level;

    private:
        friend class OverworldLoader;
        Overworlddescription m_description;

        // Common initialization for new worlds and worlds loaded from disk.
        Overworld(const fs::path& path, int user_dir);
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

/// Active overworld, if any. NULL otherwise.
    extern Overworld* pActive_Overworld;

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
