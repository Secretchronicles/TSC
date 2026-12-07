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

#include <charconv>

#include "../core/errors.hpp"
#include "level_loader.hpp"
#include "level_player.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/property_helper.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../objects/enemystopper.hpp"
#include "../objects/level_exit.hpp"
#include "../objects/secret_area.hpp"
#include "../objects/bonusbox.hpp"
#include "../objects/spinbox.hpp"
#include "../objects/text_box.hpp"
#include "../objects/jewel.hpp"
#include "../objects/powerups/scuba_supply.hpp"
#include "../objects/powerups/wind_charm.hpp"
#include "../objects/powerups/berry.hpp"
#include "../objects/powerups/fireplant.hpp"
#include "../objects/powerups/cookie.hpp"
#include "../objects/powerups/lemon.hpp"
#include "../objects/moving_platform.hpp"
#include "../enemies/eato.hpp"
#include "../enemies/furball.hpp"
#include "../enemies/army.hpp"
#include "../enemies/shell.hpp"
#include "../enemies/bosses/turtle_boss.hpp"
#include "../enemies/flyon.hpp"
#include "../enemies/thromp.hpp"
#include "../enemies/rokko.hpp"
#include "../enemies/krush.hpp"
#include "../enemies/gee.hpp"
#include "../enemies/bat.hpp"
#include "../enemies/furbot.hpp"
#include "../enemies/wraith.hpp"
#include "../enemies/snappy.hpp"
#include "../enemies/spika.hpp"
#include "../enemies/static.hpp"
#include "../enemies/spikeball.hpp"
#include "../enemies/pip.hpp"
#include "../enemies/beetle_barrage.hpp"
#include "../enemies/beetle.hpp"
#include "../enemies/larry.hpp"
#include "../enemies/doom_larry.hpp"
#include "../audio/random_sound.hpp"
#include "../video/animation.hpp"
#include "../video/gl_surface.hpp"
#include "../core/game_core.hpp"
#include "../objects/ball.hpp"
#include "../objects/lava.hpp"
#include "../objects/crate.hpp"
#include "../objects/fan.hpp"
#include "../objects/compactor.hpp"
#include "../objects/temperature_block.hpp"
#include "../objects/quicksand.hpp"
#include "../objects/npc.hpp"
#include "../objects/water.hpp"
#include "../core/global_basic.hpp"

using namespace TSC;

using namespace std;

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
    m_levelfile = filename;
    m_recorded_source = source;
    xmlpp::SaxParser::parse_file(path_to_utf8(filename));
}

LevelLoader::Source LevelLoader::Read_Source(const boost::filesystem::path& filename)
{
    Source source;
    LevelLoader loader;
    loader.m_source_only = true;
    loader.parse_file(filename, &source);
    return source;
}

void LevelLoader::Load_Source(boost::filesystem::path filename, const Source& source)
{
    m_levelfile = filename;
    on_start_document();
    for (const auto& tag : source.tags) {
        m_current_properties = tag.properties;
        Apply_Tag(tag.name);
    }
    mp_level->m_script = source.script;
    on_end_document();
}

void LevelLoader::on_start_document()
{
    if (mp_level)
        throw RestartedXmlParserError();

    if (!m_source_only)
        mp_level = std::make_unique<Level>();
    m_in_script_tag = false;
}

void LevelLoader::on_end_document()
{
    if (m_source_only)
        return;

    mp_level->m_level_filename = m_levelfile;
    if (m_recorded_source) {
        m_recorded_source->script = mp_level->m_script;
    }

    // engine version entry not set
    if (mp_level->m_engine_version < 0)
        mp_level->m_engine_version = 0;
}

void LevelLoader::on_start_element(const Glib::ustring& name, const xmlpp::SaxParser::AttributeList& properties)
{
    if (name == "property" || name == "Property") {
        std::string key;
        std::string value;

        /* Collect all the <property> elements for the surrounding
         * mayor element (like <settings> or <sprite>). When the
         * surrounding element is closed, the results are handled
         * in on_end_element(). */
        for (xmlpp::SaxParser::AttributeList::const_iterator iter = properties.begin(); iter != properties.end(); iter++) {
            xmlpp::SaxParser::Attribute attr = *iter;

            if (attr.name == "name")
                key = attr.value;
            else if (attr.name == "value")
                value = attr.value;
        }

        m_current_properties[key] = value;
    }
    else if (name == "script") {
        // Indicate a script tag has opened, so we can retrieve
        // its and only its text.
        m_in_script_tag = true;
    }
}

void LevelLoader::on_end_element(const Glib::ustring& name)
{
    // <property> tags are parsed cumulatively in on_start_element()
    // so all have been collected when the surrounding element
    // terminates here.
    if (name == "property" || name == "Property")
        return;

    if (m_source_only) {
        if (name != "level" && name != "script")
            m_recorded_source->tags.push_back({name, std::move(m_current_properties)});
        if (name == "script")
            m_in_script_tag = false;
        m_current_properties.clear();
        return;
    }

    if (m_recorded_source && name != "level" && name != "script")
        m_recorded_source->tags.push_back({name, m_current_properties});
    Apply_Tag(name);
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
    else if (name == "level") {
        /* Ignore the root <level> tag */
    }
    else if (name == "script")
        m_in_script_tag = false; // Indicate the <script> tag has ended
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
    if (m_in_script_tag) {
        if (m_source_only) {
            m_recorded_source->script.append(text);
            return;
        }
        mp_level->m_script.append(text);
        if (m_progress) {
            m_progress();
        }
    }
}

/***************************************
 * Parsers for mayor XML tags
 ***************************************/

void LevelLoader::Parse_Tag_Information()
{
    // Support V1.7 and lower which used float
    float engine_version_float = string_to_float(m_current_properties["engine_version"]);

    // if float engine version
    if (engine_version_float < 3)
        engine_version_float *= 10; // change to new format

    mp_level->m_engine_version = static_cast<int>(engine_version_float);
    mp_level->m_last_saved     = string_to_int64(m_current_properties["save_time"]);
}

void LevelLoader::Parse_Tag_Settings()
{
    // If V1.9 and lower: Move Y coordinate bottom to 0
    if (mp_level->m_engine_version < 35 && m_current_properties.count("cam_limit_h") > 0) {
        float y = string_to_float(m_current_properties["cam_limit_h"]);
        m_current_properties["cam_limit_h"] = float_to_string(y - 600.0f);
    }

    mp_level->Set_Author(m_current_properties["lvl_author"]);
    mp_level->Set_Version(m_current_properties["lvl_version"]);
    mp_level->Set_Difficulty(string_to_int(m_current_properties["lvl_difficulty"]));
    mp_level->Set_Description(xml_string_to_string(m_current_properties["lvl_description"]));
    mp_level->Set_Music(utf8_to_path(m_current_properties["lvl_music"]));
    const auto volume = m_current_properties.fetch<std::string>("lvl_music_volume", "100");
    int percent = 100;
    const auto parsed_volume = std::from_chars(volume.data(), volume.data() + volume.size(), percent);
    mp_level->Set_Music_Volume(
        parsed_volume.ec == std::errc{} && parsed_volume.ptr == volume.data() + volume.size() ? percent : 100);
    mp_level->Set_Land_Type(Get_Level_Land_Type_Id(m_current_properties["lvl_land_type"]));

    mp_level->m_fixed_camera_hor_vel = string_to_float(m_current_properties["cam_fixed_hor_vel"]);

    mp_level->m_camera_limits = GLRect(string_to_float(m_current_properties["cam_limit_x"]),
                                        string_to_float(m_current_properties["cam_limit_y"]),
                                        string_to_float(m_current_properties["cam_limit_w"]),
                                        string_to_float(m_current_properties["cam_limit_h"]));

    for (std::size_t i = 0; i < course_clear_ranks.size(); ++i) {
        const int threshold = m_current_properties.fetch<int>(Course_Clear_Threshold_Key(i), -1);
        mp_level->m_course_clear_thresholds[i] = threshold < 0 ? -1 : threshold;
    }
    mp_level->m_unload_after_exit = static_cast<bool>(string_to_int(m_current_properties["unload_after_exit"]));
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
    mp_level->m_player_start_pos_x = LevelPlayer::m_default_pos_x;
    mp_level->m_player_start_pos_y = LevelPlayer::m_default_pos_y;

    if (m_current_properties.count("posx"))
        mp_level->m_player_start_pos_x = string_to_float(m_current_properties["posx"]);
    if (m_current_properties.count("posy"))
        mp_level->m_player_start_pos_y = string_to_float(m_current_properties["posy"]);

    // If V1.9 and lower: Move Y coordinate bottom to 0
    if (mp_level->m_engine_version < 35)
        mp_level->m_player_start_pos_y -= 600.0f;

    // Adjust with Y offsets other versions had
    if (mp_level->m_engine_version <= 10)
        mp_level->m_player_start_pos_y += 58.0f;
    else if (mp_level->m_engine_version <= 20)
        mp_level->m_player_start_pos_y -= 48.0f;

    // direction, set to default if invalid
    mp_level->m_player_start_direction = Get_Direction_Id(m_current_properties["direction"]);
    if (mp_level->m_player_start_direction != DIR_LEFT && mp_level->m_player_start_direction != DIR_RIGHT)
        mp_level->m_player_start_direction = DIR_RIGHT;
}

void LevelLoader::Parse_Level_Object_Tag(const std::string& name)
{
    // create sprite
    std::vector<Sprite*> sprites = Create_Level_Objects_From_XML_Tag(name, m_current_properties, mp_level->m_engine_version, mp_level->m_sprite_manager);

    // valid
    if (sprites.size() > 0) {
        /* If a static UID has been set, assign it to the sprite. -1
         * (Sprite’s default) means "no UID set" and instructs
         * SpriteManager to assign a new, free one to the
         * object. Note that in the unlikely case of intermixed static
         * and dynamic UIDs (i.e.  some sprites have UIDs assigned,
         * others not — this can only be achieved by editing the level
         * XML by hand, the editor does not allow this) it could
         * happen that SpriteManager’s UID generator generates a UID
         * (and assignes it to the object) that is later set as a
         * static UID for another sprite — causing this sprite to have
         * the same UID as the one with the generated UID (this will
         * print a warning to the console if TSC is compiled in debug
         * mode). We cannot know this in advance, but as said you have
         * to edit the XML by hand and therefore we can ignore this
         * case safely. */
        if (m_current_properties.count("uid")) {
            auto* sprite = sprites.front();
            sprite->m_uid = string_to_int(m_current_properties["uid"]);
            sprite->m_authored_uid = sprite->m_uid;
        }

        for (std::vector<Sprite*>::iterator iter = sprites.begin(); iter != sprites.end(); iter++)
            mp_level->m_sprite_manager->Add_Loaded(*iter);
    }
}

/***************************************
 * Create_Level_Objects_From_XML_Tag()
 ***************************************/

const std::unordered_map<std::string, LevelLoader::Object_Factory>& LevelLoader::Object_Factories()
{
    static const std::unordered_map<std::string, Object_Factory> factories = {
        {"sprite", &LevelLoader::Create_Sprites_From_XML_Tag},
        {"enemystopper", &LevelLoader::Create_Enemy_Stoppers_From_XML_Tag},
        {"levelexit", &LevelLoader::Create_Level_Exits_From_XML_Tag},
        {"level_entry", &LevelLoader::Create_Level_Entries_From_XML_Tag},
        {"secretarea", &LevelLoader::Create_Secret_Areas_From_XML_Tag},
        {"box", &LevelLoader::Create_Boxes_From_XML_Tag},
        {"item", &LevelLoader::Create_Items_From_XML_Tag},
        {"powerup", &LevelLoader::Create_Items_From_XML_Tag},
        {"moving_platform", &LevelLoader::Create_Moving_Platforms_From_XML_Tag},
        {"falling_platform", &LevelLoader::Create_Falling_Platforms_From_XML_Tag},
        {"enemy", &LevelLoader::Create_Enemies_From_XML_Tag},
        {"sound", &LevelLoader::Create_Sounds_From_XML_Tag},
        {"particle_emitter", &LevelLoader::Create_Particle_Emitters_From_XML_Tag},
        {"path", &LevelLoader::Create_Paths_From_XML_Tag},
        {"global_effect", &LevelLoader::Create_Global_Effects_From_XML_Tag},
        {"ball", &LevelLoader::Create_Balls_From_XML_Tag},
        {"lava", &LevelLoader::Create_Lavas_From_XML_Tag},
        {"crate", &LevelLoader::Create_Crates_From_XML_Tag},
        {"water", [](const std::string&, XmlAttributes& attrs, int, SpriteManager* manager) {
            return std::vector<Sprite*>{new Water(attrs, manager)};
        }},
        {"npc", [](const std::string&, XmlAttributes& attrs, int, SpriteManager* manager) {
            return std::vector<Sprite*>{new NPC(attrs, manager)};
        }},
        {"quicksand", [](const std::string&, XmlAttributes& attrs, int, SpriteManager* manager) {
            return std::vector<Sprite*>{new Quicksand(attrs, manager)};
        }},
        {"temperature_block", [](const std::string&, XmlAttributes& attrs, int, SpriteManager* manager) {
            return std::vector<Sprite*>{new TemperatureBlock(attrs, manager)};
        }},
        {"compactor", [](const std::string&, XmlAttributes& attrs, int, SpriteManager* manager) {
            return std::vector<Sprite*>{new Compactor(attrs, manager)};
        }},
        {"fan", [](const std::string&, XmlAttributes& attrs, int, SpriteManager* manager) {
            return std::vector<Sprite*>{new Fan(attrs, manager)};
        }},
    };
    return factories;
}

bool LevelLoader::Is_Object_Tag(const std::string& name)
{
    return Object_Factories().count(name) != 0;
}

std::vector<Sprite*> LevelLoader::Create_Level_Objects_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    const auto& factories = Object_Factories();
    const auto factory = factories.find(name);
    if (factory == factories.end()) {
        cerr << "Warning: Unknown level object element '" << name << "'." << endl;
        return {};
    }
    return factory->second(name, attributes, engine_version, p_sprite_manager);
}

namespace {
using Sprite_Factory = Sprite* (*)(XmlAttributes&, SpriteManager*);

template<class SpriteType>
Sprite* Make_Sprite(XmlAttributes& attributes, SpriteManager* manager)
{
    return new SpriteType(attributes, manager);
}
}

std::vector<Sprite*> LevelLoader::Create_Sprites_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // V1.4 and lower: change some image paths
    if (engine_version < 25) {
        attributes.relocate_image("game/box/stone8.png", "blocks/metal/stone_2_violet.png");
        attributes.relocate_image("ground/jungle_1/tree_type_1.png", "ground/jungle_1/tree/1.png");
        attributes.relocate_image("ground/jungle_1/tree_type_1_front.png", "ground/jungle_1/tree/1_front.png");
        attributes.relocate_image("ground/jungle_1/tree_type_2.png", "ground/jungle_1/tree/2.png");
        attributes.relocate_image("ground/yoshi_1/extra_1_blue.png", "ground/jungle_2/hedge/1_blue.png");
        attributes.relocate_image("ground/yoshi_1/extra_1_green.png", "ground/jungle_2/hedge/1_green.png");
        attributes.relocate_image("ground/yoshi_1/extra_1_red.png", "ground/jungle_2/hedge/1_red.png");
        attributes.relocate_image("ground/yoshi_1/extra_1_yellow.png", "ground/jungle_2/hedge/1_yellow.png");
        attributes.relocate_image("ground/yoshi_1/rope_1_leftright.png", "ground/jungle_2/rope_1_hor.png");
    }
    // V1.5 and lower: change pipe connection image paths
    if (engine_version < 28) {
        attributes.relocate_image("blocks/pipe/connection_left_down.png", "blocks/pipe/connection/plastic_1/orange/right_up.png");
        attributes.relocate_image("blocks/pipe/connection_left_up.png", "blocks/pipe/connection/plastic_1/orange/right_down.png");
        attributes.relocate_image("blocks/pipe/connection_right_down.png", "blocks/pipe/connection/plastic_1/orange/left_up.png");
        attributes.relocate_image("blocks/pipe/connection_right_up.png", "blocks/pipe/connection/plastic_1/orange/left_down.png");
        attributes.relocate_image("blocks/pipe/metal_connector.png", "blocks/pipe/connection/metal_1/grey/middle.png");
    }
    // V1.7 and lower: change yoshi_1 hill_up to jungle_1 slider image paths
    if (engine_version < 31) {
        attributes.relocate_image("ground/yoshi_1/hill_up_1.png", "ground/jungle_1/slider/2_green_left.png");
        attributes.relocate_image("ground/yoshi_1/hill_up_2.png", "ground/jungle_1/slider/2_blue_left.png");
        attributes.relocate_image("ground/yoshi_1/hill_up_3.png", "ground/jungle_1/slider/2_brown_left.png");
    }
    // V.1.7 and lower : change slider grey_1 to green_1 brown slider image paths
    if (engine_version < 32) {
        attributes.relocate_image("slider/grey_1/slider_left.png", "ground/green_1/slider/1/brown/left.png");
        attributes.relocate_image("slider/grey_1/slider_middle.png", "ground/green_1/slider/1/brown/middle.png");
        attributes.relocate_image("slider/grey_1/slider_right.png", "ground/green_1/slider/1/brown/right.png");
    }
    // V1.7.x and lower: change green_1 ground to green_3 ground image paths
    if (engine_version < 34) {
        // normal
        attributes.relocate_image("ground/green_1/ground/left_up.png", "ground/green_3/ground/top/left.png");
        attributes.relocate_image("ground/green_1/ground/left_down.png", "ground/green_3/ground/bottom/left.png");
        attributes.relocate_image("ground/green_1/ground/right_up.png", "ground/green_3/ground/top/right.png");
        attributes.relocate_image("ground/green_1/ground/right_down.png", "ground/green_3/ground/bottom/right.png");
        attributes.relocate_image("ground/green_1/ground/up.png", "ground/green_3/ground/top/1.png");
        attributes.relocate_image("ground/green_1/ground/down.png", "ground/green_3/ground/bottom/1.png");
        attributes.relocate_image("ground/green_1/ground/right.png", "ground/green_3/ground/middle/right.png");
        attributes.relocate_image("ground/green_1/ground/left.png", "ground/green_3/ground/middle/left.png");
        attributes.relocate_image("ground/green_1/ground/middle.png", "ground/green_3/ground/middle/1.png");

        // hill (not available)
        //attributes.relocate_image( "ground/green_1/ground/hill_left_up.png", "ground/green_3/ground/" );
        //attributes.relocate_image( "ground/green_1/ground/hill_right_up.png", "ground/green_3/ground/" );
        //attributes.relocate_image( "ground/green_1/ground/hill_right.png", "ground/green_3/ground/" );
        //attributes.relocate_image( "ground/green_1/ground/hill_left.png", "ground/green_3/ground/" );
    }
    // V1.9 and lower: move y coordinate bottom to 0
    if (engine_version < 35) {
        if (attributes.count("posy") > 0)
            attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);
    }
    // V1.9.x and lower: change fire-1 animation to particles
    if (engine_version < 37) {
        attributes.relocate_image("animation/fire_1/1.png", "animation/particles/fire_1.png");
        attributes.relocate_image("animation/fire_1/2.png", "animation/particles/fire_2.png");
        attributes.relocate_image("animation/fire_1/3.png", "animation/particles/fire_3.png");
        attributes.relocate_image("animation/fire_1/4.png", "animation/particles/fire_4.png");
    }
    // V2.0.0-beta6 and lower: green pipes have been removed, change to grey pipes.
    if (engine_version < 41) {
        attributes.relocate_image("pipes/green/ver.png", "pipes/grey/ver.png");
        attributes.relocate_image("pipes/green/hor.png", "pipes/grey/hor.png");
        attributes.relocate_image("pipes/green/up.png", "pipes/grey/up.png");
        attributes.relocate_image("pipes/green/left.png", "pipes/grey/left.png");
        attributes.relocate_image("pipes/green/right.png", "pipes/grey/right.png");
        attributes.relocate_image("pipes/green/down.png", "pipes/grey/down.png");
    }
    // V2.0.0-beta6 and lower: ver.png was renamed to ver_1.png. Note this
    // builds upon the previous line for green pipes. hor.png was renamed to hor_1.png.
    if (engine_version < 42) {
        attributes.relocate_image("pipes/blue/ver.png", "pipes/blue/ver_1.png");
        attributes.relocate_image("pipes/blue/hor.png", "pipes/blue/hor_1.png");
        attributes.relocate_image("pipes/grey/ver.png", "pipes/grey/ver_1.png");
        attributes.relocate_image("pipes/grey/hor.png", "pipes/grey/hor_1.png");
        attributes.relocate_image("pipes/orange/ver.png", "pipes/orange/ver_1.png");
        attributes.relocate_image("pipes/orange/hor.png", "pipes/orange/hor_1.png");
        attributes.relocate_image("pipes/yellow/ver.png", "pipes/yellow/ver_1.png");
        attributes.relocate_image("pipes/yellow/hor.png", "pipes/yellow/hor_1.png");
        // green was removed (see above)
    }
    // V2.0.0-beta6 and lower: up.png was renamed to up_1.png (same for left, down, right).
    // Note this builds upon the previous line for green pipes.
    if (engine_version < 43) {
        attributes.relocate_image("pipes/blue/up.png",    "pipes/blue/up_1.png");
        attributes.relocate_image("pipes/blue/left.png",  "pipes/blue/left_1.png");
        attributes.relocate_image("pipes/blue/right.png", "pipes/blue/right_1.png");
        attributes.relocate_image("pipes/blue/down.png",  "pipes/blue/down_1.png");
        attributes.relocate_image("pipes/grey/up.png",    "pipes/grey/up_1.png");
        attributes.relocate_image("pipes/grey/left.png",  "pipes/grey/left_1.png");
        attributes.relocate_image("pipes/grey/right.png", "pipes/grey/right_1.png");
        attributes.relocate_image("pipes/grey/down.png",  "pipes/grey/down_1.png");
        attributes.relocate_image("pipes/orange/up.png",    "pipes/orange/up_1.png");
        attributes.relocate_image("pipes/orange/left.png",  "pipes/orange/left_1.png");
        attributes.relocate_image("pipes/orange/right.png", "pipes/orange/right_1.png");
        attributes.relocate_image("pipes/orange/down.png",  "pipes/orange/down_1.png");
        attributes.relocate_image("pipes/red/up.png",    "pipes/red/up_1.png");
        attributes.relocate_image("pipes/red/left.png",  "pipes/red/left_1.png");
        attributes.relocate_image("pipes/red/right.png", "pipes/red/right_1.png");
        attributes.relocate_image("pipes/red/down.png",  "pipes/red/down_1.png");
        attributes.relocate_image("pipes/yellow/up.png",    "pipes/yellow/up_1.png");
        attributes.relocate_image("pipes/yellow/left.png",  "pipes/yellow/left_1.png");
        attributes.relocate_image("pipes/yellow/right.png", "pipes/yellow/right_1.png");
        attributes.relocate_image("pipes/yellow/down.png",  "pipes/yellow/down_1.png");
    }
    // V2.0.0-beta6 and lower: green small pipes were replaced with grey small pipes.
    // Thus any image with a green/small directory must be replaced with a grey/small directory.
    if (engine_version < 44) {
        attributes.relocate_image("pipes/green/small/up.png",    "pipes/grey/small/up.png");
        attributes.relocate_image("pipes/green/small/left.png",  "pipes/grey/small/left.png");
        attributes.relocate_image("pipes/green/small/right.png", "pipes/grey/small/right.png");
        attributes.relocate_image("pipes/green/small/down.png", "pipes/grey/small/down.png");
        attributes.relocate_image("pipes/green/small/ver.png",   "pipes/grey/small/ver.png");
        attributes.relocate_image("pipes/green/small/hor.png",   "pipes/grey/small/hor.png");
    }
    // V2.0.0-beta7 and lower: for statue background objects, fireplant.png was renamed to fireberry.png,
    // and mushroom.png was renamed to berry.png
    if (engine_version < 45) {
        attributes.relocate_image("ground/castle_1/statue/objects/fireplant.png", "ground/castle_1/statue/objects/fireberry.png");
        attributes.relocate_image("ground/castle_1/statue/objects/mushroom.png",  "ground/castle_1/statue/objects/berry.png");
    }
    // V2.0.0-beta7 and lower: the star was replaced with a lemon
    if (engine_version < 46) {
        attributes.relocate_image("game/items/star.png", "game/items/lemon_1.png");
    }
    // V2.1.0-dev (commit af6a5af5fa0e539c766f8c4565a1d60d80a70976) and lower:
    // Pow button was replaced with proper switch
    if (engine_version < 47) {
        attributes.relocate_image("ground/underground/pow/blue.png", "ground/underground/switch/blue.png");
        attributes.relocate_image("ground/underground/pow/green.png", "ground/underground/switch/green.png");
        attributes.relocate_image("ground/underground/pow/red.png", "ground/underground/switch/red.png");
        attributes.relocate_image("ground/underground/pow/blue_active.png", "ground/underground/switch/blue_active.png");
        attributes.relocate_image("ground/underground/pow/green_active.png", "ground/underground/switch/green_active.png");
        attributes.relocate_image("ground/underground/pow/red_active.png", "ground/underground/switch/red_active.png");
    }

    // always: fix sprite with undefined massive-type
    if (attributes.count("type") > 0 && attributes["type"] == "undefined") {
        cerr << "Warning: Fixing type 'undefined' by forcing it to 'passive'" << endl;
        attributes["type"] = "passive"; // So it doesn’t hinder gameplay
    }

    Sprite* p_sprite = new Sprite(attributes, p_sprite_manager);

    // If image not available display placeholder
    if (!p_sprite->m_start_image) {
        // Get_Surface() returns the surface the image manager owns and hands to every caller, so the
        // sprite must NOT take ownership of it (the third argument, del_img): each sprite with a
        // missing image would delete the one shared placeholder, and the second delete - and the
        // image manager's own at shutdown - read freed memory (#725).
        p_sprite->Set_Image(pVideo->Get_Surface(utf8_to_path("game/image_not_found.png")), true);
        p_sprite->Set_Massive_Type(MASS_PASSIVE); // It sholdn't hinder gameplay
        p_sprite->Set_Active(false); // only display it in the editor
    }

    // needs image
    if (p_sprite->m_image) {
        // If V1.2 and lower: change pipe position
        if (engine_version < 22) {
            if (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/green/up.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/green/ver.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/green/down.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/blue/up.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/blue/ver.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/blue/down.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/yellow/up.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/yellow/ver.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/yellow/down.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/grey/up.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/grey/ver.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/grey/down.png")) == 0) {
                p_sprite->Move(-6, 0, true);
                p_sprite->m_start_pos_x = p_sprite->m_pos_x;
            }
            else if (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/green/right.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/green/hor.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/green/left.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/blue/right.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/blue/hor.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/blue/left.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/yellow/right.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/yellow/hor.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/yellow/left.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/grey/right.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/grey/hor.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/grey/left.png")) == 0) {
                p_sprite->Move(0, -6, true);
                p_sprite->m_start_pos_y = p_sprite->m_pos_y;
            }
        } // engine_version < 22

        // If V1.2.x and lower: change some hill positions
        if (engine_version < 23) {
            if (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("hills/green_1/head.png")) ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("hills/light_blue_1/head.png")) == 0) {
                p_sprite->Move(0, -6, true);
                p_sprite->m_start_pos_y = p_sprite->m_pos_y;
            }
        } // engine_version < 23

        // If V1.7 and lower: change yoshi_1 hill_up to jungle_1 slider image paths
        if (engine_version < 31) {
            // This is one of the XML tags that explodes into multiple sprites.
            // image filename is already changed but we need to add the middle and right tiles
            if (p_sprite_manager && (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/jungle_1/slider/2_green_left.png")) == 0 ||
                                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/jungle_1/slider/2_blue_left.png")) == 0 ||
                                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/jungle_1/slider/2_brown_left.png")) == 0)) {
                std::string color;
                // green
                if (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/jungle_1/slider/2_green_left.png")) == 0)
                    color = "green";
                // blue
                else if (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/jungle_1/slider/2_blue_left.png")) == 0)
                    color = "blue";
                // brown
                else
                    color = "brown";

                Sprite* p_copy = p_sprite;

                // add middle tiles
                for (unsigned int i = 0; i < 4; i++) {
                    p_copy = p_copy->Copy();
                    p_copy->Set_Image(pVideo->Get_Surface(utf8_to_path("ground/jungle_1/slider/2_" + color + "_middle.png")), true);
                    p_copy->Set_Pos_X(p_copy->m_start_pos_x + 22, true);
                    //p_sprite_manager->Add( p_copy );
                    result.push_back(p_copy);
                }

                // add end tile
                p_copy = p_copy->Copy();
                p_copy->Set_Image(pVideo->Get_Surface(utf8_to_path("ground/jungle_1/slider/2_" + color + "_right.png")), true);
                p_copy->Set_Pos_X(p_copy->m_start_pos_x + 22, true);
                //p_sprite_manager->Add( p_copy );
                result.push_back(p_copy);
            }
        } // engine_version < 31

        // If V1.7 and lower: change slider grey_1 to green_1 brown slider image paths
        if (engine_version < 32) {
            // image filename is already changed but we need to add an additional middle tile for left and right
            if (p_sprite_manager && (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/left.png")) == 0 ||
                                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/right.png")) == 0)) {
                // add middle tile
                Sprite* p_copy = p_sprite->Copy();
                p_copy->Set_Image(pVideo->Get_Surface(utf8_to_path("ground/green_1/slider/1/brown/middle.png")), true);

                // if from left tile it must be moved
                if (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/left.png")) == 0)
                    p_copy->Set_Pos_X(p_copy->m_start_pos_x + 18, true);

                //p_sprite_manager->Add( p_copy );
                result.push_back(p_copy);
            }
            // move right tile
            if (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/right.png")) == 0) {
                p_sprite->Move(18, 0, true);
                p_sprite->m_start_pos_x = p_sprite->m_pos_x;
            }
        } // engine_version < 32
    } // p_sprite->m_image

    result.push_back(p_sprite);
    return result;
}

std::vector<Sprite*> LevelLoader::Create_Enemy_Stoppers_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // If V1.9 and lower: Move Y coordinate bottom to 0
    if (engine_version < 35 && attributes.count("posy") > 0)
        attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);

    result.push_back(new EnemyStopper(attributes, p_sprite_manager));
    return result;
}

std::vector<Sprite*> LevelLoader::Create_Level_Exits_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // If V1.9 and lower: Move Y coordinate bottom to 0
    if (engine_version < 35 && attributes.count("posy") > 0)
        attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);

    // If V1.9.x and lower: change "motion" to "camera_motion"
    if (engine_version < 36 && attributes.count("motion") > 0) {
        attributes["camera_motion"] = int_to_string(string_to_int(attributes["motion"]) + 1);
        attributes.erase("motion");
    }

    result.push_back(new LevelExit(attributes, p_sprite_manager));
    return result;
}

std::vector<Sprite*> LevelLoader::Create_Level_Entries_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // If V1.9 and lower: Move Y coordinate bottom to 0
    if (engine_version < 35 && attributes.count("posy") > 0)
        attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);

    result.push_back(new LevelEntry(attributes, p_sprite_manager));
    return result;
}

std::vector<Sprite*> LevelLoader::Create_Secret_Areas_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    result.push_back(new SecretArea(attributes, p_sprite_manager));
    return result;
}

std::vector<Sprite*> LevelLoader::Create_Boxes_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    // If V1.9 and lower: Move Y coordinate bottom to 0
    if (engine_version < 35 && attributes.exists("posy"))
        attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);

    auto& type = attributes["type"];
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
        type = "bonus";
        attributes["item"] = "0";
    }

    static const std::unordered_map<std::string, Sprite_Factory> factories = {
        {"bonus", Make_Sprite<BonusBox>},
        {"spin", Make_Sprite<SpinBox>},
        {"text", Make_Sprite<TextBox>},
    };
    const auto factory = factories.find(type);
    if (factory == factories.end()) {
        cerr << "Warning: Unknown level box type: " << type << endl;
        return {};
    }
    return {factory->second(attributes, p_sprite_manager)};
}

std::vector<Sprite*> LevelLoader::Create_Items_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    // if V.1.9 and lower : move y coordinate bottom to 0
    if (engine_version < 35 && attributes.exists("posy"))
        attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);

    static const std::unordered_map<std::string, Sprite_Factory> factories = {
        {"jewel", Make_Sprite<Jewel>},
        {"goldpiece", Make_Sprite<Jewel>},
        {"berry", Make_Sprite<Berry>},
        {"mushroom", Make_Sprite<Berry>},
        {"fireplant", Make_Sprite<FirePlant>},
        {"lemon", Make_Sprite<Lemon>},
        {"jstar", Make_Sprite<Lemon>},
        {"cookie", Make_Sprite<Cookie>},
        {"scuba_gear", Make_Sprite<ScubaSupply>},
        {"air_bottle", Make_Sprite<ScubaSupply>},
        {"wind_charm", Make_Sprite<WindCharm>},
        {"moon", Make_Sprite<Cookie>},
    };
    const auto& type = attributes["type"];
    const auto factory = factories.find(type);
    if (factory == factories.end()) {
        cerr << "Warning: Unknown level item type '" << type << "'" << endl;
        return {};
    }
    return {factory->second(attributes, p_sprite_manager)};
}

std::vector<Sprite*> LevelLoader::Create_Moving_Platforms_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // if V.1.7 and lower : change slider grey_1 to green_1 brown slider image paths
    if (engine_version < 32) {
        attributes.relocate_image("slider/grey_1/slider_left.png", "ground/green_1/slider/1/brown/left.png", "image_top_left");
        attributes.relocate_image("slider/grey_1/slider_middle.png", "ground/green_1/slider/1/brown/middle.png", "image_top_middle");
        attributes.relocate_image("slider/grey_1/slider_right.png", "ground/green_1/slider/1/brown/right.png", "image_top_right");
    }
    // if V.1.9 and lower : move y coordinate bottom to 0
    if (engine_version < 35 && attributes.exists("posy"))
        attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);

    MovingPlatform* p_moving_platform = new MovingPlatform(attributes, p_sprite_manager);

    // if V.1.7 and lower : change new slider middle count because start and end image is now half the width
    if (engine_version < 32) {
        if ( !(p_moving_platform->m_left_filename.empty() && p_moving_platform->m_middle_filename.empty() && p_moving_platform->m_right_filename.empty())) {
            if (p_moving_platform->m_left_filename.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/left.png")) == 0)
                p_moving_platform->Set_Middle_Count(p_moving_platform->m_middle_count + 1);
            else if (p_moving_platform->m_left_filename.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/right.png")) == 0)
                p_moving_platform->Set_Middle_Count(p_moving_platform->m_middle_count + 1);
        }
    }

    result.push_back(p_moving_platform);
    return result;
}

std::vector<Sprite*> LevelLoader::Create_Falling_Platforms_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // it's not moving
    attributes["speed"] = "0";

    // renamed time_fall to touch_time and change to the new value
    if (attributes.exists("time_fall")) {
        attributes["touch_time"] = float_to_string(string_to_float(attributes["time_fall"]) * speedfactor_fps);
        attributes.erase("time_fall");
    }
    else
        attributes["touch_time"] = "48";

    // enable falling
    attributes["shake_time"] = "12";

    // if V.1.7 and lower : change slider grey_1 to green_1 brown slider image paths
    if (engine_version < 32) {
        attributes.relocate_image("slider/grey_1/slider_left.png", "ground/green_1/slider/1/brown/left.png", "image_top_left");
        attributes.relocate_image("slider/grey_1/slider_middle.png", "ground/green_1/slider/1/brown/middle.png", "image_top_middle");
        attributes.relocate_image("slider/grey_1/slider_right.png", "ground/green_1/slider/1/brown/right.png", "image_top_right");
    }

    // if V.1.9 and lower : move y coordinate bottom to 0
    if (engine_version < 35 && attributes.exists("posy"))
        attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);

    MovingPlatform* p_moving_platform = new MovingPlatform(attributes, p_sprite_manager);

    // if V.1.7 and lower : change new slider middle count because start and end image is now half the width
    if (engine_version < 32) {
        if (p_moving_platform->m_left_filename.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/left.png")) == 0)
            p_moving_platform->Set_Middle_Count(p_moving_platform->m_middle_count + 1);
        else if (p_moving_platform->m_left_filename.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/right.png")) == 0)
            p_moving_platform->Set_Middle_Count(p_moving_platform->m_middle_count + 1);
    }

    result.push_back(p_moving_platform);
    return result;
}

std::vector<Sprite*> LevelLoader::Create_Paths_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // if V.1.9 and lower : move y coordinate bottom to 0
    if (engine_version < 35 && attributes.exists("posy"))
        attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);

    result.push_back(new Path(attributes, p_sprite_manager));
    return result;
}

std::vector<Sprite*> LevelLoader::Create_Enemies_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{    std::string type = attributes["type"];

    // if V.1.5 and lower
    if (engine_version < 26) {
        // change gumba to furball
        if (type == "gumba") {
            // change type
            type = "furball";
            attributes["type"] = "furball";
            // fix color : red was used in pre 1.0 but later became blue
            if (attributes.exists("color") && attributes["color"] == "red")
                attributes["color"] = "blue";
        }

        // change rex to krush
        else if (type == "rex") {
            // change type
            type = "krush";
            attributes["type"] = "krush";
        }
    } // engine_version < 26

    // if V.1.7 and lower
    if (engine_version < 29) {
        if (type == "jpiranha") {
            // change type
            type = "flyon";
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

    // if V.1.9 and lower : move y coordinate bottom to 0
    if (engine_version < 35 && attributes.exists("posy"))
        attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);

    if (type == "turtleboss" && engine_version < 27 && attributes.exists("max_downgrade_time")) {
        attributes["shell_time"] = attributes["max_downgrade_time"];
        attributes.erase("max_downgrade_time");
    }

    static const std::unordered_map<std::string, Sprite_Factory> factories = {
        {"eato", Make_Sprite<Eato>},
        {"furball", Make_Sprite<Furball>},
        {"turtle", Make_Sprite<Army>},
        {"army", Make_Sprite<Army>},
        {"shell", Make_Sprite<Shell>},
        {"turtleboss", Make_Sprite<TurtleBoss>},
        {"flyon", Make_Sprite<Flyon>},
        {"thromp", Make_Sprite<Thromp>},
        {"rokko", Make_Sprite<Rokko>},
        {"krush", Make_Sprite<Krush>},
        {"gee", Make_Sprite<Gee>},
        {"bat", Make_Sprite<Bat>},
        {"furbot", Make_Sprite<Furbot>},
        {"wraith", Make_Sprite<Wraith>},
        {"snappy", Make_Sprite<Snappy>},
        {"spika", Make_Sprite<Spika>},
        {"static", Make_Sprite<StaticEnemy>},
        {"spikeball", Make_Sprite<Spikeball>},
        {"pip", Make_Sprite<Pip>},
        {"beetle_barrage", Make_Sprite<BeetleBarrage>},
        {"beetle", Make_Sprite<Beetle>},
        {"larry", Make_Sprite<Larry>},
        {"doom_larry", Make_Sprite<DoomLarry>},
    };
    const auto factory = factories.find(type);
    if (factory == factories.end()) {
        cerr << "Warning: Unknown level enemy type: " << type << endl;
        return {};
    }

    auto* enemy = factory->second(attributes, p_sprite_manager);
    if (type == "thromp" && engine_version < 25) {
        auto* thromp = static_cast<Thromp*>(enemy);
        thromp->Set_Max_Distance(thromp->m_max_distance + 36);
    }
    return {enemy};
}

std::vector<Sprite*> LevelLoader::Create_Sounds_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // if V.1.9 and lower : move y coordinate bottom to 0
    if (engine_version < 35 && attributes.exists("posy"))
        attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);

    result.push_back(new RandomSound(attributes, p_sprite_manager));

    return result;
}

std::vector<Sprite*> LevelLoader::Create_Particle_Emitters_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // Note : If you relocate images don't forget the global effect

    //Fix old emitter definitions
    if (attributes.exists("pos_x"))
        attributes["posx"] =  attributes["pos_x"];
    if (attributes.exists("pos_y"))
        attributes["posy"] =  attributes["pos_y"];
    if (attributes.exists("size_x"))
        attributes["sizex"] =  attributes["size_x"];
    if (attributes.exists("size_y"))
        attributes["sizey"] =  attributes["size_y"];

    // if V.1.9 and lower : move y coordinate bottom to 0
    if (engine_version < 35 && attributes.exists("posy"))
        attributes["posy"] = float_to_string(string_to_float(attributes["posy"]) - 600.0f);

    // if V.1.9 and lower : change fire_1 animation to particles
    if (engine_version < 37) {
        attributes.relocate_image("animation/fire_1/1.png", "animation/particles/fire_1.png", "file");
        attributes.relocate_image("animation/fire_1/2.png", "animation/particles/fire_2.png", "file");
        attributes.relocate_image("animation/fire_1/3.png", "animation/particles/fire_3.png", "file");
        attributes.relocate_image("animation/fire_1/4.png", "animation/particles/fire_4.png", "file");
    }

    // if V.1.9 and lower : change file to image
    if (engine_version < 38 && attributes.exists("file")) {
        attributes["image"] = attributes["file"];
        attributes.erase("file");
    }

    if (attributes.exists("image") && !attributes.exists("particle_image")) {
        attributes["particle_image"] = attributes["image"] ;
        attributes.erase("image");
    }

    ParticleEmitter* p_emitter = new ParticleEmitter(attributes, p_sprite_manager);
    // set to not spawned
    p_emitter->Set_Spawned(false);

    result.push_back(p_emitter);

    return result;
}

// if V.1.9 and lower : convert global effect to an advanced particle emitter
std::vector<Sprite*> LevelLoader::Create_Global_Effects_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // if V.0.99.4 and lower : change lieftime mod to time to live
    if (engine_version < 21 && !attributes.exists("time_to_live")) {
        attributes["time_to_live"] = float_to_string(attributes.fetch<float>("lifetime_mod", 20.0f) * 0.3f);
        attributes.erase("lifetime_mod");
    }

    // if V.0.99.7 and lower : change creation speed to emitter iteration interval
    if (engine_version < 22 && !attributes.exists("emitter_iteration_interval")) {
        attributes["emitter_iteration_interval"] = float_to_string((1.0f / attributes.fetch<float>("creation_speed", 0.3f)) * 0.032f);
        attributes.erase("creation_speed");
    }

    if (attributes.exists("image") && !attributes.exists("particle_image")) {
        attributes["particle_image"] = attributes["image"] ;
        attributes.erase("image");
    }

    // if V.1.9 and lower : change fire_1 animation to particles
    if (engine_version < 37) {
        attributes.relocate_image("animation/fire_1/1.png", "animation/particles/fire_1.png", "particle_image");
        attributes.relocate_image("animation/fire_1/2.png", "animation/particles/fire_2.png", "particle_image");
        attributes.relocate_image("animation/fire_1/3.png", "animation/particles/fire_3.png", "particle_image");
        attributes.relocate_image("animation/fire_1/4.png", "animation/particles/fire_4.png", "particle_image");
    }

    // change disabled type to quota 0
    if (attributes.exists("type") && attributes["type"] == "0") {
        attributes["quota"] = "0";
        attributes.erase("type");
    }

    // rename attributes
    attributes["posx"]         = int_to_string(attributes.fetch<int>("rect_x", 0));
    attributes["posy"]         = int_to_string(attributes.fetch<int>("rect_y", 0) - 600);
    attributes["sizex"]        = int_to_string(attributes.fetch<int>("rect_w", game_res_w));
    attributes["sizey"]        = int_to_string(attributes.fetch<int>("rect_h", 0));
    attributes["pos_z"]         = float_to_string(attributes.fetch<float>("z", 0.12f));
    attributes["pos_z_rand"]    = float_to_string(attributes.fetch<float>("z_rand", 0.0f));
    attributes["emitter_time_to_live"] = "-1.0";
    if (!attributes.exists("time_to_live"))
        attributes["time_to_live"] = "0.7";
    attributes["emitter_interval"]  = float_to_string(attributes.fetch<float>("emitter_iteration_interval", 0.3f));
    attributes["size_scale"]        = float_to_string(attributes.fetch<float>("scale", 0.2f));
    attributes["size_scale_rand"]   = float_to_string(attributes.fetch<float>("scale_rand", 0.2f));
    attributes["vel"]               = float_to_string(attributes.fetch<float>("speed", 0.2f));
    attributes["vel_rand"]          = float_to_string(attributes.fetch<float>("speed_rand", 8.0f));
    attributes["angle_start"]       = float_to_string(attributes.fetch<float>("dir_range_start", 0.0f));
    attributes["angle_range"]       = float_to_string(attributes.fetch<float>("dir_range_size", 90.0f));
    attributes["const_rot_z"]       = float_to_string(attributes.fetch<float>("const_rotz", -5.0f));
    attributes["const_rot_z_rand"]  = float_to_string(attributes.fetch<float>("const_rotz_rand", 10.0f));

    ParticleEmitter* p_emitter = new ParticleEmitter(attributes, p_sprite_manager);
    p_emitter->Set_Spawned(false);

    // clip to the camera
    p_emitter->Set_Clip_Rect(GLRect(0.0f, 0.0f, static_cast<float>(game_res_w), static_cast<float>(game_res_h) + (attributes.fetch<int>("rect_y", 0) * -1)));
    p_emitter->Set_Based_On_Camera_Pos(true);

    result.push_back(p_emitter);
    return result;
}

std::vector<Sprite*> LevelLoader::Create_Balls_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;
    result.push_back(new Ball(attributes, p_sprite_manager));
    return result;
}

std::vector<Sprite*> LevelLoader::Create_Lavas_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;
    result.push_back(new Lava(attributes, p_sprite_manager));
    return result;
}

std::vector<Sprite*> LevelLoader::Create_Crates_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;
    result.push_back(new Crate(attributes, p_sprite_manager));
    return result;
}
