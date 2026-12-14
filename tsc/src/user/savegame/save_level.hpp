/***************************************************************************
 * save_level.cpp - Handler for saving a Level instance to a savegame.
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

#ifndef TSC_SAVEGAME_SAVE_LEVEL_HPP
#define TSC_SAVEGAME_SAVE_LEVEL_HPP
#include "../../objects/sprite.hpp"
#include "../../core/xml_attributes.hpp"
#include "../../scripting/scripting.hpp"
#include "../../level/level.hpp"
#include <map>
#include <memory>
#include <optional>
#include <set>

namespace TSC {
    /* *** *** *** *** *** *** *** SaveLevelObject *** *** *** *** *** *** *** *** *** *** */
    using AuthoredObjectIndex = std::map<std::pair<int, int>, Sprite*>;
    AuthoredObjectIndex Index_Authored_Objects(const SpriteManager& sprites);

    // Saved runtime properties applied after an object has been constructed.
    class SaveLevelObject {
    public:
        // Check if property exists
        bool exists(const std::string& val_name) const;
        // Returns the value
        std::string Get_Value(const std::string& val_name) const;
        std::optional<int> Read_Int(const std::string& name) const;
        static std::optional<int> Read_Int(const XmlAttributes& properties, const std::string& name);
        std::optional<float> Read_Float(const std::string& name) const;
        static std::optional<float> Read_Float(const XmlAttributes& properties, const std::string& name);
        static void Write_Float(xmlpp::Element* element, const char* name, float value);
        bool Matches_Type(const Sprite& sprite) const;
        Sprite* Find_Sprite(const SpriteManager& sprites, const AuthoredObjectIndex* authored) const;
        // Keep unknown persisted IDs representable until matching a live sprite.
        int m_type = TYPE_UNDEFINED;
        XmlAttributes m_properties;
    };
    using SaveLevelObjectList = std::vector<std::unique_ptr<SaveLevelObject>>;

    /* *** *** *** *** *** *** *** SaveLevel *** *** *** *** *** *** *** *** *** *** */
    /**
     * Represents a Level instance in the savegame containing a list of
     * all spawned sprites. Note a single savegame may include multiple
     * levels when a user saves while or after he visited a sublevel
     */
    struct SavedCinematicPose {
        static std::optional<SavedCinematicPose> Capture(const Sprite& sprite);
        static std::optional<SavedCinematicPose> Read(XmlAttributes& attributes);
        void Write(xmlpp::Element* element) const;
        void Restore(Sprite& sprite) const;

        float x, y;
        float rotation;
        float scale_x, scale_y;
        uint8_t alpha;
    };

    struct SavedSpawnedObject {
        std::string tag;
        XmlAttributes attributes;
        std::unique_ptr<SaveLevelObject> state;
    };

    struct PreparedSpawnedObject {
        std::unique_ptr<Sprite> sprite;
        SaveLevelObject* state;
    };

    class SaveLevel {
    public:
        struct Snapshot {
            std::string filename;
            std::string xml;
            bool user_level;
        };

        explicit SaveLevel(std::string name, std::optional<Snapshot> snapshot = std::nullopt);
        ~SaveLevel(void);

        const std::string& Get_Name() const { return m_name; }
        const std::optional<Snapshot>& Get_Snapshot() const { return m_snapshot; }

        void Save_To_Node(xmlpp::Element* p_parent_node);
        void Remove_Authored_Objects(SpriteManager& sprites) const;
        std::vector<PreparedSpawnedObject> Create_Spawned_Objects(SpriteManager& manager, int engine_version) const;

        std::set<std::pair<int, int>> m_removed_authored_objects;
        // Only the active level stores the player position.
        std::optional<GLPoint> m_player_position;
        std::optional<Level::FlashlightConfig> m_flashlight_config;
        std::optional<Level::RuntimeSettings> m_runtime_settings;

        // Live objects borrowed while writing a save.
        std::vector<const Sprite*> m_authored_objects;
        SpriteList m_spawned_objects;

        // Parsed records. Reading descriptions does not instantiate any sprites.
        SaveLevelObjectList m_level_objects;
        std::vector<SavedSpawnedObject> m_spawned_definitions;

        // Data a script writer wants to store
        // This is a list of key-value tables (one table per save event handler).
        std::vector<ScriptData> m_script_datas;

    private:
        std::string m_name;
        std::optional<Snapshot> m_snapshot;
    };

    typedef vector<SaveLevel*> SaveLevelList;
}

#endif
