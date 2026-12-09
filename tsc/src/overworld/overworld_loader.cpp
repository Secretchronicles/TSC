/***************************************************************************
 * overworld_loader.cpp - Loading overworld XML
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

#include "../video/gl_surface.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "overworld_loader.hpp"
#include "overworld_description_loader.hpp"
#include "overworld.hpp"
#include "../core/global_basic.hpp"

using namespace TSC;

using namespace std;

OverworldLoader::OverworldLoader(Overworld& world)
    // The caller owns the world; the parser fills it in place.
    : m_overworld(world)
{
}

/***************************************
 * SAX parser callbacks
 ***************************************/

void OverworldLoader::parse_file(fs::path filename)
{
    m_worldfile = filename;
    xmlpp::SaxParser::parse_file(path_to_utf8(m_worldfile));
}

void OverworldLoader::on_end_document()
{
    // engine version entry not set
    if (m_overworld.m_engine_version < 0)
        m_overworld.m_engine_version = 0;

    for (auto& attrs : m_layer_lines) {
        auto* line = Create_Line_From_XML_Tag(attrs, m_overworld.m_engine_version,
            m_overworld.m_sprite_manager, &m_overworld);
        m_overworld.m_sprite_manager->Add(line);
    }
}

void OverworldLoader::on_start_element(const Glib::ustring& name, const xmlpp::SaxParser::AttributeList& properties)
{
    if (name == "layer")
        m_inside_layer = true;

    if (name == "property" || name == "Property") {
        std::string key;
        std::string value;

        /* Collect all the <property> elements for the surrounding
         * mayor element (like <settings> or <sprite>). When the
         * surrounding element is closed, the results are handled
         * in on_end_element(). */
        for (xmlpp::SaxParser::AttributeList::const_iterator iter = properties.begin(); iter != properties.end(); iter++) {
            xmlpp::SaxParser::Attribute attr = *iter;

            if (attr.name == "name" || attr.name == "Name")
                key = attr.value;
            else if (attr.name == "value" || attr.name == "Value")
                value = attr.value;
        }

        m_current_properties[key] = value;
    }
}

void OverworldLoader::on_end_element(const Glib::ustring& name)
{
    // <property> tags are parsed cumulatively in on_start_element()
    // so all have been collected when the surrounding element
    // terminates here.
    if (name == "property" || name == "Property")
        return;
    // Ignore the root tag itself
    if (name == "overworld")
        return;

    if (name == "description") {
        m_has_description = true;
        auto& description = m_overworld.m_description;
        description.Set_Name(m_current_properties.fetch("name", description.Get_Name()));
        description.Set_Visible(m_current_properties.fetch<bool>("visible", true));
    }
    else if (name == "layer") {
        m_inside_layer = false;
        m_has_layer = true;
    }
    else if (name == "line" && m_inside_layer)
        m_layer_lines.push_back(m_current_properties);
    else if (name == "information")
        Parse_Tag_Information();
    else if (name == "settings")
        Parse_Tag_Settings();
    else if (name == "player")
        Parse_Tag_Player();
    else if (name == "background")
        Parse_Tag_Background();
    else {
        Sprite* p_object = Create_World_Object_From_XML(name, m_current_properties, m_overworld.m_engine_version, m_overworld.m_sprite_manager, &m_overworld);

        // valid
        if (p_object) {
            if (m_overworld.m_engine_version >= 7)
                p_object->m_uid = m_current_properties.fetch<int>("uid", -1);
            m_overworld.m_sprite_manager->Add(p_object);
        }
        else
            cerr << "Warning: Unknown overworld element '" << name << "'" << endl;
    }

    // Everything handled, so we can now safely clear the
    // collected <property> element values for the next
    // tag.
    m_current_properties.clear();
}

/***************************************
 * Main tag parsers
 ***************************************/

void OverworldLoader::Parse_Tag_Information()
{
    m_overworld.m_engine_version = string_to_int(m_current_properties["engine_version"]);
    m_overworld.m_last_saved = string_to_int64(m_current_properties["save_time"]);
}

void OverworldLoader::Parse_Tag_Settings()
{
    // Author
    //m_overworld.author = m_current_properties["author"];
    // Version
    //m_overworld.version = m_current_properties["version"];
    // Music
    m_overworld.m_musicfile = m_current_properties["music"];
    // Camera Limits
    //pOverworldManager->camera->Set_Limits(GLRect(    m_current_properties.fetch<int>("cam_limit_x"),
    //                                              m_current_properties.fetch<int>("cam_limit_y"),
    //                                              m_current_properties.fetch<int>("cam_limit_w"),
    //                                              m_current_properties.fetch<int>("cam_limit_h")));
}

void OverworldLoader::Parse_Tag_Player()
{
    // Start Waypoint
    m_overworld.m_player_start_waypoint = m_current_properties.retrieve<int>("waypoint");
    // Moving state
    m_overworld.m_player_moving_state = static_cast<MovingSpriteState>(m_current_properties.retrieve<int>("moving_state"));
}

void OverworldLoader::Parse_Tag_Background()
{
    m_overworld.m_background_color = Color(static_cast<uint8_t>(m_current_properties.retrieve<int>("color_red")),
                                       m_current_properties.retrieve<int>("color_green"),
                                       m_current_properties.retrieve<int>("color_blue"));
}

/***************************************
 * Create_World_Object_From_XML()
 ***************************************/

Sprite* OverworldLoader::Create_World_Object_From_XML(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager, Overworld* p_overworld)
{
    if (name == "sprite")
        return Create_Sprite_From_XML_Tag(attributes, engine_version, p_sprite_manager, p_overworld);
    else if (name == "waypoint")
        return Create_Waypoint_From_XML_Tag(attributes, engine_version, p_sprite_manager, p_overworld);
    else if (name == "sound")
        return Create_Sound_From_XML_Tag(attributes, engine_version, p_sprite_manager, p_overworld);
    else if (name == "line")
        return Create_Line_From_XML_Tag(attributes, engine_version, p_sprite_manager, p_overworld);
    else
        cerr << "Warning: Unknown world object XML tag '" << name << "'" << endl;

    return NULL;
}

Sprite* OverworldLoader::Create_Sprite_From_XML_Tag(XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager, Overworld* p_overworld)
{
    if (engine_version < 2) {
        // old version: change file and position name
        if (attributes.exists("filename")) {
            attributes["image"] = attributes["filename"];
            attributes["posx"] = attributes["pos_x"];
            attributes["posy"] = attributes["pos_y"];
        }

        // If V.1.9 and lower: move y coordinate bottom to 0
        if (attributes.exists("posy"))
            attributes["posy"] = float_to_string(attributes.retrieve<float>("posy") - 600.0f);
    }

    // If V.1.9 and lower: change old bridge to bridge 1 vertical
    if (engine_version < 3)
        attributes.relocate_image("world/objects/bridge/bridge_1.png", "world/objects/bridge/bridge_1_ver_start.png");

    // If V.1.9 and lower: green pipe has been removed in favour for red pipe
    if (engine_version < 5) {
        attributes.relocate_image("world/objects/pipe/green_big.png", "world/objects/pipe/red_big.png");
        attributes.relocate_image("world/objects/pipe/green_small.png", "world/objects/pipe/red_small.png");
    }

    // Create sprite
    Sprite* p_sprite = new Sprite(attributes, p_sprite_manager);
    // Set sprite type
    p_sprite->Set_Massive_Type(MASS_PASSIVE);
    p_sprite->m_start_massive_type = MASS_PASSIVE;

    // needs image. If V.1.9 and lower: change old bridge to bridge 1 vertical
    if (p_sprite->m_image && engine_version < 3 && p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("world/objects/bridge/bridge_1_ver_start.png")) == 0) {
        // Move a bit to the left
        p_sprite->Move(-7.0f, 0.0f, true);
        p_sprite->m_start_pos_x = p_sprite->m_pos_x;

        // create other tiles now
        Sprite* p_copy = p_sprite->Copy();

        // middle
        p_copy->Set_Image(pVideo->Get_Surface(utf8_to_path("world/objects/bridge/bridge_1_ver_middle.png")), true);
        p_copy->Set_Pos_Y(p_copy->m_start_pos_y + 32, true);
        p_sprite_manager->Add(p_copy); // HACK: Should be done by the caller! (unexpected parameter modification)

        // end
        p_copy = p_copy->Copy();
        p_copy->Set_Image(pVideo->Get_Surface(utf8_to_path("world/objects/bridge/bridge_1_ver_end.png")), true);
        p_copy->Set_Pos_Y(p_copy->m_start_pos_y + 32, true);
        p_sprite_manager->Add(p_copy); // HACK: Should be done by the caller! (unexpected parameter modification)
    }

    /* Actually, this is the only one of 3 sprites that will be added to p_sprite_manager
     * by the caller (see HACKs above). LevelLoader solves this problem by returning
     * a std::vector of Sprite instances instead, but retrospectively this seems
     * overkill for a problem that will be gone when backward compatibility is
     * finally dropped. */
    return p_sprite;
}

Sprite* OverworldLoader::Create_Waypoint_From_XML_Tag(XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager, Overworld* p_overworld)
{
    // if V.1.9 and lower : move y coordinate bottom to 0
    if (engine_version < 2 && attributes.exists("y"))
        attributes["y"] = float_to_string(attributes.retrieve<float>("y") - 600.0f);

    return new Waypoint(attributes, p_sprite_manager);
}

Sprite* OverworldLoader::Create_Sound_From_XML_Tag(XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager, Overworld* p_overworld)
{
    // V1.9 and older maps used underscored coordinate names and a lower Y origin.
    if (engine_version < 2) {
        if (const auto x = attributes.find("pos_x"); x != attributes.end())
            attributes.emplace("posx", x->second);
        if (const auto y = attributes.find("pos_y"); y != attributes.end())
            attributes.emplace("posy", y->second);
        if (const auto y = attributes.find("posy"); y != attributes.end())
            y->second = float_to_roundtrip_string(string_to_float(y->second) - 600.0f);
    }

    return new RandomSound(attributes, p_sprite_manager);
}

Sprite* OverworldLoader::Create_Line_From_XML_Tag(XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager, Overworld* p_overworld)
{
    // if V.1.9 and lower : move y coordinate bottom to 0
    if (engine_version < 2) {
        if (attributes.exists("Y1"))
            attributes["Y1"] = float_to_string(attributes.retrieve<float>("Y1") - 600.0f);

        if (attributes.exists("Y2"))
            attributes["Y2"] = float_to_string(attributes.retrieve<float>("Y2") - 600.0f);
    }

    auto* line = new LayerLinePointStart(attributes, p_sprite_manager, p_overworld);
    if (engine_version >= 7) {
        line->m_uid = attributes.fetch<int>("start_uid", -1);
        line->m_linked_point->m_uid = attributes.fetch<int>("end_uid", -1);
    }
    return line;
}
