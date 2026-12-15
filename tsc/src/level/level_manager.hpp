/***************************************************************************
 * level_manager.h
 *
 * Copyright © 2007 - 2011 Florian Richter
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

#ifndef TSC_LEVEL_MANAGER_HPP
#define TSC_LEVEL_MANAGER_HPP

#include <chrono>
#include <memory>

#include "game_values.hpp"
#include "../core/global_basic.hpp"
#include "../core/obj_manager.hpp"
#include "../core/camera.hpp"
#include "../level/level.hpp"

#include "course_clear.hpp"

namespace TSC {

// default files for levels
#define LEVEL_DEFAULT_MUSIC "land/land_5.ogg"
#define LEVEL_DEFAULT_BACKGROUND "game/background/green_junglehills.png"

    /* *** *** *** *** *** LevelManager  *** *** *** *** *** *** *** *** *** *** *** *** */

    class LevelManager : public ObjectManager<Level> {
    public:
        LevelManager(void);
        virtual ~LevelManager(void);

        // Load level descriptions
        void Init(void);
        // Unload
        void Unload(void);

        /* Create a level and returns it if doesn't already exists
         * The new level is not set active.
        */
        Level* New(std::string levelname);
        /* Load level and returns it if successful
         * Sublevel loads may reuse a scene within the current run.
         * The loaded level is not set active.
        */
        Level* Load(std::string levelname, bool loading_sublevel = false);
        // Set active level
        bool Set_Active(Level* level);
        // Release departed scenes after the active scene has been rebound.
        void Release_Unloaded_Levels();
        // Get level pointer
        Level* Get(const std::string& levelname);
        /* Return the level path if level is valid else empty().
         * check_only_user_dir : only check user directory for the level and
         * skip levels included in the game.
         */
        boost::filesystem::path Get_Path(const std::string& levelname, bool check_only_user_dir = false);
        // update
        void Update(void);
        // draw
        void Draw(void);

        /* Exits the level and
        * - walks to the next Overworld waypoint if a world level
        * - enters the menu if a custom level
        * win_music : play the level finished music
        * taken_exit: Name of the exit taken (used to find the correct line to
        * walk on on the overworld). Leave empty for legacy behaviour of forward_direction.
        */
        void Finish_Level(bool win_music = false, std::string taken_exit = "");
        void Abandon_Level();
        /* Enters the given level on the entry
        * move_camera: set how to move the camera to the new position
        * path_identifier: set the identifier of the path to move the camera along
        */
        void Goto_Sub_Level(std::string str_level, const std::string& str_entry, CameraMovement move_camera = CAMERA_MOVE_FLY, const std::string& path_identifier = "");


        CourseClearRun m_course_clear;
        GameValues m_game_values;

        // level camera
        Camera* m_camera;
        const Camera* Get_Partner_Camera() const { return m_partner_camera.get(); }

    private:
        // Old scenes can still be referenced until the new level is entered.
        std::vector<std::unique_ptr<Level>> m_departing_levels;
        std::unique_ptr<Camera> m_partner_camera;
        void Update_Partner_Camera();
        bool Owns_Level(const Level* level) const;
        Level* Start_Fresh_Run(std::unique_ptr<Level> level);
        void Reset_Run_Level_State();
        boost::filesystem::path Resolve_Level_Path(const std::string& levelname);
        void Preload_Nearby_Exit();
        std::chrono::steady_clock::time_point m_next_exit_preload_check{};
        void Return_From_Level(bool win_music);
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

// The Level Manager
    extern LevelManager* pLevel_Manager;

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
