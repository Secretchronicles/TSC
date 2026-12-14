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
#include <libxml/chvalid.h>

#include "save_level.hpp"
#include "../../core/errors.hpp"
#include "../../core/game_core.hpp"
#include "../../core/sprite_manager.hpp"
#include "../../enemies/book.hpp"
#include "../../enemies/doom_larry.hpp"
#include "../../enemies/flying_book.hpp"
#include "../../enemies/furball.hpp"
#include "../../level/level_loader.hpp"
#include "../../objects/bonusbox.hpp"
#include "../../objects/crate.hpp"
#include "../../objects/jewel.hpp"
#include "../../objects/moving_platform.hpp"
#include "../../objects/path.hpp"
#include "../../objects/spinbox.hpp"
#include "../../objects/text_box.hpp"

#include <charconv>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

using namespace TSC;

namespace {

bool Is_XML_Text(const std::string& value)
{
    if (!g_utf8_validate(value.data(), value.size(), nullptr))
        return false;

    const auto* end = value.data() + value.size();
    for (const auto* ch = value.data(); ch < end; ch = g_utf8_next_char(ch)) {
        const auto codepoint = g_utf8_get_char(ch);
        if (!xmlIsCharQ(codepoint))
            return false;
    }
    return true;
}

void Write_Script_Attribute(xmlpp::Element* node, const char* label, const char* encoded_label,
                            const std::string& value)
{
    const bool xml_text = Is_XML_Text(value);
    if (xml_text)
        node->set_attribute(label, value);
    // SAX parsers can report escaped ampersands differently in attributes.
    if (!xml_text || value.find('&') != std::string::npos)
        node->set_attribute(encoded_label, Glib::Base64::encode(value));
}

} // namespace

/* *** *** *** *** *** *** *** SaveLevelObject *** *** *** *** *** *** *** *** *** *** */
bool SaveLevelObject::exists(const std::string& val_name) const
{
    return m_properties.find(val_name) != m_properties.end();
}

std::string SaveLevelObject::Get_Value(const std::string& val_name) const
{
    const auto property = m_properties.find(val_name);
    return property != m_properties.end() ? property->second : std::string{};
}

std::optional<int> SaveLevelObject::Read_Int(const std::string& name) const
{
    return Read_Int(m_properties, name);
}

std::optional<int> SaveLevelObject::Read_Int(const XmlAttributes& properties, const std::string& name)
{
    const auto property = properties.find(name);
    if (property == properties.end())
        return std::nullopt;

    const auto& text = property->second;
    const auto* end = text.data() + text.size();
    int value = 0;
    const auto parsed = std::from_chars(text.data(), end, value);
    if (parsed.ec == std::errc{} && parsed.ptr == end)
        return value;
    return std::nullopt;
}

std::optional<float> SaveLevelObject::Read_Float(const std::string& name) const
{
    return Read_Float(m_properties, name);
}

std::optional<float> SaveLevelObject::Read_Float(const XmlAttributes& properties, const std::string& name)
{
    const auto property = properties.find(name);
    if (property == properties.end())
        return std::nullopt;

    std::istringstream input(property->second);
    input.imbue(std::locale::classic());
    float value;
    if ((input >> value) && (input >> std::ws).eof() && std::isfinite(value))
        return value;
    return std::nullopt;
}

void SaveLevelObject::Write_Float(xmlpp::Element* element, const char* name, float value)
{
    Add_Property(element, name, float_to_roundtrip_string(value));
}


bool SaveLevelObject::Matches_Type(const Sprite& sprite) const
{
    if (m_type == TYPE_FURBALL || m_type == TYPE_FURBALL_BOSS) {
        const auto* furball = dynamic_cast<const Furball*>(&sprite);
        if (!furball)
            return false;

        const bool saved_boss = m_type == TYPE_FURBALL_BOSS;
        if (furball->Is_Boss() == saved_boss)
            return true;

        // A saved color change can switch the variant of an authored Furball.
        const auto color = Get_Value("furball_runtime_color");
        return saved_boss ? color == "black" : color == "brown" || color == "blue";
    }

    switch (m_type) {
    case TYPE_SPRITE:
        return sprite.Is_Basic_Sprite();
    case TYPE_BONUS_BOX:
        return dynamic_cast<const BonusBox*>(&sprite) != nullptr;
    case TYPE_SPIN_BOX:
        return dynamic_cast<const SpinBox*>(&sprite) != nullptr;
    case TYPE_TEXT_BOX:
        return dynamic_cast<const TextBox*>(&sprite) != nullptr;
    case TYPE_CRATE:
        return dynamic_cast<const Crate*>(&sprite) != nullptr;
    case TYPE_MOVING_PLATFORM:
        return dynamic_cast<const MovingPlatform*>(&sprite) != nullptr;
    case TYPE_JEWEL:
        return typeid(sprite) == typeid(Jewel);
    case TYPE_JUMPING_JEWEL:
        return dynamic_cast<const JumpingJewel*>(&sprite) != nullptr;
    case TYPE_FALLING_JEWEL:
        return dynamic_cast<const FallingJewel*>(&sprite) != nullptr;
    case TYPE_PATH:
        return dynamic_cast<const Path*>(&sprite) != nullptr;
    case TYPE_BOOK:
        return dynamic_cast<const Book*>(&sprite) != nullptr;
    case TYPE_FLYING_BOOK:
        return dynamic_cast<const FlyingBook*>(&sprite) != nullptr;
    case TYPE_LARRY:
        return typeid(sprite) == typeid(Larry);
    case TYPE_DOOM_LARRY:
        return typeid(sprite) == typeid(DoomLarry);
    case TYPE_MEGA_LARRY:
        return typeid(sprite) == typeid(MegaLarry);
    default:
        return sprite.Get_Save_Type() == m_type;
    }
}

void SaveLevel::Remove_Authored_Objects(SpriteManager& sprites) const
{
    if (!m_snapshot || m_removed_authored_objects.empty())
        return;

    for (size_t index = sprites.objects.size(); index > 0; --index) {
        const auto* sprite = sprites.objects[index - 1];
        if (!sprite->m_spawned && m_removed_authored_objects.count({sprite->m_authored_tag, sprite->m_authored_part}))
            sprites.Delete(index - 1);
    }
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

Sprite* SaveLevelObject::Find_Sprite(const SpriteManager& sprites, const AuthoredObjectIndex* authored) const
{
    if (authored && (exists("authored_tag") || exists("authored_part"))) {
        const auto tag = Read_Int("authored_tag");
        const auto part = Read_Int("authored_part");
        if (!tag || !part)
            return nullptr;

        const auto found = authored->find({*tag, *part});
        if (found != authored->end() && found->second && Matches_Type(*found->second))
            return found->second;
        return nullptr;
    }

    const bool has_uid = exists("authored_uid");
    const int uid = Read_Int("authored_uid").value_or(0);
    if (has_uid && uid <= 0)
        return nullptr;

    const auto posx = Read_Int("posx");
    const auto posy = Read_Int("posy");
    if (!has_uid && (!posx || !posy))
        return nullptr;

    Sprite* match = nullptr;
    Sprite* position_match = nullptr;
    bool duplicate_uid = false;
    for (auto* sprite : sprites.objects) {
        if (sprite->m_spawned || !Matches_Type(*sprite) || (has_uid && sprite->m_authored_uid != uid))
            continue;

        duplicate_uid |= match != nullptr;
        match = sprite;

        if (posx && posy && std::trunc(static_cast<double>(sprite->m_start_pos_x)) == *posx &&
            std::trunc(static_cast<double>(sprite->m_start_pos_y)) == *posy) {
            if (position_match)
                return nullptr;
            position_match = sprite;
        }
    }

    // Only legacy records without a unique UID need a position match.
    return has_uid && !duplicate_uid ? match : position_match;
}

std::optional<SavedCinematicPose> SavedCinematicPose::Capture(const Sprite& sprite)
{
    if (!sprite.m_has_cinematic_pose)
        return std::nullopt;
    return SavedCinematicPose{sprite.m_pos_x, sprite.m_pos_y, sprite.m_rotation,
        sprite.m_scale_x, sprite.m_scale_y, sprite.m_color.alpha};
}

std::optional<SavedCinematicPose> SavedCinematicPose::Read(XmlAttributes& attributes)
{
    if (SaveLevelObject::Read_Int(attributes, "cinematic_pose") != 1)
        return std::nullopt;

    const auto read = [&attributes](const char* key, float fallback) {
        return attributes.exists(key) ? SaveLevelObject::Read_Float(attributes, key) : std::optional<float>(fallback);
    };
    const auto x = read("cinematic_x", 0.0f);
    const auto y = read("cinematic_y", 0.0f);
    const auto rotation = read("cinematic_rotation", 0.0f);
    const auto scale_x = read("cinematic_scale_x", 1.0f);
    const auto scale_y = read("cinematic_scale_y", 1.0f);
    const auto alpha = attributes.exists("cinematic_alpha")
        ? SaveLevelObject::Read_Int(attributes, "cinematic_alpha") : std::optional<int>(255);
    if (!x || !y || !rotation || !scale_x || !scale_y || !alpha || *alpha < 0 || *alpha > 255)
        return std::nullopt;

    return SavedCinematicPose{*x, *y, *rotation, *scale_x, *scale_y, static_cast<uint8_t>(*alpha)};
}

void SavedCinematicPose::Write(xmlpp::Element* element) const
{
    Add_Property(element, "cinematic_pose", true);
    SaveLevelObject::Write_Float(element, "cinematic_x", x);
    SaveLevelObject::Write_Float(element, "cinematic_y", y);
    SaveLevelObject::Write_Float(element, "cinematic_rotation", rotation);
    SaveLevelObject::Write_Float(element, "cinematic_scale_x", scale_x);
    SaveLevelObject::Write_Float(element, "cinematic_scale_y", scale_y);
    Add_Property(element, "cinematic_alpha", static_cast<int>(alpha));
}

void SavedCinematicPose::Restore(Sprite& sprite) const
{
    sprite.Set_Rotation_Z(rotation);
    sprite.Set_Scale_X(scale_x);
    sprite.Set_Scale_Y(scale_y);
    sprite.Set_Runtime_Pos(x, y);
    sprite.m_color.alpha = alpha;
    sprite.m_has_cinematic_pose = true;
}

namespace {

bool Save_Sprite_State(const Sprite& sprite, xmlpp::Element* state)
{
    const bool saved = sprite.Save_To_Savegame_XML_Node(state);
    const auto pose = SavedCinematicPose::Capture(sprite);
    if (!pose)
        return saved;

    // Some objects skip their runtime record when their own state is unchanged.
    if (!saved && state->get_children("property").empty())
        sprite.Sprite::Save_To_Savegame_XML_Node(state);
    pose->Write(state);
    return true;
}

} // namespace

/* *** *** *** *** *** *** *** SaveLevel *** *** *** *** *** *** *** *** *** *** */

SaveLevel::SaveLevel(std::string name, std::optional<Snapshot> snapshot)
    : m_name(std::move(name)), m_snapshot(std::move(snapshot))
{
}

SaveLevel::~SaveLevel(void) = default;

std::vector<PreparedSpawnedObject> SaveLevel::Create_Spawned_Objects(SpriteManager& manager, int engine_version) const
{
    std::map<int, const SaveLevelObject*> flat_states;
    for (const auto& state : m_level_objects) {
        if (const auto uid = state->Read_Int("spawned_uid"); uid && *uid > 0) {
            const auto [entry, inserted] = flat_states.emplace(*uid, state.get());
            if (!inserted)
                entry->second = nullptr;
        }
    }

    std::map<int, unsigned> definition_uid_counts;
    if (!flat_states.empty()) {
        for (const auto& definition : m_spawned_definitions) {
            if (const auto uid = SaveLevelObject::Read_Int(definition.attributes, "uid"); uid && *uid > 0)
                ++definition_uid_counts[*uid];
        }
    }

    std::vector<PreparedSpawnedObject> spawned;
    for (const auto& definition : m_spawned_definitions) {
        auto attributes = definition.attributes;
        const int saved_uid = SaveLevelObject::Read_Int(attributes, "uid").value_or(0);
        const auto* nested_state = definition.state.get();
        if (nested_state && nested_state->exists("spawned_uid") &&
            (saved_uid <= 0 || nested_state->Read_Int("spawned_uid") != saved_uid))
            throw InvalidLevelError("Saved runtime state UID does not match spawned " + definition.tag);

        // Older saves used a plain jewel element with a nested or flat state.
        if (definition.tag == "item" && attributes.fetch<std::string>("type", "") == "jewel") {
            const auto* variant_state = nested_state;
            if (!definition.state && !flat_states.empty()) {
                const auto flat = flat_states.find(saved_uid);
                const auto count = definition_uid_counts.find(saved_uid);
                if (flat != flat_states.end() && count != definition_uid_counts.end() && count->second == 1)
                    variant_state = flat->second;
            }
            if (variant_state && variant_state->m_type == TYPE_JUMPING_JEWEL)
                attributes["type"] = "jumping_jewel";
            else if (variant_state && variant_state->m_type == TYPE_FALLING_JEWEL)
                attributes["type"] = "falling_jewel";
        }
        const auto sprites = LevelLoader::Create_Level_Objects_From_XML_Tag(
            definition.tag, attributes, engine_version, &manager);

        // A saved UID identifies the one object described by this element.
        if (sprites.size() == 1) {
            std::unique_ptr<Sprite> sprite(sprites.front());
            if (nested_state && !nested_state->Matches_Type(*sprite))
                throw InvalidLevelError("Saved runtime state type does not match spawned " + definition.tag);
            sprite->m_uid = saved_uid;
            spawned.push_back({std::move(sprite), definition.state.get()});
        }
        else {
            for (auto* sprite : sprites)
                spawned.push_back({std::unique_ptr<Sprite>(sprite), nullptr});
            if (nested_state)
                throw InvalidLevelError("Saved runtime state does not identify a single spawned " + definition.tag);
        }
    }
    return spawned;
}

void SaveLevel::Save_To_Node(xmlpp::Element* p_parent_node)
{
    // <level>
#ifdef USE_LIBXMLPP3
    xmlpp::Element* p_node = p_parent_node->add_child_element("level");
#else
    xmlpp::Element* p_node = p_parent_node->add_child("level");
#endif
    Add_Property(p_node, "level_name", Get_Name());

    if (m_snapshot) {
        Add_Property(p_node, "source_filename", m_snapshot->filename);
        Add_Property(p_node, "source_user_level", m_snapshot->user_level);
        Add_Property(p_node, "level_source", Glib::Base64::encode(m_snapshot->xml));
        if (!m_removed_authored_objects.empty()) {
            std::string removed;
            for (const auto& [tag, part] : m_removed_authored_objects)
                removed += std::to_string(tag) + " " + std::to_string(part) + " ";
            Add_Property(p_node, "removed_authored_objects", removed);
        }
    }

    // Player position. Only save that for the active level.
    if (m_player_position) {
        SaveLevelObject::Write_Float(p_node, "player_posx", m_player_position->m_x);
        SaveLevelObject::Write_Float(p_node, "player_posy", m_player_position->m_y);
    }

    if (m_flashlight_config) {
        std::ostringstream settings;
        settings.imbue(std::locale::classic());
        settings << m_flashlight_config->capacity << ' '
                 << std::setprecision(std::numeric_limits<float>::max_digits10) << m_flashlight_config->range;
        Add_Property(p_node, "flashlight_config", settings.str());
    }

    if (m_runtime_settings) {
        const auto& state = *m_runtime_settings;
        std::ostringstream settings;
        settings.imbue(std::locale::classic());
        settings << std::setprecision(std::numeric_limits<float>::max_digits10)
                 << state.gravity_scale << ' ' << state.ambient_light << ' ' << state.camera_zoom
                 << ' ' << state.sun.angle << ' ' << state.sun.strength;
        for (std::size_t slot = 0; slot < state.lights.size(); ++slot) {
            const auto& light = state.lights[slot];
            if (light.radius > 0.0f)
                settings << ' ' << slot << ' ' << light.x << ' ' << light.y << ' ' << light.radius << ' ' << light.strength;
        }
        Add_Property(p_node, "runtime_settings", settings.str());
    }

    /* Custom data from a script’s save and load handlers. */
    if (!m_script_datas.empty()) {
#ifdef USE_LIBXMLPP3
        auto* datas = p_node->add_child_element("mruby_data");
#else
        auto* datas = p_node->add_child("mruby_data");
#endif
        for (const auto& data : m_script_datas) {
#ifdef USE_LIBXMLPP3
            auto* section = datas->add_child_element("script_data");
#else
            auto* section = datas->add_child("script_data");
#endif
            for (const auto& [key, entry] : data) {
#ifdef USE_LIBXMLPP3
                auto* node = section->add_child_element("script_data_entry");
#else
                auto* node = section->add_child("script_data_entry");
#endif
                const auto& [type, value] = entry;
                Write_Script_Attribute(node, "name", "name_base64", key);
                node->set_attribute("type", type);
                Write_Script_Attribute(node, "value", "value_base64", value);
            }
        }
    }

    // The runtime state of objects defined in the level source.
#ifdef USE_LIBXMLPP3
    xmlpp::Element* p_objects_data_node = p_node->add_child_element("objects_data");
#else
    xmlpp::Element* p_objects_data_node = p_node->add_child("objects_data");
#endif
    for (const auto* sprite : m_authored_objects) {
        xmlpp::Document subdoc;
        auto* state = subdoc.create_root_node("object");
        if (!Save_Sprite_State(*sprite, state))
            continue;

        if (sprite->m_authored_uid > 0)
            Add_Property(state, "authored_uid", sprite->m_authored_uid);
        // The exact authored source is embedded with the snapshot.
        if (m_snapshot && sprite->m_authored_tag > 0) {
            Add_Property(state, "authored_tag", sprite->m_authored_tag);
            Add_Property(state, "authored_part", sprite->m_authored_part);
        }
        p_objects_data_node->import_node(state);
    }
    // </objects_data>

    // The spawned objects. These have always to be saved.
    // <spawned_objects>
#ifdef USE_LIBXMLPP3
    xmlpp::Element* p_spawned_node = p_node->add_child_element("spawned_objects");
#else
    xmlpp::Element* p_spawned_node = p_node->add_child("spawned_objects");
#endif
    for (auto* sprite : m_spawned_objects) {
        auto* definition = sprite->Save_To_XML_Node(p_spawned_node);
        xmlpp::Document subdoc;
        auto* state = subdoc.create_root_node("object");
        if (!Save_Sprite_State(*sprite, state))
            continue;

        // Older readers still resolve this state through the saved UID.
        Add_Property(state, "spawned_uid", sprite->m_uid);
        definition->import_node(state);
    }
    // </spawned_objects>

    //</level>
}
