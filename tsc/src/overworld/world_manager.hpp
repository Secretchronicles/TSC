/***************************************************************************
 * overworld.h
 *
 * Copyright © 2004 - 2011 Florian Richter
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

#ifndef TSC_WORLD_MANAGER_HPP
#define TSC_WORLD_MANAGER_HPP

#include "../core/global_basic.hpp"
#include "../core/obj_manager.hpp"
#include "../core/camera.hpp"

namespace TSC {

    /* *** *** *** *** *** *** *** *** OverworldManager *** *** *** *** *** *** *** *** *** */

    class Overworld;

    class OverworldManager : public ObjectManager<Overworld> {
    public:
        OverworldManager(SpriteManager* sprite_manager);
        virtual ~OverworldManager(void);

        /* Create a new overworld
         * returns true if successful
        */
        bool New(std::string name);

        // Load all overworlds
        // todo : should only load overworld info
        void Init(void);
        /* Load overworlds from the given directory
         * user_dir : if set overrides game worlds
        */
        void Load_Dir(const boost::filesystem::path& dir, bool user_dir = false);

        // Set active Overworld from name or path
        bool Set_Active(const std::string& str);
        // Set active Overworld
        bool Set_Active(Overworld* world);

        // Reset to default world first Waypoint
        void Reset(void);

        // Get overworld pointer. First tries to use Get_From_Name(), and
        // if that doesn’t succeed, converts `str' to a boost::filesystem::path
        // and tries Get_From_Path.
        Overworld* Get(const std::string& str);
        // Get overworld from path (may either be a full path or just
        // a directory name)
        Overworld* Get_from_Path(const boost::filesystem::path& path);
        // Get overworld from name
        Overworld* Get_from_Name(const std::string& name);

        // Return overworld array number
        int Get_Array_Num(const std::string& path) const;

        // shows additional information
        bool m_debug_mode;
        // draw the layer
        bool m_draw_layer;
        // map scrolling with the arrow keys
        bool m_camera_mode;

        // world camera
        Camera* m_camera;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

// Overworld Manager
    extern OverworldManager* pOverworld_Manager;

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
