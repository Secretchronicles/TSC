/***************************************************************************
 * savegame_loader.hpp - Loading savegame XML
 *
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

#ifndef TSC_SAVEGAME_LOADER_HPP
#define TSC_SAVEGAME_LOADER_HPP
#include "../../core/global_game.hpp"
#include "../../core/xml_attributes.hpp"
#include "save.hpp"

namespace TSC {

    /**
     * XML parser for the savegame files. You should not use this class
     * directly, use Save::Load_From_File() instead.
     */
    class SavegameLoader: public xmlpp::SaxParser {
    public:
        SavegameLoader();
        virtual ~SavegameLoader();

        // Parse the given filename.
        virtual void parse_file(boost::filesystem::path filename);

        Save* Take_Save();

    protected:
        // SAX parser callbacks
        virtual void on_start_document();
        virtual void on_end_document();
        virtual void on_start_element(const Glib::ustring& name, const xmlpp::SaxParser::AttributeList& properties);
        virtual void on_end_element(const Glib::ustring& name);

        void handle_information();
        void handle_level();
        std::unique_ptr<SaveLevelObject> read_level_object();
        void handle_level_spawned_object(const Glib::ustring& name);
        void handle_script_data();
        void handle_player();
        void handle_return();
        void handle_old_format_overworld_data();
        void handle_overworld();
        void handle_overworld_waypoint();

    private:
        // The save we’re building.
        std::unique_ptr<Save> mp_save;
        std::vector<Glib::ustring> m_elements;
        std::optional<std::size_t> m_ignored_subtree_depth;
        bool m_seen_information = false;
        bool m_seen_legacy_overworld = false;
        bool m_seen_player = false;
        // level objects for parsing
        SaveLevelObjectList m_level_objects;
        // level spawned objects for parsing
        std::vector<SavedSpawnedObject> m_spawned_definitions;
        // overworld waypoints for parsing
        SaveOverworldWaypointList m_waypoints;
        // mruby script storage objects
        std::vector<ScriptData> m_script_datas;
        // The <property> results we found before the current tag.
        XmlAttributes m_current_properties;
        XmlAttributes m_waypoint_parent_properties;
        // Save object scopes keep nested runtime state with its definition.
        struct ObjectScope {
            XmlAttributes parent_properties;
            std::unique_ptr<SaveLevelObject> state;
            bool definition;
            bool state_seen = false;
        };
        std::vector<ObjectScope> m_object_scopes;
        // The <item>s found in the current script storage.
        ScriptData m_current_script_data;
        // Whether the old format was detected
        bool m_is_old_format;
    };

}

#endif
