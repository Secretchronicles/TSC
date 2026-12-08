/***************************************************************************
 * level_loader.hpp - loading level XML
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

#ifndef TSC_LEVEL_LOADER_HPP
#define TSC_LEVEL_LOADER_HPP
#include <functional>
#include "../core/global_game.hpp"
#include "../core/xml_attributes.hpp"
#include "level.hpp"

namespace TSC {

    /**
     * This class is used to construct a level from a given XML file.
     * While technically all its code could be included in Level directly,
     * having it as a separate class is much cleaner and doesn’t clutter Level
     * with all the parsing stuff which is for the actual work as a Level
     * represenative quite unimportant.
     *
     * A loader builds one level. The caller takes ownership after parsing;
     * if parsing fails, the loader destroys the partial level.
     */
    class LevelLoader: public xmlpp::SaxParser {
    public:
        // Takes the sprite’s main XML tag name, a list of parsed <property> elements
        // and the level’s engine version and creates a Sprite instance from that.
        // That is, the return value usually is a std::vector with a single Sprite
        // in it, but sometimes (notably on backward compatibility), a single XML
        // element breaks up into multiple sprites you then get back all in that vector.
        // This method is static, because it must be accessible from the savegame loader
        // as well.
        static std::vector<Sprite*> Create_Level_Objects_From_XML_Tag(const std::string& name, XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager);

        static bool Is_Object_Tag(const std::string& name);

        explicit LevelLoader(std::function<void()> progress = {});
        virtual ~LevelLoader();

        struct Source {
            struct Tag {
                std::string name;
                XmlAttributes properties;
            };
            std::vector<Tag> tags;
            std::string script;
            std::string xml;
            int engine_version = 0;
        };

        // Parse XML while optionally retaining the authored data for a fresh load.
        void parse_file(boost::filesystem::path filename, Source* source = nullptr);
        void Parse_Text(const boost::filesystem::path& filename, const std::string& xml, Source* source = nullptr);
        static Source Read_Source(const boost::filesystem::path& filename);
        static void Refresh_Authored_Object_Keys(Level& level, const boost::filesystem::path& filename);
        static std::string Upgrade_Level_XML(const boost::filesystem::path& filename);
        void Load_Source(boost::filesystem::path filename, const Source& source);
        std::unique_ptr<Level> Take_Level();

    protected: // SAX parser callbacks
        virtual void on_start_element(const Glib::ustring& name, const xmlpp::SaxParser::AttributeList& properties);
        virtual void on_end_element(const Glib::ustring& name);
        virtual void on_characters(const Glib::ustring& text);
        void on_cdata_block(const Glib::ustring& text) override;

    private:
        static Source Parse_Source(const boost::filesystem::path& filename, std::string xml);
        void Apply_Tag(const std::string& name);
        void Parse_Tag_Information();
        void Parse_Tag_Settings();
        void Parse_Tag_Background();
        void Parse_Tag_Player();
        void Parse_Level_Object_Tag(const std::string& name);

        std::function<void()> m_progress;
        // The Level instance we’re building
        std::unique_ptr<Level> mp_level;
        Source* m_recorded_source = nullptr;
        bool m_seen_information = false;
        bool m_reading_information = false;
        int m_authored_tag = 0;
        // The file we’re parsing
        boost::filesystem::path m_levelfile;
        // The <property> results we found before the current tag. The
        // value of the `name' attribute is mapped to the value of the
        // `value' attribute. on_end_element() must clear this at its end.
        XmlAttributes m_current_properties;
        // True if we’re currently parsing a <script> tag.
        bool m_in_script_tag;
        unsigned int m_xml_depth = 0;
    };

}

#endif
