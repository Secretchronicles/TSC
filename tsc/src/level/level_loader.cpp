/***************************************************************************
 * level_loader.cpp - loading level XML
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

#include <cassert>
#include <charconv>
#include <cmath>
#include <locale>
#include <limits>
#include <boost/filesystem/fstream.hpp>
#include <libxml++/exceptions/parse_error.h>
#include <libxml++/parsers/domparser.h>
#include <libxml/tree.h>
#include <optional>
#include <sstream>
#include <unordered_map>

#include "../core/errors.hpp"
#include "../enemies/enemy.hpp"
#include "../enemies/thromp.hpp"
#include "../objects/path.hpp"
#include "level_loader.hpp"
#include "object_factory.hpp"
#include "level_player.hpp"
#include "../objects/moving_platform.hpp"
#include "../objects/level_exit.hpp"
#include "../video/animation.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/property_helper.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "level_background.hpp"
#include "../core/game_core.hpp"
#include "../core/global_basic.hpp"

using namespace TSC;

using namespace std;

namespace {

int Read_Engine_Version(const XmlAttributes& properties, const fs::path& filename)
{
    const auto value = properties.find("engine_version");
    if (value == properties.end())
        return 0;
    const auto& text = value->second;

    // Support V1.7 and lower which used a fractional version number.
    std::istringstream parser(text);
    parser.imbue(std::locale::classic());
    float version;
    const auto name = path_to_utf8(filename);
    if (!(parser >> version) || !(parser >> std::ws).eof() || !std::isfinite(version) || version < 0.0f)
        throw InvalidLevelError("Invalid level engine version in " + name);

    if (version < 3.0f)
        return static_cast<int>(version * 10.0f);

    // Read modern versions as integers so rounding cannot hide a fractional value.
    std::istringstream integer_parser(text);
    integer_parser.imbue(std::locale::classic());
    int integer_version;
    if (!(integer_parser >> integer_version) || !(integer_parser >> std::ws).eof())
        throw InvalidLevelError("Invalid level engine version in " + name);
    if (integer_version > level_engine_version) {
        throw InvalidLevelError("Level " + name + " requires engine version " + text +
                                " (supported through " + int_to_string(level_engine_version) + ")");
    }
    return integer_version;
}

void Upgrade_Box_Properties(XmlAttributes& attributes)
{
    const auto type = attributes.fetch<std::string>("type", "");
    if (type == "gold") {
        // Update old values
        attributes["type"]      = "bonus";
        attributes["animation"] = "Default";
        attributes["item"]      = int_to_string(TYPE_JEWEL);

        // Renamed old values
        if (attributes.exists("color")) {
            attributes["gold_color"] = attributes["color"];
            attributes.erase("color");
        }
    }
    else if (type == "empty" || type == "invisible") {
        if (type == "invisible")
            attributes["invisible"] = "1";
        attributes["type"] = "bonus";
        attributes["item"] = "0";
    }
}

void Upgrade_Enemy_Properties(XmlAttributes& attributes, int engine_version)
{
    const auto type = attributes.fetch<std::string>("type", "");

    // The Army name replaced Turtle without a level format change.
    if (type == "turtle")
        attributes["type"] = "army";
    else if (type == "turtleboss")
        attributes["type"] = "armyboss";

    // if V.1.5 and lower
    if (engine_version < 26) {
        // change gumba to furball
        if (type == "gumba") {
            attributes["type"] = "furball";
            // fix color : red was used in pre 1.0 but later became blue
            if (attributes.exists("color") && attributes["color"] == "red")
                attributes["color"] = "blue";
        }

        // change rex to krush
        else if (type == "rex") {
            attributes["type"] = "krush";
        }
    } // engine_version < 26

    // if V.1.7 and lower
    if (engine_version < 29) {
        if (type == "jpiranha") {
            attributes["type"] = "flyon";

            // change image dir
            if (attributes.exists("image_dir")) {
                std::string img_dir = attributes["image_dir"];
                std::string::size_type pos = img_dir.find("jpiranha");

                // change if found
                if (pos != std::string::npos) {
                    img_dir.replace(pos, 8, "flyon");
                    attributes["image_dir"] = img_dir;
                }
            }
        }
    } // engine_version < 29

    // Before format 27, Army Boss used the old name for its shell duration.
    if (engine_version < 27 && (type == "armyboss" || type == "turtleboss")) {
        const auto duration = attributes.find("max_downgrade_time");
        if (duration != attributes.end()) {
            attributes["shell_time"] = duration->second;
            attributes.erase(duration);
        }
    }
}

float Upgrade_Player_Start_Y(float y, int engine_version)
{
    y = XmlAttributes::Upgrade_Level_Y(y, engine_version);
    // Early releases also used player-specific spawn offsets.
    if (engine_version <= 10)
        y += 58.0f;
    else if (engine_version <= 20)
        y -= 48.0f;
    return y;
}

std::string Serialize_Level_Position(float position)
{
    std::ostringstream result;
    result.imbue(std::locale::classic());
    result.precision(std::numeric_limits<float>::max_digits10);
    result << position;
    return result.str();
}

template<class Upgrade>
void Upgrade_Object_Properties(xmlpp::Element* object, Upgrade upgrade)
{
    XmlAttributes properties;
    std::map<std::string, std::vector<xmlpp::Element*>> nodes;
    for (auto* child : object->find("property|Property")) {
        auto* property = static_cast<xmlpp::Element*>(child);
        const std::string name = property->get_attribute_value("name");
        properties[name] = property->get_attribute_value("value");
        nodes[name].push_back(property);
    }

    auto upgraded = properties;
    upgrade(upgraded);
    for (const auto& [name, entries] : nodes) {
        const auto value = upgraded.find(name);
        if (value == upgraded.end()) {
            for (auto* entry : entries) {
#ifdef USE_LIBXMLPP3
                xmlpp::Node::remove_node(entry);
#else
                object->remove_child(entry);
#endif
            }
        }
        else if (value->second != properties.at(name)) {
            entries.back()->set_attribute("value", value->second);
        }
    }
    for (const auto& [name, value] : upgraded) {
        if (nodes.count(name) == 0)
            Add_Property(object, name, value);
    }
}

} // namespace

LevelLoader::LevelLoader(std::function<void()> progress)
    : xmlpp::SaxParser(), m_progress(std::move(progress))
{
    m_in_script_tag = false;
}

LevelLoader::~LevelLoader() = default;

std::unique_ptr<Level> LevelLoader::Take_Level()
{
    return std::move(mp_level);
}

/***************************************
 * SAX parser callbacks
 ***************************************/

void LevelLoader::parse_file(boost::filesystem::path filename, Source* source)
{
    auto parsed = Read_Source(filename);
    Load_Source(filename, parsed);
    if (source)
        *source = std::move(parsed);
}

void LevelLoader::Parse_Text(const boost::filesystem::path& filename, const std::string& xml, Source* source)
{
    auto parsed = Parse_Source(filename, xml);
    Load_Source(filename, parsed);
    if (source)
        *source = std::move(parsed);
}

LevelLoader::Source LevelLoader::Read_Source(const boost::filesystem::path& filename)
{
    boost::system::error_code status_error;
    if (!fs::is_regular_file(filename, status_error))
        throw InvalidLevelError("Cannot read level: " + path_to_utf8(filename));

    boost::filesystem::ifstream input(filename, std::ios::binary);
    if (!input)
        throw InvalidLevelError("Cannot read level: " + path_to_utf8(filename));
    std::ostringstream bytes;
    bytes << input.rdbuf();
    if (input.bad() || !bytes)
        throw InvalidLevelError("Cannot read level: " + path_to_utf8(filename));
    return Parse_Source(filename, bytes.str());
}

std::string LevelLoader::Upgrade_Level_XML(const boost::filesystem::path& filename)
{
    constexpr int target_version = 48;
    const auto source = Read_Source(filename);
    if (source.engine_version > target_version)
        throw InvalidLevelError("Level conversion supports through engine version 48");

    xmlpp::DomParser parser;
    parser.parse_memory(source.xml);
    auto* document = parser.get_document();
    auto* root = document->get_root_node();
    const auto versions = root->find("information/*[(self::property or self::Property) and @name='engine_version']");
    if (versions.size() > 1)
        throw InvalidLevelError("Expected at most one engine version property in the level information");

    std::optional<fs::path> pixmaps;
    const auto normalize_artwork_path = [&](XmlAttributes& attributes, const char* key) {
        const auto entry = attributes.find(key);
        if (entry == attributes.end())
            return;
        const auto artwork = utf8_to_path(entry->second);
        if (!artwork.is_absolute()) {
            if (artwork.has_root_path())
                throw InvalidLevelError("Use a full path for drive-relative legacy artwork");
            return;
        }

        // External artwork never participates in the bundled artwork renames.
        if (!pixmaps) {
            const auto directory = pResource_Manager ? pResource_Manager->Get_Game_Pixmaps_Directory()
                                                     : ResourceManager().Get_Game_Pixmaps_Directory();
            pixmaps = fs::absolute(directory).lexically_normal();
        }
        const auto relative = artwork.lexically_normal().lexically_relative(*pixmaps);
        if (relative == ".")
            throw InvalidLevelError("Legacy artwork path must name a file");
        if (!relative.empty() && *relative.begin() != "..")
            entry->second = path_to_utf8(relative.generic_path());
    };

    if (source.engine_version < 35) {
        for (auto* node : root->find("settings")) {
            Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), [&](XmlAttributes& attributes) {
                attributes.Upgrade_Level_Y_Property(source.engine_version, "cam_limit_h");
            });
        }
        for (auto* node : root->find("player")) {
            Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), [&](XmlAttributes& attributes) {
                const auto y = attributes.fetch<float>("posy", LevelPlayer::m_default_pos_y);
                attributes["posy"] = Serialize_Level_Position(Upgrade_Player_Start_Y(y, source.engine_version));
            });
        }
        // Only these object factories use the old level origin.
        for (auto* node : root->find("sprite|enemy|item|powerup|box|path|level_entry|levelexit|"
                                    "enemystopper|moving_platform|falling_platform|sound")) {
            Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), [&](XmlAttributes& attributes) {
                attributes.Upgrade_Level_Y_Property(source.engine_version);
            });
        }
    }

    for (auto* node : root->find("box"))
        Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), Upgrade_Box_Properties);

    for (auto* node : root->find("settings")) {
        Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), [](XmlAttributes& attributes) {
            attributes.Normalize_Relative_Asset_Path("lvl_music", GAME_MUSIC_DIR);
        });
    }
    for (auto* node : root->find("sound")) {
        Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), [](XmlAttributes& attributes) {
            attributes.Normalize_Relative_Asset_Path("file", GAME_SOUNDS_DIR);
        });
    }

    for (auto* node : root->find("path"))
        Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), Path::Normalize_Segment_Sound_Paths);

    for (auto* node : root->find("background|sprite")) {
        Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), [](XmlAttributes& attributes) {
            attributes.Normalize_Relative_Asset_Path("image");
        });
    }

    if (source.engine_version < 47) {
        for (auto* node : root->find("sprite")) {
            std::vector<XmlAttributes> copies;
            Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), [&](XmlAttributes& attributes) {
                normalize_artwork_path(attributes, "image");
                const auto image_name = attributes.fetch<std::string>("image", "");
                const auto pipe_offset = Sprite::Legacy_Pipe_Offset(utf8_to_path(image_name), source.engine_version);
                if (pipe_offset.m_x != 0.0f)
                    attributes["posx"] = Serialize_Level_Position(attributes.fetch<float>("posx", 0.0f) + pipe_offset.m_x);
                if (pipe_offset.m_y != 0.0f)
                    attributes["posy"] = Serialize_Level_Position(attributes.fetch<float>("posy", 0.0f) + pipe_offset.m_y);
                Sprite::Upgrade_Artwork_Paths(attributes, source.engine_version);
                if (source.engine_version >= 32)
                    return;

                auto artwork = utf8_to_path(attributes.fetch<std::string>("image", ""));
                if (artwork.extension() == ".settings")
                    artwork.replace_extension(".png");
                if (source.engine_version < 23) {
                    const auto offset = Sprite::Legacy_Terrain_Y_Offset(artwork);
                    if (offset != 0.0f) {
                        const auto y = attributes.fetch<float>("posy", 0.0f);
                        attributes["posy"] = Serialize_Level_Position(y + offset);
                    }
                }
                const auto image = path_to_utf8(artwork);
                const auto x = attributes.fetch<float>("posx", 0.0f);
                const bool left = image == "ground/green_1/slider/1/brown/left.png";
                const bool right = image == "ground/green_1/slider/1/brown/right.png";
                if (left || right) {
                    copies.emplace_back();
                    copies.back()["image"] = "ground/green_1/slider/1/brown/middle.png";
                    copies.back()["posx"] = Serialize_Level_Position(left ? x + 18.0f : x);
                    if (right)
                        attributes["posx"] = Serialize_Level_Position(x + 18.0f);
                }
                else if (source.engine_version < 31) {
                    for (const auto& [tile, position] : Sprite::Legacy_Jungle_Slope_Tiles(artwork, x)) {
                        copies.emplace_back();
                        copies.back()["image"] = tile;
                        copies.back()["posx"] = Serialize_Level_Position(position);
                    }
                }
                if (copies.empty())
                    return;

                // Match the loader's copies, including the authored UID on the first tile.
                for (auto& copy : copies) {
                    for (const auto* key : {"posy", "type", "conveyor_speed", "tile_rotation", "editor_group"}) {
                        const auto value = attributes.find(key);
                        if (value != attributes.end())
                            copy.emplace(key, value->second);
                    }
                }
                const auto uid = attributes.find("uid");
                if (uid != attributes.end()) {
                    copies.front().emplace(*uid);
                    attributes.erase(uid);
                }
            });
            for (const auto& copy : copies) {
#ifdef USE_LIBXMLPP3
                auto* tile = root->add_child_element("sprite");
#else
                auto* tile = root->add_child("sprite");
#endif
                for (const auto& [name, value] : copy)
                    Add_Property(tile, name, value);
                xmlUnlinkNode(tile->cobj());
                xmlAddPrevSibling(node->cobj(), tile->cobj());
            }
        }
    }

    for (auto* node : root->find("enemy")) {
        Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), [&](XmlAttributes& attributes) {
            Upgrade_Enemy_Properties(attributes, source.engine_version);
            if (source.engine_version < 25 && attributes.fetch<std::string>("type", "") == "thromp") {
                const auto distance = Thromp::Upgrade_Legacy_Max_Distance(attributes);
                if (static_cast<double>(distance) > std::numeric_limits<int>::max())
                    throw InvalidLevelError("Legacy Thromp distance exceeds the current integer range");
                attributes["max_distance"] = int_to_string(static_cast<int>(distance));
            }
        });
    }

    // The runtime treats both names as the same object factory.
    for (auto* node : root->find("powerup"))
        node->set_name("item");

    for (auto* node : root->find("moving_platform|falling_platform")) {
        Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), [&](XmlAttributes& attributes) {
            if (source.engine_version < 32) {
                for (const auto* key : {"image_top_left", "image_top_middle", "image_top_right"})
                    normalize_artwork_path(attributes, key);
            }
            MovingPlatform::Upgrade_Artwork_Paths(attributes, source.engine_version);
        });
    }

    for (auto* node : root->find("falling_platform")) {
        auto* platform = static_cast<xmlpp::Element*>(node);
        Upgrade_Object_Properties(platform, MovingPlatform::Upgrade_Falling_Platform);
        platform->set_name("moving_platform");
    }

    for (auto* node : root->find("particle_emitter")) {
        Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), [&](XmlAttributes& attributes) {
            ParticleEmitter::Upgrade_Emitter_Geometry(attributes, source.engine_version);
            if (source.engine_version < 37)
                normalize_artwork_path(attributes, "file");
            ParticleEmitter::Upgrade_Artwork_Paths(attributes, source.engine_version, false);
        });
    }

    for (auto* node : root->find("global_effect")) {
        auto* effect = static_cast<xmlpp::Element*>(node);
        Upgrade_Object_Properties(effect, [&](XmlAttributes& attributes) {
            if (source.engine_version < 37) {
                normalize_artwork_path(attributes, attributes.exists("particle_image") ? "particle_image" : "image");
            }
            ParticleEmitter::Upgrade_Global_Effect(attributes, source.engine_version);
        });
        effect->set_name("particle_emitter");
    }

    if (source.engine_version < 36) {
        for (auto* node : root->find("levelexit")) {
            Upgrade_Object_Properties(static_cast<xmlpp::Element*>(node), [&](XmlAttributes& attributes) {
                LevelExit::Upgrade_Camera_Motion(attributes, source.engine_version);
            });
        }
    }

    if (versions.empty()) {
        auto sections = root->find("information");
        xmlpp::Element* information;
        if (sections.empty()) {
#ifdef USE_LIBXMLPP3
            information = root->add_child_element("information");
#else
            information = root->add_child("information");
#endif
        }
        else {
            information = static_cast<xmlpp::Element*>(sections.front());
        }
        Add_Property(information, "engine_version", target_version);
    }
    else {
        static_cast<xmlpp::Element*>(versions.front())->set_attribute("value", int_to_string(target_version));
    }
    return document->write_to_string();
}

LevelLoader::Source LevelLoader::Parse_Source(const boost::filesystem::path& filename, std::string xml)
{
    Source source;
    LevelLoader reader;
    reader.m_levelfile = filename;
    reader.m_recorded_source = &source;
    std::istringstream input(xml);
    try {
        reader.parse_stream(input);
    }
    catch (const xmlpp::parse_error& error) {
        throw InvalidLevelError("Malformed level XML in " + path_to_utf8(filename) + ": " + error.what());
    }
    source.xml = std::move(xml);
    return source;
}

void LevelLoader::Refresh_Authored_Object_Keys(Level& level, const boost::filesystem::path& filename)
{
    const auto source = Parse_Source(filename, level.m_authored_source);
    auto& sprites = level.m_sprite_manager->objects;
    level.m_authored_object_keys.clear();

    SpriteList authored;
    for (auto* sprite : sprites) {
        sprite->m_authored_tag = 0;
        sprite->m_authored_part = 0;
        sprite->m_authored_uid = 0;
        if (!sprite->m_spawned && !sprite->m_auto_destroy)
            authored.push_back(sprite);
    }

    // The writer emits live objects in this order, including repeated UIDs.
    auto sprite = authored.begin();
    for (size_t index = 0; index < source.tags.size(); ++index) {
        const auto& tag = source.tags[index];
        if (!Is_Object_Tag(tag.name))
            continue;

        const auto uid = tag.properties.find("uid");
        if (sprite == authored.end() || uid == tag.properties.end() ||
            (*sprite)->m_uid != string_to_int(uid->second))
            break;

        (*sprite)->m_authored_uid = (*sprite)->m_uid;
        (*sprite)->m_authored_tag = static_cast<int>(index + 1);
        (*sprite)->m_authored_part = 1;
        level.m_authored_object_keys.emplace((*sprite)->m_authored_tag, (*sprite)->m_authored_part);
        ++sprite;
    }
}

void LevelLoader::Load_Source(boost::filesystem::path filename, const Source& source)
{
    if (mp_level)
        throw RestartedXmlParserError();

    m_levelfile = filename;
    mp_level = std::make_unique<Level>();
    // Resolve the format before creating any objects, regardless of XML tag order.
    mp_level->Set_File_Information(source.engine_version, 0);
    // Reserve authored IDs before assigning IDs to objects without one.
    std::set<int> reserved_uids;
    for (const auto& tag : source.tags) {
        const auto uid = tag.properties.find("uid");
        if (uid == tag.properties.end() || !Is_Object_Tag(tag.name))
            continue;
        const int value = string_to_int(uid->second);
        if (value > 0)
            reserved_uids.insert(value);
    }
    auto& sprites = *mp_level->m_sprite_manager;
    sprites.Reserve_Loaded_UIDs(std::move(reserved_uids));

    m_authored_tag = 0;
    for (const auto& tag : source.tags) {
        ++m_authored_tag;
        m_current_properties = tag.properties;
        Apply_Tag(tag.name);
    }
    sprites.Clear_Loaded_UID_Reservations();

    mp_level->Set_Resolved_Filename(m_levelfile);
    mp_level->Set_Script(source.script);
    mp_level->m_authored_source = source.xml;
}

void LevelLoader::on_start_element(const Glib::ustring& name, const xmlpp::SaxParser::AttributeList& properties)
{
    ++m_xml_depth;
    if (m_xml_depth == 1) {
        if (name != "level" && name != "Level")
            throw InvalidLevelError("Expected a level XML document: " + path_to_utf8(m_levelfile));
        return;
    }
    if (m_xml_depth == 2)
        m_reading_information = name == "information";

    // A property's owner is a direct child of the level, as in the converter.
    if (m_xml_depth == 3 && (name == "property" || name == "Property")) {
        std::string key;
        std::string value;

        /* Collect all the <property> elements for the surrounding
         * mayor element (like <settings> or <sprite>). When the
         * surrounding element is closed, the results are handled
         * in on_end_element(). */
        for (xmlpp::SaxParser::AttributeList::const_iterator iter = properties.begin(); iter != properties.end(); iter++) {
            xmlpp::SaxParser::Attribute attr = *iter;

            if (attr.name == "name")
                key = decode_sax_attribute(attr.value.raw());
            else if (attr.name == "value")
                value = decode_sax_attribute(attr.value.raw());
        }

        if (m_reading_information && key == "engine_version" && m_current_properties.exists(key))
            throw InvalidLevelError("Duplicate engine version in " + path_to_utf8(m_levelfile));

        m_current_properties[key] = value;
    }
    else if (m_xml_depth == 2 && name == "script") {
        // Indicate a script tag has opened, so we can retrieve
        // its and only its text.
        m_in_script_tag = true;
    }
}

void LevelLoader::on_end_element(const Glib::ustring& name)
{
    // Only direct children can contribute top-level settings or objects.
    if (m_xml_depth-- != 2 || name == "property" || name == "Property")
        return;

    if (name == "information") {
        if (m_seen_information)
            throw InvalidLevelError("Duplicate level information in " + path_to_utf8(m_levelfile));
        m_seen_information = true;
        m_recorded_source->engine_version = Read_Engine_Version(m_current_properties, m_levelfile);
    }
    if (name != "script")
        m_recorded_source->tags.push_back({name, std::move(m_current_properties)});
    if (name == "script")
        m_in_script_tag = false;
    m_current_properties.clear();
}

void LevelLoader::Apply_Tag(const std::string& name)
{
    // Now for the real, cumbersome parsing process
    if (name == "information")
        Parse_Tag_Information();
    else if (name == "settings")
        Parse_Tag_Settings();
    else if (name == "background")
        Parse_Tag_Background();
    else if (name == "player")
        Parse_Tag_Player();
    else if (Level::Is_Level_Object_Element(name))
        Parse_Level_Object_Tag(name);
    else
        cerr << "Warning: Unknown XML tag '" << name << "'on level parsing." << endl;

    // Everything handled, so we can now safely clear the
    // collected <property> element values for the next
    // tag.
    m_current_properties.clear();
    if (m_progress) {
        m_progress();
    }
}

void LevelLoader::on_characters(const Glib::ustring& text)
{
    /* If we’re currently in the <script> tag, read its
     * text (may be called multiple times for each token,
     * so append rather then set directly). */
    if (m_in_script_tag && m_xml_depth == 2)
        m_recorded_source->script.append(text);
}

void LevelLoader::on_cdata_block(const Glib::ustring& text)
{
    on_characters(text);
}

/***************************************
 * Parsers for mayor XML tags
 ***************************************/

void LevelLoader::Parse_Tag_Information()
{
    mp_level->Set_File_Information(mp_level->Get_Engine_Version(), string_to_int64(m_current_properties["save_time"]));
}

void LevelLoader::Parse_Tag_Settings()
{
    // If V1.9 and lower: Move Y coordinate bottom to 0
    m_current_properties.Upgrade_Level_Y_Property(mp_level->Get_Engine_Version(), "cam_limit_h");

    mp_level->Set_Author(m_current_properties["lvl_author"]);
    mp_level->Set_Version(m_current_properties["lvl_version"]);
    mp_level->Set_Difficulty(string_to_int(m_current_properties["lvl_difficulty"]));
    mp_level->Set_Description(xml_string_to_string(m_current_properties["lvl_description"]));
    m_current_properties.Normalize_Relative_Asset_Path("lvl_music", GAME_MUSIC_DIR);
    mp_level->Set_Music(utf8_to_path(m_current_properties["lvl_music"]));
    mp_level->Set_Authored_Ambient_Light(m_current_properties.fetch<float>("lvl_ambient_light", 1.0f));
    mp_level->Set_Authored_Sun_Light(m_current_properties.fetch<float>("lvl_sun_angle", 45.0f),
        m_current_properties.fetch<float>("lvl_sun_strength", 0.0f));
    const auto volume = m_current_properties.fetch<std::string>("lvl_music_volume", "100");
    int percent = 100;
    const auto parsed_volume = std::from_chars(volume.data(), volume.data() + volume.size(), percent);
    mp_level->Set_Music_Volume(
        parsed_volume.ec == std::errc{} && parsed_volume.ptr == volume.data() + volume.size() ? percent : 100);
    mp_level->Set_Land_Type(Get_Level_Land_Type_Id(m_current_properties["lvl_land_type"]));

    mp_level->Set_Fixed_Camera_Horizontal_Velocity(string_to_float(m_current_properties["cam_fixed_hor_vel"]));

    mp_level->Set_Camera_Limits(GLRect(string_to_float(m_current_properties["cam_limit_x"]),
                                      string_to_float(m_current_properties["cam_limit_y"]),
                                      string_to_float(m_current_properties["cam_limit_w"]),
                                      string_to_float(m_current_properties["cam_limit_h"])));

    for (std::size_t i = 0; i < course_clear_ranks.size(); ++i) {
        const int threshold = m_current_properties.fetch<int>(Course_Clear_Threshold_Key(i), -1);
        mp_level->Set_Course_Clear_Threshold(i, threshold);
    }
    mp_level->Set_Unload_After_Exit(static_cast<bool>(string_to_int(m_current_properties["unload_after_exit"])));
}

void LevelLoader::Parse_Tag_Background()
{
    BackgroundType bg_type = static_cast<BackgroundType>(string_to_int(m_current_properties["type"]));

    // Use gradient background
    if (bg_type == BG_GR_HOR || bg_type == BG_GR_VER)
        mp_level->m_background_manager->Get_Pointer(0)->Load_From_Attributes(m_current_properties);
    else // default background
        mp_level->m_background_manager->Add(new Background(m_current_properties, mp_level->m_sprite_manager));
}

void LevelLoader::Parse_Tag_Player()
{
    // Defaults
    GLPoint start(LevelPlayer::m_default_pos_x, LevelPlayer::m_default_pos_y);

    if (m_current_properties.count("posx"))
        start.m_x = string_to_float(m_current_properties["posx"]);
    if (m_current_properties.count("posy"))
        start.m_y = string_to_float(m_current_properties["posy"]);

    start.m_y = Upgrade_Player_Start_Y(start.m_y, mp_level->Get_Engine_Version());

    // direction, set to default if invalid
    const auto direction = Get_Direction_Id(m_current_properties["direction"]);
    mp_level->Set_Player_Start(start, direction == DIR_LEFT ? DIR_LEFT : DIR_RIGHT);
}

void LevelLoader::Parse_Level_Object_Tag(const std::string& name)
{
    // create sprite
    std::vector<Sprite*> sprites = Create_Level_Objects_From_XML_Tag(name, m_current_properties, mp_level->Get_Engine_Version(), mp_level->m_sprite_manager);

    // valid
    if (sprites.size() > 0) {
        /* If a static UID has been set, assign it to the sprite. -1
         * (Sprite’s default) means "no UID set" and instructs
         * SpriteManager to assign a new, free one to the
         * object. Authored IDs were reserved before allocating implicit IDs. */
        if (m_current_properties.count("uid")) {
            auto* sprite = sprites.front();
            sprite->m_uid = string_to_int(m_current_properties["uid"]);
            sprite->m_authored_uid = sprite->m_uid;
        }

        int part = 0;
        for (auto* sprite : sprites) {
            sprite->m_authored_tag = m_authored_tag;
            sprite->m_authored_part = ++part;
            mp_level->m_sprite_manager->Add_Loaded(sprite);
        }
    }
}

namespace {

using ObjectFactories = std::unordered_map<std::string, std::unordered_map<std::string, LevelObjectFactory>>;

ObjectFactories& Registered_Objects()
{
    static ObjectFactories factories;
    return factories;
}

// Older level files use "powerup" for the same entries as "item".
const std::string& Object_Tag(const std::string& name)
{
    static const std::string item = "item";
    return name == "powerup" ? item : name;
}

void Normalize_Item(XmlAttributes& attributes, int engine_version)
{
    // if V.1.9 and lower : move y coordinate bottom to 0
    attributes.Upgrade_Level_Y_Property(engine_version);
}

} // namespace

bool TSC::Register_Level_Object(const char* tag, const char* type, LevelObjectFactory create)
{
    const auto inserted = Registered_Objects()[tag].emplace(type, create);
    assert(inserted.second && "Level XML factory registered twice");
    return inserted.second;
}

bool LevelLoader::Is_Object_Tag(const std::string& name)
{
    return Registered_Objects().count(Object_Tag(name)) != 0;
}

std::vector<Sprite*> LevelLoader::Create_Level_Objects_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* manager)
{
    const auto& tag = Object_Tag(name);
    const auto& factories = Registered_Objects();
    const auto group = factories.find(tag);
    if (group == factories.end()) {
        cerr << "Warning: Unknown level object element '" << name << "'." << endl;
        return {};
    }

    const auto create_objects = [&](const LevelObjectFactory& factory) {
        auto objects = factory(attributes, engine_version, manager);
        if (attributes.exists("editor_group")) {
            const int editor_group = std::max(0, attributes.fetch<int>("editor_group", 0));
            for (auto* object : objects)
                object->m_editor_group = editor_group;
        }
        return objects;
    };

    const auto constructor = group->second.find("");
    if (constructor != group->second.end())
        return create_objects(constructor->second);

    // Normalize old typed elements before looking up the current object class.
    if (tag == "box") {
        attributes.Upgrade_Level_Y_Property(engine_version);
        Upgrade_Box_Properties(attributes);
    }
    else if (tag == "enemy") {
        Upgrade_Enemy_Properties(attributes, engine_version);
        // V1.9 and lower used a different vertical origin.
        attributes.Upgrade_Level_Y_Property(engine_version);
    }
    else if (tag == "item")
        Normalize_Item(attributes, engine_version);

    const auto& type = attributes["type"];
    const auto factory = group->second.find(type);
    if (factory == group->second.end()) {
        cerr << "Warning: Unknown level " << tag << " type '" << type << "'." << endl;
        return {};
    }

    auto objects = create_objects(factory->second);
    if (attributes.exists("ghost_style") || attributes.exists("ghost_no_gravity") ||
        attributes.exists("ghost_pause_animation") || attributes.exists("ghost_through_terrain") ||
        attributes.exists("ghost_path") || attributes.exists("ghost_flight_speed")) {
        for (auto* object : objects) {
            if (auto* enemy = dynamic_cast<Enemy*>(object))
                enemy->Load_Ghost_Settings(attributes);
        }
    }
    return objects;
}
