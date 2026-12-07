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

#include <glibmm/base64.h>

#include "save_level.hpp"
#include "../../core/game_core.hpp"
#include "../../core/sprite_manager.hpp"
#include "../../level/level_loader.hpp"

using namespace TSC;

/* *** *** *** *** *** *** *** SaveLevelObject *** *** *** *** *** *** *** *** *** *** */
SaveLevelObjectProperty::SaveLevelObjectProperty(const std::string& new_name /* = "" */, const std::string& new_value /* = "" */)
{
    m_name = new_name;
    m_value = new_value;
}

/* *** *** *** *** *** *** *** SaveLevelObject *** *** *** *** *** *** *** *** *** *** */
SaveLevelObject::SaveLevelObject(void)
{
    m_type = TYPE_UNDEFINED;
}

SaveLevelObject::~SaveLevelObject(void)
{
    m_properties.clear();
}

bool SaveLevelObject::exists(const std::string& val_name) const
{
    for (const auto& property : m_properties) {
        if (property.m_name == val_name)
            return true;
    }
    return false;
}

std::string SaveLevelObject::Get_Value(const std::string& val_name) const
{
    for (const auto& property : m_properties) {
        if (property.m_name == val_name)
            return property.m_value;
    }
    return {};
}

AuthoredObjectIndex TSC::Index_Authored_Objects(const SpriteManager& sprites)
{
    AuthoredObjectIndex index;
    for (auto* sprite : sprites.objects) {
        if (sprite->m_spawned || sprite->m_authored_tag <= 0 || sprite->m_authored_part <= 0)
            continue;
        const auto key = std::make_pair(sprite->m_authored_tag, sprite->m_authored_part);
        const auto [entry, inserted] = index.emplace(key, sprite);
        if (!inserted)
            entry->second = nullptr;
    }
    return index;
}

Sprite* SaveLevelObject::Find_Sprite(const SpriteManager& sprites, int posx, int posy, const AuthoredObjectIndex* authored) const
{
    if (authored && exists("authored_tag")) {
        const int tag = string_to_int(Get_Value("authored_tag"));
        const int part = string_to_int(Get_Value("authored_part"));
        const auto found = authored->find({tag, part});
        if (found != authored->end() && found->second && found->second->m_type == m_type)
            return found->second;
        return nullptr;
    }

    if (!exists("authored_uid"))
        return sprites.Get_from_Position(posx, posy, m_type);

    const int uid = string_to_int(Get_Value("authored_uid"));
    if (uid <= 0)
        return nullptr;

    Sprite* match = nullptr;
    Sprite* position_match = nullptr;
    bool duplicate_uid = false;
    for (auto* sprite : sprites.objects) {
        if (sprite->m_spawned || sprite->m_type != m_type || sprite->m_authored_uid != uid)
            continue;

        duplicate_uid |= match != nullptr;
        match = sprite;

        if (static_cast<int>(sprite->m_start_pos_x) == posx &&
            static_cast<int>(sprite->m_start_pos_y) == posy) {
            if (position_match)
                return nullptr;
            position_match = sprite;
        }
    }

    // Older authored levels can reuse a UID. Use position only among
    // authored objects that share the requested UID and type.
    return duplicate_uid ? position_match : match;
}

/* *** *** *** *** *** *** *** SaveLevel *** *** *** *** *** *** *** *** *** *** */

SaveLevel::SaveLevel(void) = default;

SaveLevel::~SaveLevel(void) = default;

std::vector<std::unique_ptr<Sprite>> SaveLevel::Create_Spawned_Objects(SpriteManager& manager, int engine_version) const
{
    std::vector<std::unique_ptr<Sprite>> spawned;
    for (const auto& definition : m_spawned_definitions) {
        auto attributes = definition.attributes;
        const int saved_uid = attributes.fetch<int>("uid", 0);
        const auto sprites = LevelLoader::Create_Level_Objects_From_XML_Tag(
            definition.tag, attributes, engine_version, &manager);

        // A saved UID identifies the one object described by this element.
        if (sprites.size() == 1)
            sprites.front()->m_uid = saved_uid;

        for (auto* sprite : sprites) {
            std::unique_ptr<Sprite> owned(sprite);
            spawned.push_back(std::move(owned));
        }
    }
    return spawned;
}

void SaveLevel::Save_To_Node(xmlpp::Element* p_parent_node)
{
    // <level>
#ifdef USE_LIBXMLPP3
    xmlpp::Element* p_node = p_parent_node->add_child_element("level");
    Add_Property(p_node, "level_name", m_name);
#else
    xmlpp::Element* p_node = p_parent_node->add_child("level");
    Add_Property(p_node, "level_name", m_name);
#endif

    if (!m_authored_source.empty()) {
        Add_Property(p_node, "source_filename", m_source_filename);
        Add_Property(p_node, "source_user_level", m_source_user_level);
        Add_Property(p_node, "level_source", Glib::Base64::encode(m_authored_source));
    }

    // Player position. Only save that for the active level.
    if (m_player_position) {
        Add_Property(p_node, "player_posx", m_player_position->m_x);
        Add_Property(p_node, "player_posy", m_player_position->m_y);
    }

    /* Custom data a script writer wants to store; empty if the
     * script writer didn’t hook into the on_load and on_save
     * events. */
#ifdef USE_LIBXMLPP3
    if (!m_script_datas.empty()) {
        xmlpp::Element* p_datas_node = p_node->add_child_element("mruby_data");
        for(const ScriptData& data: m_script_datas) {
            xmlpp::Element* p_data_node = p_datas_node->add_child_element("script_data");

            for(auto iter=data.begin(); iter != data.end(); iter++) {
                xmlpp::Element* p_entry_node = p_data_node->add_child_element("script_data_entry");
                p_entry_node->set_attribute("name", iter->first);
                p_entry_node->set_attribute("type", std::get<0>(iter->second));
                p_entry_node->set_attribute("value", std::get<1>(iter->second));
            }
        }
    }
#else
    if (!m_script_datas.empty()) {
        xmlpp::Element* p_datas_node = p_node->add_child("mruby_data");
        for(const ScriptData& data: m_script_datas) {
            xmlpp::Element* p_data_node = p_datas_node->add_child("script_data");

            for(auto iter=data.begin(); iter != data.end(); iter++) {
                xmlpp::Element* p_entry_node = p_data_node->add_child("script_data_entry");
                p_entry_node->set_attribute("name", iter->first);
                p_entry_node->set_attribute("type", std::get<0>(iter->second));
                p_entry_node->set_attribute("value", std::get<1>(iter->second));
            }
        }
    }
#endif

    // The runtime state of authored and saved spawned objects.
    // <objects_data>
#ifdef USE_LIBXMLPP3
    xmlpp::Element* p_objects_data_node = p_node->add_child_element("objects_data");
#else
    xmlpp::Element* p_objects_data_node = p_node->add_child("objects_data");
#endif
    std::vector<const Sprite*>::const_iterator iter;
    for(iter=m_regular_objects.begin(); iter != m_regular_objects.end(); iter++) {
        xmlpp::Document subdoc;
        xmlpp::Element* p_object_node = subdoc.create_root_node("object");
        const Sprite* p_sprite = (*iter);

        /* Let the sprite itself decide whether it wants to be saved.
         * If the virtual method Save_To_Savegame_XML_Node() returns false,
         * no saving shall be done, the created XML node is ignored and not
         * used. If the method returns true, we add in the created node. */
        if (p_sprite->Save_To_Savegame_XML_Node(p_object_node)) {
            if (p_sprite->m_spawned) {
                Add_Property(p_object_node, "spawned_uid", p_sprite->m_uid);
            }
            else {
                if (p_sprite->m_authored_uid > 0)
                    Add_Property(p_object_node, "authored_uid", p_sprite->m_authored_uid);
                // The exact authored source is embedded with the snapshot.
                if (!m_authored_source.empty() && p_sprite->m_authored_tag > 0) {
                    Add_Property(p_object_node, "authored_tag", p_sprite->m_authored_tag);
                    Add_Property(p_object_node, "authored_part", p_sprite->m_authored_part);
                }
            }
            p_objects_data_node->import_node(p_object_node);
        }
    }
    // </objects_data>

    // The spawned objects. These have always to be saved.
    // <spawned_objects>
#ifdef USE_LIBXMLPP3
    xmlpp::Element* p_spawned_node = p_node->add_child_element("spawned_objects");
#else
    xmlpp::Element* p_spawned_node = p_node->add_child("spawned_objects");
#endif
    SpriteList::iterator iter2; // TODO: Should be const_iterator
    for(iter2=m_spawned_objects.begin(); iter2 != m_spawned_objects.end(); iter2++) {
        Sprite* p_sprite = (*iter2);
        p_sprite->Save_To_XML_Node(p_spawned_node);
    }
    // </spawned_objects>

    //</level>
}
