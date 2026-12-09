/***************************************************************************
 * save.hpp  -  Main savegame save object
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

#ifndef TSC_SAVEGAME_SAVE_HPP
#define TSC_SAVEGAME_SAVE_HPP
#include "../../core/global_basic.hpp"
#include "../../scripting/scriptable_object.hpp"
#include "save_level.hpp"
#include "save_overworld.hpp"

#include "../../level/course_clear.hpp"
#include "../../level/game_values.hpp"

namespace TSC {

#define SAVEGAME_VERSION 12
#define SAVEGAME_VERSION_UNSUPPORTED 5

    /* *** *** *** *** *** SavePlayerReturnEntry *** *** *** *** *** *** *** *** */
    class SavePlayerReturnEntry {
    public:
        SavePlayerReturnEntry(const std::string& level, const std::string& entry);

        std::string m_level;
        std::string m_entry;
    };

    /* *** *** *** *** *** *** *** Save *** *** *** *** *** *** *** *** *** *** */
    class Save: public Scripting::ScriptableObject {
    public:
        /// Load a savegame from the given file. The returned Save
        /// instance must be freed by you.
        static Save* Load_From_File(boost::filesystem::path filepath);

        Save(void);
        ~Save(void) override;
        Save(const Save&) = delete;
        Save& operator=(const Save&) = delete;

        /* Load a save
        * Previous progress should be reset before.
        * Returns:
        * 0 if failed
        * 1 if level save
        * 2 if overworld save
        */
        int Load_Game(unsigned int save_slot, bool reset_session = false);
        // Save the game with the given description
        bool Save_Game(unsigned int save_slot, std::string description);

        /**
         * \brief Load a Save
         *
         * The returned object should be deleted if not used anymore.
         * Raises xmlpp exceptions or Errors::InvalidSavegameError when
         * something is wrong with the savegame file.
         */
        Save* Load(unsigned int save_slot);

        // Create the MRuby object for this
        mrb_value Create_MRuby_Object(mrb_state* p_state);

        /**
         * \brief Returns only the Savegame description.
         *
         * Raises the same exceptions as Load().
         */
        std::string Get_Description(unsigned int save_slot, bool only_description = false);

        // Returns true if the Savegame is valid
        bool Is_Valid(unsigned int save_slot) const;

        // Initialize data to empty values
        void Init(void);

        // return the active level if available
        std::string Get_Active_Level(void);

        // Replace the file only after writing the new save successfully.
        // May throw XML or filesystem errors.
        void Write_To_File(boost::filesystem::path filepath);

        // savegame version
        int m_version;
        // time ( seconds since 1970 )
        time_t m_save_time;
        // description
        std::string m_description;

        // lives
        unsigned int m_lives;
        // points
        long m_points;
        CourseClearRun m_course_clear;
        GameValues m_game_values;
        LevelValues m_scene_values;
        // jewels
        unsigned int m_jewels;
        // player type
        unsigned int m_player_type;
        // player's previous type (previous power before a temporary power)
        unsigned int m_player_type_temp_power;
        // player moving state
        unsigned int m_player_state;
        std::optional<GLPoint> m_player_velocity;
        std::optional<bool> m_player_on_ground;
        std::vector<int> m_blocked_warp_exits;
        std::optional<ObjectDirection> m_player_gravity;
        struct PlayerGravityTuning {
            float scale;
            float terminal_velocity;
            bool parachute;
        };
        std::optional<PlayerGravityTuning> m_player_gravity_tuning;
        std::optional<ObjectDirection> m_player_direction;
        std::optional<SavedCinematicPose> m_player_cinematic_pose;
        // item in the itembox
        int m_itembox_item;
        //Amount of time left for invincibility (from damage, star, or file load).  0 means not invincible.
        float m_invincible;
        //Amount of time left for star (used for graphic flash effect)
        float m_invincible_lemon;
        // time alex is in ghost mode
        float m_ghost_time;
        // ghost mode drawing modifier
        float m_ghost_time_mod;
        bool m_scuba_gear = false;
        float m_water_submerged = 0.0f;
        float m_quicksand_submerged = 0.0f;

        // return stack entries
        std::vector<SavePlayerReturnEntry> m_return_entries;

        // level data
        SaveLevelList m_levels;
        // level time
        uint32_t m_level_time;
        // level engine version
        int m_level_engine_version;

        /* active overworld
         * if not set game mode is custom level
        */
        std::string m_overworld_active;
        std::string m_overworld_active_id;
        // current waypoint
        int m_overworld_current_waypoint;
        std::optional<SavedWaypointReference> m_overworld_waypoint;

        // overworld data
        SaveOverworldList m_overworlds;
    };

    // The persistent receiver for Ruby save and load callbacks.
    extern Save* pSavegame;

}

#endif
