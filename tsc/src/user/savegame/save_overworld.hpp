/***************************************************************************
 * save_overworld.hpp - Handler for saving a Overworld instance to a savegame.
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

#ifndef TSC_SAVEGAME_SAVE_OVERWORLD_HPP
#define TSC_SAVEGAME_SAVE_OVERWORLD_HPP
#include "../../core/global_basic.hpp"
#include "../../overworld/world_waypoint.hpp"

#include <map>

namespace TSC {

    class Overworld;

    struct SavedWaypointReference {
        std::string destination;
        int uid = -1;

        Waypoint* Find_Waypoint(const Overworld& world) const;
    };

    /* *** *** *** *** *** *** *** SaveOverworldWaypoint *** *** *** *** *** *** *** *** *** *** */
    // Overworld Waypoint save data
    class SaveOverworldWaypoint {
    public:
        SaveOverworldWaypoint(void);
        ~SaveOverworldWaypoint(void);
        SavedWaypointReference m_reference;
        bool m_access;
        std::map<std::size_t, bool> m_exit_locks;
    };

    typedef vector<SaveOverworldWaypoint*> SaveOverworldWaypointList;


    /* *** *** *** *** *** *** *** SaveOverworld *** *** *** *** *** *** *** *** *** *** */
    // Overworld save data
    class SaveOverworld {
    public:
        SaveOverworld(void);
        ~SaveOverworld(void);

        std::string m_name;
        std::string m_world_id;

        // waypoint data
        SaveOverworldWaypointList m_waypoints;
    };

    typedef vector<SaveOverworld*> SaveOverworldList;

}
#endif
