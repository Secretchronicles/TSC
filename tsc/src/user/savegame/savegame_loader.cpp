/***************************************************************************
 * savegame_loader.cpp - Loading savegame XML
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

#include <algorithm>
#include <charconv>
#include <boost/filesystem/fstream.hpp>
#include <glibmm/base64.h>
#include "../../core/errors.hpp"
#include "../../core/filesystem/filesystem.hpp"
#include "../../core/i18n.hpp"
#include "../../core/property_helper.hpp"
#include "../../level/level_loader.hpp"
#include "../../overworld/world_manager.hpp"
#include "savegame_loader.hpp"
#include <cmath>
#include <limits>
#include <locale>
#include <set>
#include <sstream>
#include "save.hpp"
#include "../../core/global_basic.hpp"
#include "../../level/level_player.hpp"

// Maximum number of waypoint exits is 4. One for each direction.
#define MAX_WAYPOINT_EXITS 4

using namespace std;
using namespace TSC;

namespace {

std::optional<std::string> Decode_Save_Base64(const std::string& encoded)
{
    auto decoded = Glib::Base64::decode(encoded);
    if (Glib::Base64::encode(decoded) != encoded)
        return std::nullopt;
    return decoded;
}

// Each value in a saved settings record occupies one whitespace-delimited field.
template <typename... Values>
bool Read_Settings_Fields(std::istream& input, Values&... values)
{
    const auto read_field = [&input](auto& value) {
        std::string text;
        if (!(input >> text))
            return false;
        std::istringstream field(text);
        field.imbue(std::locale::classic());
        return (field >> value) && field.eof();
    };
    return (read_field(values) && ...);
}

int Read_Overworld_Waypoint_Index(XmlAttributes& properties, const char* key)
{
    if (!properties.exists(key))
        throw XmlKeyDoesNotExist(key);
    const auto index = SaveLevelObject::Read_Int(properties, key);
    if (!index)
        throw xmlpp::parse_error("Invalid overworld waypoint index in savegame");
    return *index;
}

int Read_Optional_Waypoint_UID(XmlAttributes& properties, const char* key)
{
    if (!properties.exists(key))
        return -1;

    const auto uid = SaveLevelObject::Read_Int(properties, key);
    if (!uid || *uid < -1)
        throw xmlpp::parse_error("Invalid saved waypoint UID");
    return *uid;
}

std::optional<Level::RuntimeSettings> Read_Runtime_Settings(const std::string& value)
{
    std::istringstream input(value);
    input.imbue(std::locale::classic());
    Level::RuntimeSettings settings{};
    const auto in_range = [](float value, float low, float high) {
        return std::isfinite(value) && value >= low && value <= high;
    };
    if (!Read_Settings_Fields(input, settings.gravity_scale, settings.ambient_light, settings.camera_zoom,
                              settings.sun.angle, settings.sun.strength) ||
        !in_range(settings.gravity_scale, 0.0f, std::numeric_limits<float>::max()) ||
        !in_range(settings.ambient_light, 0.0f, 1.0f) ||
        !in_range(settings.camera_zoom, 0.5f, 2.0f) ||
        !in_range(settings.sun.angle, 0.0f, 360.0f) ||
        !in_range(settings.sun.strength, 0.0f, 1.0f))
        return std::nullopt;

    constexpr float light_limit = std::numeric_limits<float>::max() / 4;
    while (!(input >> std::ws).eof()) {
        int slot;
        LevelLight light;
        if (!Read_Settings_Fields(input, slot, light.x, light.y, light.radius, light.strength) ||
            slot < 0 || static_cast<std::size_t>(slot) >= settings.lights.size() || settings.lights[slot].radius > 0.0f ||
            !in_range(light.x, -light_limit, light_limit) || !in_range(light.y, -light_limit, light_limit) ||
            !in_range(light.radius, 0.0f, light_limit) || light.radius == 0.0f ||
            !in_range(light.strength, 0.0f, 1.0f))
            return std::nullopt;
        settings.lights[slot] = light;
    }
    return settings;
}

bool Is_Saved_Level(const Glib::ustring& name)
{
    return name == "level" || name == "Level";
}

bool Is_Saved_Overworld(const Glib::ustring& name)
{
    return name == "overworld" || name == "Overworld";
}

bool In_Saved_Level(const std::vector<Glib::ustring>& elements)
{
    return elements.size() >= 2 && Is_Saved_Level(elements[1]);
}

bool In_Level_Script_Data(const std::vector<Glib::ustring>& elements)
{
    return elements.size() >= 4 && In_Saved_Level(elements) &&
        elements[2] == "mruby_data" && elements[3] == "script_data";
}

bool Is_Object_State_Element(const Glib::ustring& name)
{
    return name == "object" || name == "Level_Object";
}

} // namespace

SavegameLoader::SavegameLoader()
    : xmlpp::SaxParser()
{
}

SavegameLoader::~SavegameLoader()
{
    for (auto* waypoint : m_waypoints)
        delete waypoint;
}

Save* SavegameLoader::Take_Save()
{
    return mp_save.release();
}

/***************************************
 * SAX parser callbacks
 ***************************************/

void SavegameLoader::parse_file(fs::path filename)
{
    boost::system::error_code status_error;
    if (!fs::is_regular_file(filename, status_error))
        throw xmlpp::parse_error("Cannot read savegame: " + path_to_utf8(filename));

    boost::filesystem::ifstream input(filename, std::ios::binary);
    if (!input)
        throw xmlpp::parse_error("Cannot read savegame: " + path_to_utf8(filename));

    const auto extension = Lowercase_File_Extension(filename);
    m_is_old_format = extension != ".tscsav" && extension != ".smcsav";

    try {
        xmlpp::SaxParser::parse_stream(input);
    }
    catch (const XmlKeyDoesNotExist& error) {
        throw xmlpp::parse_error(error.what());
    }
}

void SavegameLoader::on_start_document()
{
    if (mp_save)
        throw RestartedXmlParserError();

    mp_save = std::make_unique<Save>();
}

void SavegameLoader::on_end_document()
{
    if (!m_seen_information || !m_seen_player)
        throw xmlpp::parse_error("Savegame must contain information and player sections");

    const auto is_player_form = [](int form) { return form >= ALEX_DEAD && form <= ALEX_GHOST; };
    if (mp_save->m_version < 8) {
        // Older versions saved the player form in the state field.
        if (!is_player_form(mp_save->m_player_state))
            throw xmlpp::parse_error("Invalid legacy player form in savegame");
    }
    else if (!is_player_form(mp_save->m_player_type) || !is_player_form(mp_save->m_player_type_temp_power) ||
             mp_save->m_player_state < STA_STAY || mp_save->m_player_state > STA_OBJ_LINKED) {
        throw xmlpp::parse_error("Invalid player form or movement state in savegame");
    }

    if (mp_save->m_overworld_active.empty() && mp_save->m_overworld_active_id.empty() &&
        std::none_of(mp_save->m_levels.begin(), mp_save->m_levels.end(),
            [](const SaveLevel* level) { return level->m_player_position.has_value(); }))
        throw xmlpp::parse_error("Savegame has no active level or overworld");

    // if no description is set
    if (mp_save->m_description.empty())
        mp_save->m_description = _("No description");
}

void SavegameLoader::on_start_element(const Glib::ustring& name, const xmlpp::SaxParser::AttributeList& properties)
{
    m_elements.push_back(name);
    if (m_elements.size() == 1 && name != "savegame" && name != "Savegame")
        throw xmlpp::parse_error("Expected a savegame XML document");
    if (m_ignored_subtree_depth)
        return;

    // Ignore misplaced records and their properties without clearing the enclosing record.
    const bool root_record = name == "return" || Is_Saved_Level(name) ||
        Is_Saved_Overworld(name) || name == "Overworld_Data";
    const bool waypoint = name == "waypoint" || name == "Overworld_Level";
    const auto depth = m_elements.size();
    const bool level_container = name == "objects_data" || name == "spawned_objects" || name == "mruby_data";
    const bool script_container = name == "script_data";
    if ((root_record && depth != 2) ||
        (waypoint && (depth != 3 || !Is_Saved_Overworld(m_elements[1]))) ||
        (level_container && (depth != 3 || !In_Saved_Level(m_elements))) ||
        (script_container && (depth != 4 || !In_Level_Script_Data(m_elements)))) {
        m_ignored_subtree_depth = depth;
        return;
    }

    if (waypoint) {
        m_waypoint_parent_properties = std::move(m_current_properties);
        m_current_properties.clear();
    }
    else if (name == "scoped_value") {
        m_ignored_subtree_depth = depth;
        if (m_elements.size() != 2)
            return;
        std::string scope, encoded_key, encoded_level, value;
        for (const auto& attr : properties) {
            if (attr.name == "scope")
                scope = attr.value;
            else if (attr.name == "level")
                encoded_level = attr.value.raw();
            else if (attr.name == "key")
                encoded_key = attr.value.raw();
            else if (attr.name == "value")
                value = attr.value;
        }

        std::int64_t parsed;
        const auto end = value.data() + value.size();
        const auto result = std::from_chars(value.data(), end, parsed);
        const auto key = Decode_Save_Base64(encoded_key);
        if (!key || key->empty() || result.ec != std::errc{} || result.ptr != end)
            throw xmlpp::parse_error("Invalid saved scoped value");

        LevelValues* values;
        if (scope == "scene")
            values = &mp_save->m_scene_values;
        else if (scope == "level")
            values = &mp_save->m_game_values.level;
        else if (scope == "global")
            values = &mp_save->m_game_values.global;
        else if (scope == "persistent") {
            const auto level = Decode_Save_Base64(encoded_level);
            if (!level || level->empty())
                throw xmlpp::parse_error("Invalid level for saved persistent value");
            values = &mp_save->m_game_values.persistent[*level];
        }
        else
            throw xmlpp::parse_error("Unknown saved value scope");

        if (!values->emplace(*key, parsed).second)
            throw xmlpp::parse_error("Duplicate saved scoped value");
    }
    else if (name == "property" || name == "Property") {
        // A property is a leaf belonging directly to a record.
        m_ignored_subtree_depth = depth;
        if (depth < 3)
            return;
        const auto& parent = m_elements[depth - 2];
        const bool root_properties = depth == 3 &&
            (parent == "information" || parent == "Information" ||
             parent == "player" || parent == "Player" ||
             parent == "return" || parent == "Overworld_Data" ||
             Is_Saved_Level(parent) || Is_Saved_Overworld(parent));
        const bool waypoint_properties = depth == 4 &&
            (parent == "waypoint" || parent == "Overworld_Level");
        const bool object_properties = !m_object_scopes.empty() &&
            (Is_Object_State_Element(parent) || LevelLoader::Is_Object_Tag(parent.raw()));
        if (!root_properties && !waypoint_properties && !object_properties)
            return;

        std::string key;
        std::string value;
        for (xmlpp::SaxParser::AttributeList::const_iterator iter = properties.begin(); iter != properties.end(); iter++) {
            xmlpp::SaxParser::Attribute attr = *iter;

            if (attr.name == "name" || attr.name == "Name")
                key = decode_sax_attribute(attr.value.raw());
            else if (attr.name == "value" || attr.name == "Value")
                value = decode_sax_attribute(attr.value.raw());
        }

        if (depth == 3 && (parent == "information" || parent == "Information") &&
            m_current_properties.exists(key)) {
            if (key == "version")
                throw xmlpp::parse_error("Duplicate savegame version");
            if (key == "level_engine_version")
                throw xmlpp::parse_error("Duplicate savegame level engine version");
        }
        m_current_properties[key] = value;
    }
    else if (name == "script_data_entry") {
        m_ignored_subtree_depth = depth;
        if (m_elements.size() != 5 || !In_Level_Script_Data(m_elements))
            return;

        std::string key;
        std::string type;
        std::string value;
        std::optional<std::string> encoded_key;
        std::optional<std::string> encoded_value;

        for (xmlpp::SaxParser::AttributeList::const_iterator iter = properties.begin(); iter != properties.end(); iter++) {
            xmlpp::SaxParser::Attribute attr = *iter;

            if (attr.name == "name")
                key = decode_sax_attribute(attr.value.raw());
            else if (attr.name == "name_base64")
                encoded_key = attr.value.raw();
            else if (attr.name == "type")
                type = attr.value;
            else if (attr.name == "value")
                value = decode_sax_attribute(attr.value.raw());
            else if (attr.name == "value_base64")
                encoded_value = attr.value.raw();
        }

        if (encoded_key) {
            auto decoded = Decode_Save_Base64(*encoded_key);
            if (!decoded)
                throw xmlpp::parse_error("Invalid encoded key in saved script state");
            key = std::move(*decoded);
        }
        if (encoded_value) {
            auto decoded = Decode_Save_Base64(*encoded_value);
            if (!decoded)
                throw xmlpp::parse_error("Invalid encoded value in saved script state");
            value = std::move(*decoded);
        }
        m_current_script_data[key] = std::make_pair(type, value);
    }
    else if (Is_Object_State_Element(name) || LevelLoader::Is_Object_Tag(name.raw())) {
        m_object_scopes.push_back({std::move(m_current_properties), nullptr, !Is_Object_State_Element(name)});
        m_current_properties.clear();
    }
    else if (depth != 1 && !root_record && name != "information" && name != "Information" &&
             name != "player" && name != "Player" && !level_container && !script_container) {
        // An unknown extension cannot supply or clear an enclosing record's properties.
        cerr << "Warning: Unknown savegame element '" << name << "'" << endl;
        m_ignored_subtree_depth = depth;
    }
}

void SavegameLoader::on_end_element(const Glib::ustring& name)
{
    const auto depth = m_elements.size();
    const bool level_script_data = name == "script_data" && depth == 4 &&
        In_Level_Script_Data(m_elements);
    m_elements.pop_back();
    if (m_ignored_subtree_depth) {
        if (*m_ignored_subtree_depth == depth)
            m_ignored_subtree_depth.reset();
        return;
    }

    // Ignore the root element
    if (name == "savegame" || name == "Savegame")
        return;

    if (name == "information" || name == "Information") {
        if (m_elements.size() != 1 || m_seen_information)
            throw xmlpp::parse_error("Unexpected information section in savegame");
        handle_information();
        m_seen_information = true;
    }
    else if (Is_Saved_Level(name))
        handle_level();
    else if (name == "objects_data")
        return; // don’t clear attributes
    else if (name == "spawned_objects")
        return; // don't clear attributes
    else if (name == "mruby_data")
        return; // idon't clear attributes for <level>
    else if (name == "script_data") {
        if (level_script_data)
            handle_script_data();
        return; // don't clear attributes for <level>
    }
    else if (Is_Object_State_Element(name) || LevelLoader::Is_Object_Tag(name.raw())) {
        const bool in_level = In_Saved_Level(m_elements);
        const bool in_spawned_objects = in_level && m_elements.size() >= 3 && m_elements[2] == "spawned_objects";
        if (Is_Object_State_Element(name)) {
            const bool authored = in_level && (m_elements.size() == 2 ||
                (m_elements.size() == 3 && m_elements[2] == "objects_data"));
            const bool spawned = in_spawned_objects && m_elements.size() == 4 &&
                m_object_scopes.size() == 2 && m_object_scopes.front().definition;
            if (authored) {
                if (auto state = read_level_object())
                    m_level_objects.push_back(std::move(state));
            }
            else if (spawned) {
                auto& definition = m_object_scopes.front();
                if (definition.state_seen)
                    throw xmlpp::parse_error("Duplicate runtime state for spawned object");
                definition.state_seen = true;
                definition.state = read_level_object();
            }
        }
        else if (in_spawned_objects && m_elements.size() == 3) {
            handle_level_spawned_object(name);
        }
        m_current_properties = std::move(m_object_scopes.back().parent_properties);
        m_object_scopes.pop_back();
        return;
    }
    else if (name == "player" || name == "Player") {
        if (m_elements.size() != 1 || m_seen_player)
            throw xmlpp::parse_error("Unexpected player section in savegame");
        handle_player();
        m_seen_player = true;
    }
    else if (name == "return")
        handle_return();
    else if (m_is_old_format && name == "Overworld_Data")
        handle_old_format_overworld_data();
    else if (Is_Saved_Overworld(name))
        handle_overworld();
    else if (name == "waypoint" || name == "Overworld_Level") {
        handle_overworld_waypoint();
        m_current_properties = std::move(m_waypoint_parent_properties);
        return;
    }
    else
        cerr << "Warning: Unknown savegame element '" << name << "'" << endl;

    m_current_properties.clear();
}

void SavegameLoader::handle_information()
{
    const auto version = SaveLevelObject::Read_Int(m_current_properties, "version");
    if (!version || *version < 0)
        throw xmlpp::parse_error("Invalid version in savegame");
    if (*version > SAVEGAME_VERSION)
        throw xmlpp::parse_error("Unsupported savegame version " + int_to_string(*version) +
                                 " (supported through " + int_to_string(SAVEGAME_VERSION) + ")");
    mp_save->m_version              = *version;
    if (m_current_properties.exists("level_engine_version")) {
        const auto engine = SaveLevelObject::Read_Int(m_current_properties, "level_engine_version");
        if (!engine || *engine < 0)
            throw xmlpp::parse_error("Invalid level engine version in savegame");
        if (*engine > level_engine_version)
            throw xmlpp::parse_error("Unsupported savegame level engine version " + int_to_string(*engine) +
                                     " (supported through " + int_to_string(level_engine_version) + ")");
        mp_save->m_level_engine_version = *engine;
    }
    const auto timestamp = m_current_properties.find("save_time");
    if (timestamp != m_current_properties.end()) {
        std::istringstream input(timestamp->second);
        input.imbue(std::locale::classic());
        auto& time = mp_save->m_save_time;
        if (!Read_Settings_Fields(input, time) || !(input >> std::ws).eof() ||
            time < 0 || !std::localtime(&time))
            throw xmlpp::parse_error("Invalid save timestamp");
    }
    mp_save->m_description          = m_current_properties["description"];
}

void SavegameLoader::handle_level()
{
    const auto& name = m_current_properties["level_name"];
    std::optional<SaveLevel::Snapshot> snapshot;
    if (m_current_properties.exists("level_source") ||
        m_current_properties.exists("source_filename") ||
        m_current_properties.exists("source_user_level")) {
        const auto& encoded_source = m_current_properties["level_source"];
        if (encoded_source.empty())
            throw xmlpp::parse_error("Missing embedded source for saved level '" + name + "'");
        auto source = Decode_Save_Base64(encoded_source);
        if (!source)
            throw xmlpp::parse_error("Invalid embedded source for saved level '" + name + "'");
        const auto& source_filename = m_current_properties["source_filename"];
        const auto filename = utf8_to_path(source_filename);
        if (filename != filename.filename() ||
            (filename.extension() != ".tsclvl" && filename.extension() != ".smclvl"))
            throw xmlpp::parse_error("Invalid level snapshot filename for saved level '" + name + "'");
        const auto origin = SaveLevelObject::Read_Int(m_current_properties, "source_user_level");
        if (m_current_properties.exists("source_user_level") && origin != 0 && origin != 1)
            throw xmlpp::parse_error("Invalid level snapshot origin for saved level '" + name + "'");
        const bool user_level = origin == 1;
        const bool duplicate_snapshot = std::any_of(mp_save->m_levels.begin(), mp_save->m_levels.end(),
            [&source_filename, user_level](const SaveLevel* level) {
                const auto& existing = level->Get_Snapshot();
                return existing && existing->user_level == user_level && existing->filename == source_filename;
            });
        if (duplicate_snapshot)
            throw xmlpp::parse_error("Duplicate level snapshot filename '" + source_filename + "' in savegame");
        snapshot = SaveLevel::Snapshot{source_filename, std::move(*source), user_level};
    }
    else {
        if (name.empty())
            throw xmlpp::parse_error("Missing name for saved level without embedded source");
        const bool duplicate_name = std::any_of(mp_save->m_levels.begin(), mp_save->m_levels.end(),
            [&name](const SaveLevel* level) {
                return !level->Get_Snapshot() && level->Get_Name() == name;
            });
        if (duplicate_name)
            throw xmlpp::parse_error("Duplicate saved level name '" + name + "'");
    }
    auto p_savelevel = std::make_unique<SaveLevel>(name, std::move(snapshot));
    if (m_current_properties.exists("removed_authored_objects")) {
        std::istringstream removed(m_current_properties["removed_authored_objects"]);
        removed.imbue(std::locale::classic());
        const auto read_index = [&removed](int& value) {
            std::string token;
            if (!(removed >> token))
                return false;
            const auto* end = token.data() + token.size();
            const auto parsed = std::from_chars(token.data(), end, value);
            return parsed.ec == std::errc{} && parsed.ptr == end && value > 0;
        };
        while (!(removed >> std::ws).eof()) {
            int tag, part;
            if (!read_index(tag) || !read_index(part))
                throw xmlpp::parse_error("Invalid removed object list for saved level '" + name + "'");
            p_savelevel->m_removed_authored_objects.emplace(tag, part);
        }
    }
    if (p_savelevel->Get_Snapshot()) {
        std::set<std::pair<int, int>> state_keys;
        for (const auto& state : m_level_objects) {
            if (!state->exists("authored_tag") && !state->exists("authored_part"))
                continue;
            const auto tag = state->Read_Int("authored_tag");
            const auto part = state->Read_Int("authored_part");
            if (!tag || !part || *tag <= 0 || *part <= 0)
                throw xmlpp::parse_error("Invalid authored object identity in saved level '" + name + "'");
            const auto key = std::make_pair(*tag, *part);
            if (p_savelevel->m_removed_authored_objects.count(key) || !state_keys.insert(key).second)
                throw xmlpp::parse_error("Conflicting authored object state in saved level '" + name + "'");
        }
    }
    if (m_current_properties.exists("player_posx") || m_current_properties.exists("player_posy")) {
        const auto x = SaveLevelObject::Read_Float(m_current_properties, "player_posx");
        const auto y = SaveLevelObject::Read_Float(m_current_properties, "player_posy");
        if (!x || !y)
            throw xmlpp::parse_error("Invalid active player position in saved level '" + p_savelevel->Get_Name() + "'");

        const bool has_active_level = std::any_of(mp_save->m_levels.begin(), mp_save->m_levels.end(),
            [](const SaveLevel* level) { return level->m_player_position.has_value(); });
        if (has_active_level)
            throw xmlpp::parse_error("Savegame contains more than one active level");

        p_savelevel->m_player_position.emplace(*x, *y);
    }

    if (m_current_properties.exists("flashlight_config")) {
        std::istringstream settings(m_current_properties["flashlight_config"]);
        settings.imbue(std::locale::classic());
        Level::FlashlightConfig config;
        if (Read_Settings_Fields(settings, config.capacity, config.range) && (settings >> std::ws).eof() &&
            config.capacity > 0 && config.capacity <= 3600000000LL &&
            std::isfinite(config.range) && config.range >= 1.0f && config.range <= 4096.0f)
            p_savelevel->m_flashlight_config = config;
    }

    if (m_current_properties.exists("runtime_settings"))
        p_savelevel->m_runtime_settings = Read_Runtime_Settings(m_current_properties["runtime_settings"]);

    /* Restore object lists. Note the lists in `p_savelevel' are
     * currently empty (it’s a new object) and hence swapping
     * with them consequently means clearing the swapping
     * partner. */
    // set level objects, clear object list for the next level
    p_savelevel->m_level_objects.swap(m_level_objects);
    // set level spawned objects, clear object list for the next level
    p_savelevel->m_spawned_definitions.swap(m_spawned_definitions);
    // Copy all storages into the savelevel object (there's one storage
    // per registerd save_load handler). Clear data list for next level.
    p_savelevel->m_script_datas.swap(m_script_datas);

    // Add this level to the list of levels for this
    // savegame.
    mp_save->m_levels.push_back(p_savelevel.get());
    p_savelevel.release();
}

void SavegameLoader::handle_script_data()
{
    // Place a copy of all the deserialised storage into the script
    // data list, then clear the working list for the next storage
    // (each save_load handler has its own storage).
    m_script_datas.push_back(m_current_script_data);
    m_current_script_data.clear();
}

std::unique_ptr<SaveLevelObject> SavegameLoader::read_level_object()
{
    auto p_object = std::make_unique<SaveLevelObject>();
    p_object->m_properties = std::move(m_current_properties);
    const auto type = p_object->Read_Int("type");
    if (!type || *type < TYPE_UNDEFINED)
        throw xmlpp::parse_error("Invalid saved level object type '" + p_object->Get_Value("type") + "'");
    if (*type == TYPE_UNDEFINED)
        return nullptr;

    p_object->m_type = *type;
    p_object->m_properties.erase("type");

    return p_object;
}

void SavegameLoader::handle_level_spawned_object(const Glib::ustring& name)
{
    m_spawned_definitions.push_back({name.raw(), std::move(m_current_properties), std::move(m_object_scopes.back().state)});
}

void SavegameLoader::handle_player()
{
    const auto read_counter = [this](const char* key, auto& value) {
        std::istringstream input(m_current_properties[key]);
        input.imbue(std::locale::classic());
        return Read_Settings_Fields(input, value) && (input >> std::ws).eof();
    };
    const auto read_hud_counter = [&](const char* key) {
        int value;
        if (read_counter(key, value))
            return value;

        // Older versions wrote negative HUD counters through unsigned save fields.
        unsigned int wrapped;
        if (m_current_properties[key].find('-') == std::string::npos && read_counter(key, wrapped) &&
            wrapped > static_cast<unsigned int>(std::numeric_limits<int>::max()))
            return -1 - static_cast<int>(std::numeric_limits<unsigned int>::max() - wrapped);
        throw xmlpp::parse_error(std::string("Invalid player counter '") + key + "' in savegame");
    };

    mp_save->m_lives = read_hud_counter("lives");
    mp_save->m_jewels = read_hud_counter("goldpieces");
    if (m_current_properties.exists("points") && !read_counter("points", mp_save->m_points))
        throw xmlpp::parse_error("Invalid player counter 'points' in savegame");
    if (m_current_properties.exists("course_clear_entry_points")) {
        long points;
        if (!read_counter("course_clear_entry_points", points))
            throw xmlpp::parse_error("Invalid player counter 'course_clear_entry_points' in savegame");
        mp_save->m_course_clear.entry_points = points;
        for (std::size_t i = 0; i < course_clear_ranks.size(); ++i) {
            const int threshold = m_current_properties.fetch<int>(Course_Clear_Threshold_Key(i), -1);
            mp_save->m_course_clear.thresholds[i] = threshold < 0 ? -1 : threshold;
        }
    }
    const auto read_player_form = [this](const char* key, int fallback) {
        if (!m_current_properties.exists(key))
            return fallback;
        const auto form = SaveLevelObject::Read_Int(m_current_properties, key);
        if (!form)
            throw xmlpp::parse_error("Invalid player form in savegame");
        return *form;
    };
    mp_save->m_player_type = read_player_form("type", ALEX_BIG);
    mp_save->m_player_type_temp_power = read_player_form("type_temp_power", ALEX_SMALL);
    mp_save->m_invincible = std::max(0.0f, SaveLevelObject::Read_Float(m_current_properties, "invincible").value_or(0.0f));
    mp_save->m_invincible_lemon = std::max(0.0f, SaveLevelObject::Read_Float(m_current_properties, "invincible_star").value_or(0.0f));
    // Pre-2.0 saves lacked a ghost timer. Give ghost Alex ten seconds to avoid
    // displaying the wrong color when loading one of those saves.
    const float ghost_default = mp_save->m_player_type == ALEX_GHOST ? speedfactor_fps * 10.0f : 0.0f;
    mp_save->m_ghost_time = std::max(0.0f, SaveLevelObject::Read_Float(m_current_properties, "ghost_time").value_or(ghost_default));
    // The ghost fade lasts at most three seconds and is converted to an integer when drawn.
    mp_save->m_ghost_time_mod = std::clamp(SaveLevelObject::Read_Float(m_current_properties, "ghost_time_mod").value_or(0.0f),
                                          0.0f, speedfactor_fps * 3.0f);
    mp_save->m_scuba_gear = SaveLevelObject::Read_Int(m_current_properties, "scuba_gear") == 1;
    mp_save->m_water_submerged = std::max(0.0f, SaveLevelObject::Read_Float(m_current_properties, "water_submerged").value_or(0.0f));
    mp_save->m_quicksand_submerged = std::max(0.0f, SaveLevelObject::Read_Float(m_current_properties, "quicksand_submerged").value_or(0.0f));
    const auto state = SaveLevelObject::Read_Int(m_current_properties, "state");
    if (!state)
        throw xmlpp::parse_error("Invalid player state in savegame");
    mp_save->m_player_state = *state;
    if (m_current_properties.exists("player_velx") || m_current_properties.exists("player_vely")) {
        const auto velx = SaveLevelObject::Read_Float(m_current_properties, "player_velx");
        const auto vely = SaveLevelObject::Read_Float(m_current_properties, "player_vely");
        if (!velx || !vely)
            throw xmlpp::parse_error("Invalid saved player velocity");
        mp_save->m_player_velocity.emplace(*velx, *vely);
    }
    if (m_current_properties.exists("player_on_ground")) {
        const auto grounded = SaveLevelObject::Read_Int(m_current_properties, "player_on_ground");
        if (grounded != 0 && grounded != 1)
            throw xmlpp::parse_error("Invalid saved player ground contact");
        mp_save->m_player_on_ground = grounded == 1;
    }
    if (const auto blocked = m_current_properties.find("blocked_warp_exits"); blocked != m_current_properties.end()) {
        std::istringstream input(blocked->second);
        input.imbue(std::locale::classic());
        std::string token;
        while (input >> token) {
            int uid;
            const auto* end = token.data() + token.size();
            const auto parsed = std::from_chars(token.data(), end, uid);
            if (parsed.ec != std::errc{} || parsed.ptr != end || uid < 0)
                throw xmlpp::parse_error("Invalid saved blocked warp exit");
            mp_save->m_blocked_warp_exits.push_back(uid);
        }
    }
    if (m_current_properties.exists("player_gravity")) {
        const auto gravity = SaveLevelObject::Read_Int(m_current_properties, "player_gravity");
        if (gravity != DIR_DOWN && gravity != DIR_UP && gravity != DIR_LEFT && gravity != DIR_RIGHT)
            throw xmlpp::parse_error("Invalid saved player gravity direction");
        mp_save->m_player_gravity = static_cast<ObjectDirection>(*gravity);
    }
    if (m_current_properties.exists("player_gravity_tuning")) {
        std::istringstream input(m_current_properties["player_gravity_tuning"]);
        input.imbue(std::locale::classic());
        float scale;
        float terminal_velocity;
        bool parachute;
        if (!Read_Settings_Fields(input, scale, terminal_velocity, parachute) || !(input >> std::ws).eof() ||
            !std::isfinite(scale) || scale < 0.0f || !std::isfinite(terminal_velocity))
            throw xmlpp::parse_error("Invalid saved player gravity tuning");
        mp_save->m_player_gravity_tuning = Save::PlayerGravityTuning{scale, terminal_velocity, parachute};
    }
    if (m_current_properties.exists("player_direction")) {
        const auto direction = SaveLevelObject::Read_Int(m_current_properties, "player_direction");
        if (direction != DIR_LEFT && direction != DIR_RIGHT)
            throw xmlpp::parse_error("Invalid saved player facing direction");
        mp_save->m_player_direction = static_cast<ObjectDirection>(*direction);
    }
    if (!m_current_properties.exists("itembox_item"))
        throw xmlpp::parse_error("Missing item box type in savegame");
    mp_save->m_itembox_item = SaveLevelObject::Read_Int(m_current_properties, "itembox_item").value_or(-1);
    mp_save->m_player_cinematic_pose = SavedCinematicPose::Read(m_current_properties);

    // New in V.11
    const auto level_time = m_current_properties.find("level_time");
    if (level_time != m_current_properties.end() &&
        (level_time->second.find('-') != std::string::npos ||
         !read_counter("level_time", mp_save->m_level_time)))
        throw xmlpp::parse_error("Invalid level time in savegame");

    // See handle_old_format_overworld_data() for the old format handler
    if (!m_is_old_format) {
        mp_save->m_overworld_active = m_current_properties["overworld_active"];
        mp_save->m_overworld_active_id = m_current_properties.fetch<std::string>("overworld_active_id", "");
        mp_save->m_overworld_current_waypoint = Read_Overworld_Waypoint_Index(m_current_properties, "overworld_current_waypoint");
        if (m_current_properties.exists("overworld_waypoint_destination")) {
            mp_save->m_overworld_waypoint = SavedWaypointReference{
                m_current_properties["overworld_waypoint_destination"],
                Read_Optional_Waypoint_UID(m_current_properties, "overworld_waypoint_uid")
            };
        }
    }
}

void SavegameLoader::handle_return()
{
    SavePlayerReturnEntry e(m_current_properties["level"], m_current_properties["entry"]);

    mp_save->m_return_entries.push_back(e);
}

// Handles savegame format V.10 and lower. See also format check
// in handle_player().
void SavegameLoader::handle_old_format_overworld_data()
{
    if (m_seen_legacy_overworld)
        throw xmlpp::parse_error("Duplicate legacy overworld section");
    m_seen_legacy_overworld = true;

    mp_save->m_overworld_active = m_current_properties["active"];
    mp_save->m_overworld_current_waypoint = Read_Overworld_Waypoint_Index(m_current_properties, "current_waypoint");
}

void SavegameLoader::handle_overworld()
{
    auto* p_saveoverworld = new SaveOverworld();
    p_saveoverworld->m_name = m_current_properties["name"];
    p_saveoverworld->m_world_id = m_current_properties.fetch<std::string>("world_id", "");
    p_saveoverworld->m_waypoints.swap(m_waypoints); // Clears m_waypoints for the next overworld
    // save
    mp_save->m_overworlds.push_back(p_saveoverworld);
}

void SavegameLoader::handle_overworld_waypoint()
{
    auto p_waypoint = std::make_unique<SaveOverworldWaypoint>();

    // destination ( level_name and world_name is pre V.0.99.6 )
    if (m_current_properties.exists("world_name"))
        p_waypoint->m_reference.destination = m_current_properties["world_name"];
    else if (m_current_properties.exists("level_name"))
        p_waypoint->m_reference.destination = m_current_properties["level_name"];
    else // default
        p_waypoint->m_reference.destination = m_current_properties["destination"];

    if (!m_current_properties.exists("access"))
        throw XmlKeyDoesNotExist("access");
    const auto access = SaveLevelObject::Read_Int(m_current_properties, "access");
    if (access != 0 && access != 1)
        throw xmlpp::parse_error("Invalid saved waypoint access flag");
    p_waypoint->m_access = access == 1;
    p_waypoint->m_reference.uid = Read_Optional_Waypoint_UID(m_current_properties, "waypoint_uid");

    // Since 2.1.0: alternate path lock state
    for (std::size_t i = 0; i < MAX_WAYPOINT_EXITS; ++i) {
        const auto key = "waypoint_exit_" + std::to_string(i) + "_locked";
        if (!m_current_properties.exists(key))
            continue;

        const auto value = SaveLevelObject::Read_Int(m_current_properties, key);
        if (value != 0 && value != 1)
            throw xmlpp::parse_error("Invalid saved waypoint exit lock");
        p_waypoint->m_exit_locks.emplace(i, value == 1);
    }

    m_waypoints.push_back(p_waypoint.get());
    p_waypoint.release();
}
