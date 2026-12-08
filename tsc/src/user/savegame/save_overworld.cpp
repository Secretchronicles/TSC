/***************************************************************************
 * save_overworld.cpp - Handler for saving a Overworld instance to a savegame.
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

#include "save_overworld.hpp"
#include "../../overworld/overworld.hpp"

using namespace TSC;

/* *** *** *** *** *** *** *** SaveOverworldWaypoint *** *** *** *** *** *** *** *** *** *** */

SaveOverworldWaypoint::SaveOverworldWaypoint(void)
{
    m_access = false;
}

SaveOverworldWaypoint::~SaveOverworldWaypoint(void)
{
    //
}

Waypoint* SaveOverworldWaypoint::Find_Waypoint(const Overworld& world) const
{
    Waypoint* uid_match = nullptr;
    Waypoint* destination_match = nullptr;
    bool duplicate_destination = false;
    for (auto* candidate : world.m_waypoints) {
        if (candidate->m_auto_destroy || candidate->Get_Destination() != m_destination)
            continue;

        duplicate_destination |= destination_match != nullptr;
        destination_match = candidate;
        if (m_waypoint_uid >= 0 && candidate->m_uid == m_waypoint_uid) {
            if (uid_match)
                return nullptr;
            uid_match = candidate;
        }
    }

    // Older saves and edited maps can only fall back to an unambiguous destination.
    if (uid_match)
        return uid_match;
    return duplicate_destination ? nullptr : destination_match;
}

/* *** *** *** *** *** *** *** SaveOverworld *** *** *** *** *** *** *** *** *** *** */

SaveOverworld::SaveOverworld(void)
{
    //
}

SaveOverworld::~SaveOverworld(void)
{
    for (unsigned int i = 0; i < m_waypoints.size(); i++) {
        delete m_waypoints[i];
    }

    m_waypoints.clear();
}
