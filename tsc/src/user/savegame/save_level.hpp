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
#include <memory>
#include <optional>

namespace TSC {
    /* *** *** *** *** *** *** *** SaveLevelObjectProperty *** *** *** *** *** *** *** *** *** *** */
    /**
    * Legacy class that holds the diff for a single attribute
    * of a regular level object. See the description of
    * SaveLevelObject for why this class still exists (backward
    * compatibility only).
    *
    * This class is only used for level loading still, level saving uses
    * a newer mechanism already that doesn’t need it.
    */
    class SaveLevelObjectProperty {
    public:
        SaveLevelObjectProperty(const std::string& new_name = "", const std::string& new_value = "");
        std::string m_name;
        std::string m_source_filename;
        std::string m_authored_source;
        bool m_source_user_level = false;
        std::string m_value;
    };
    typedef vector<SaveLevelObjectProperty> SaveLevelObjectPropertyList;

    /* *** *** *** *** *** *** *** SaveLevelObject *** *** *** *** *** *** *** *** *** *** */
    /**
     * Legacy class for loading regular level objects from diffs.
     * The old save system stored only diffs in the savegame files for
     * the level objects that can be loaded from the XML, but due to
     * backward compatibility we can’t get rid of this class currently,
     * because using a newer format that saves regular level objects just
     * like spawned objects we’d have to change the level save format.
     *
     * This class is only used for level loading still, level saving uses
     * a newer mechanism already that doesn’t need it.
     */
    class SaveLevelObject {
    public:
        SaveLevelObject(void);
        ~SaveLevelObject(void);
        // Check if property exists
        bool exists(const std::string& val_name);
        // Returns the value
        std::string Get_Value(const std::string& val_name);
        Sprite* Find_Sprite(const SpriteManager& sprites, int posx, int posy, bool has_authored_source);
        SpriteType m_type;
        // object properties
        SaveLevelObjectPropertyList m_properties;
    };
    using SaveLevelObjectList = std::vector<std::unique_ptr<SaveLevelObject>>;

    /* *** *** *** *** *** *** *** SaveLevel *** *** *** *** *** *** *** *** *** *** */
    /**
     * Represents a Level instance in the savegame containing a list of
     * all spawned sprites. Note a single savegame may include multiple
     * levels when a user saves while or after he visited a sublevel
     */
    struct SavedSpawnedObject {
        std::string tag;
        XmlAttributes attributes;
    };

    class SaveLevel {
    public:
        SaveLevel(void);
        ~SaveLevel(void);

        void Save_To_Node(xmlpp::Element* p_parent_node);
        std::vector<std::unique_ptr<Sprite>> Create_Spawned_Objects(SpriteManager& manager, int engine_version) const;

        std::string m_name;
        std::string m_source_filename;
        std::string m_authored_source;
        bool m_source_user_level = false;
        // Only the active level stores the player position.
        std::optional<GLPoint> m_player_position;

        // Live objects borrowed while writing a save.
        std::vector<const Sprite*> m_regular_objects;
        SpriteList m_spawned_objects;

        // Parsed records. Reading descriptions does not instantiate any sprites.
        SaveLevelObjectList m_level_objects;
        std::vector<SavedSpawnedObject> m_spawned_definitions;

        // Data a script writer wants to store
        // This is a list of key-value tables (one table per save event handler).
        std::vector<ScriptData> m_script_datas;
    };

    typedef vector<SaveLevel*> SaveLevelList;
}

#endif
