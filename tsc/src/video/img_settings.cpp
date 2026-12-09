/***************************************************************************
 * img_settings.cpp  -  Image settings
 *
 * Copyright © 2005 - 2011 Florian Richter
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

#include "../video/img_settings.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/math/utilities.hpp"
#include "../core/math/size.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/global_basic.hpp"

#include <algorithm>
#include <charconv>
#include <memory>

using namespace std;

namespace TSC {

namespace {

// Bound inherited file reads across the entire user-authored settings tree.
constexpr std::size_t max_settings_inheritance_files = 64;

}

/* *** *** *** *** *** *** ImageSettingsData *** *** *** *** *** *** *** *** *** *** *** */

ImageSettingsData::ImageSettingsData(void)
{
    m_base_settings = false;

    m_int_x = 0;
    m_int_y = 0;
    m_col_rect.clear();
    m_width = 0;
    m_height = 0;
    m_rotation_x = 0;
    m_rotation_y = 0;
    m_rotation_z = 0;
    m_mipmap = false;

    m_massive_type = MASS_PASSIVE;
    m_ground_type = GROUND_NORMAL;
    m_obsolete = false;
}

ImageSettingsData::~ImageSettingsData(void)
{

}

SizeInt ImageSettingsData::Get_Surface_Size(const sf::Image* p_sf_image) const
{
    if (!p_sf_image) {
        return SizeInt();
    }

    // check if texture needs to get downscaled
    float new_w = static_cast<float>(Get_Power_of_2(p_sf_image->getSize().x));
    float new_h = static_cast<float>(Get_Power_of_2(p_sf_image->getSize().y));

    // if image settings dimension
    if (m_width > 0 && m_height > 0) {
        /* downscale to fit best for the current resolution
         * uses the first dimension which is not smaller as the default scale
        */
        while (new_w * 0.5f > m_width * global_upscalex && new_h * 0.5f > m_height * global_upscaley) {
            new_w *= 0.5f;
            new_h *= 0.5f;
        }

        // if texture detail below low
        if (pVideo->m_texture_quality < 0.25f) {
            // half size only if texture size is high
            if (new_w * 0.8f > m_width * global_upscalex && new_h * 0.8f > m_height * global_upscaley) {
                new_w *= 0.5f;
                new_h *= 0.5f;
            }
        }
    }

    return SizeInt(new_w, new_h);
}

std::string ImageSettingsData::Get_Display_Name() const
{
    if (m_name.empty()) {
        return {};
    }

    auto name = m_name;
    string_replace_all(name, "_", " ");
    return pgettext_expr("image name", name.c_str());
}

void ImageSettingsData::Apply(GLSurface* image) const
{
    // empty image
    if (!image) {
        cerr << "Error : surface for base " << path_to_utf8(m_base) << " does not exist" << endl;
        return;
    }

    image->m_int_x = static_cast<float>(m_int_x);
    image->m_int_y = static_cast<float>(m_int_y);

    if (m_width > 0) {
        image->m_start_w = static_cast<float>(m_width);
        image->m_w = image->m_start_w;
        image->m_col_w = image->m_w;
    }

    if (m_height > 0) {
        image->m_start_h = static_cast<float>(m_height);
        image->m_h = image->m_start_h;
        image->m_col_h = image->m_h;
    }

    if (m_col_rect.m_w > 0.0f && m_col_rect.m_h > 0.0f) {
        // position
        image->m_col_pos.m_x = m_col_rect.m_x;
        image->m_col_pos.m_y = m_col_rect.m_y;
        // dimension
        image->m_col_w = m_col_rect.m_w;
        image->m_col_h = m_col_rect.m_h;
    }

    // Equivalent angles must use the same collision and drawing transforms.
    const auto normalize_angle = [](int degrees) {
        const int angle = degrees % 360;
        return angle < 0 ? angle + 360 : angle;
    };
    const int rotation_x = normalize_angle(m_rotation_x);
    const int rotation_y = normalize_angle(m_rotation_y);
    const int rotation_z = normalize_angle(m_rotation_z);

    if (rotation_x != 0) {
        image->m_base_rot_x = static_cast<float>(rotation_x);

        //image->m_col_pos = image->m_col_pos.rotate3d( image->base_rotx, 1, 0, 0 );
        // mirror
        if (image->m_base_rot_x == 180.0f) {
            image->m_col_pos.m_y = image->m_h - (image->m_col_h + image->m_col_pos.m_y);
        }
    }

    if (rotation_y != 0) {
        image->m_base_rot_y = static_cast<float>(rotation_y);

        //image->m_col_pos = image->m_col_pos.rotate3d( image->base_roty, 0, 1, 0 );
        // mirror
        if (image->m_base_rot_y == 180.0f) {
            image->m_col_pos.m_x = image->m_w - (image->m_col_w + image->m_col_pos.m_x);
        }
    }

    if (rotation_z != 0) {
        image->m_base_rot_z = static_cast<float>(rotation_z);

        //image->m_col_pos = image->m_col_pos.rotate3d( image->m_base_rot_z, 0, 0, 1 );

        if (image->m_base_rot_z == 90.0f) {
            // rotate position
            GLPoint pos(image->m_int_x, image->m_int_y);
            pos = pos.rotate(GLPoint(image->m_w * 0.5f, image->m_h * 0.5f), image->m_base_rot_z);
            image->m_int_x = pos.m_y;
            image->m_int_y = pos.m_x - image->m_h;
            // rotate collision position
            float orig_x = image->m_col_pos.m_x;
            image->m_col_pos.m_x = image->m_h - (image->m_col_h + image->m_col_pos.m_y);
            image->m_col_pos.m_y = orig_x;

            // switch width and height
            float orig_w = image->m_w;
            image->m_w = image->m_h;
            image->m_h = orig_w;
            // switch collision width and height
            float orig_col_w = image->m_col_w;
            image->m_col_w = image->m_col_h;
            image->m_col_h = orig_col_w;
        }
        // mirror
        else if (image->m_base_rot_z == 180.0f) {
            image->m_col_pos.m_x = image->m_w - (image->m_col_w + image->m_col_pos.m_x);
            image->m_col_pos.m_y = image->m_h - (image->m_col_h + image->m_col_pos.m_y);
        }
        else if (image->m_base_rot_z == 270.0f) {
            // rotate position
            GLPoint pos(image->m_int_x, image->m_int_y);
            pos = pos.rotate(GLPoint(image->m_w * 0.5f, image->m_h * 0.5f), image->m_base_rot_z);
            image->m_int_x = pos.m_y - image->m_w;
            image->m_int_y = pos.m_x;
            // rotate collision position
            float orig_x = image->m_col_pos.m_x;
            image->m_col_pos.m_x = image->m_col_pos.m_y;
            image->m_col_pos.m_y = image->m_w - (image->m_col_w + orig_x);

            // switch width and height
            float orig_w = image->m_w;
            image->m_w = image->m_h;
            image->m_h = orig_w;
            // switch collision width and height
            float orig_col_w = image->m_col_w;
            image->m_col_w = image->m_col_h;
            image->m_col_h = orig_col_w;
        }
    }

    if (!m_editor_tags.empty()) {
        image->m_editor_tags = m_editor_tags;
    }

    if (!m_name.empty()) {
        image->m_name = Get_Display_Name();
    }

    if (m_massive_type > 0) {
        image->m_massive_type = m_massive_type;
    }

    image->m_ground_type = m_ground_type;
    image->m_obsolete = m_obsolete;
}

void ImageSettingsData::Apply_Base(const ImageSettingsData* base_settings_data)
{
    if (!base_settings_data->m_base.empty()) {
        m_base = base_settings_data->m_base;
        m_base_dir = base_settings_data->m_base_dir;
        m_base_settings = base_settings_data->m_base_settings;
    }

    m_int_x = base_settings_data->m_int_x;
    m_int_y = base_settings_data->m_int_y;
    m_col_rect = base_settings_data->m_col_rect;
    m_width = base_settings_data->m_width;
    m_height = base_settings_data->m_height;
    m_rotation_x = base_settings_data->m_rotation_x;
    m_rotation_y = base_settings_data->m_rotation_y;
    m_rotation_z = base_settings_data->m_rotation_z;
    m_mipmap = base_settings_data->m_mipmap;
    m_editor_tags = base_settings_data->m_editor_tags;
    m_name = base_settings_data->m_name;
    m_massive_type = base_settings_data->m_massive_type;
    m_ground_type = base_settings_data->m_ground_type;
    m_author = base_settings_data->m_author;

    // only set if this isn't obsolete
    if (!m_obsolete && base_settings_data->m_obsolete) {
        m_obsolete = true;
    }
}

/* *** *** *** *** *** *** ImageSettingsParser *** *** *** *** *** *** *** *** *** *** *** */

ImageSettingsParser::ImageSettingsParser(void)
    : Fileparser()
{
    m_settings_temp = NULL;
    m_load_base = true;
}

ImageSettingsParser::~ImageSettingsParser(void)
{
    //
}

ImageSettingsData* ImageSettingsParser::Get(const boost::filesystem::path& filename, bool load_base_settings /* = true */)
{
    m_settings_files_read = 1;
    return Read(filename, load_base_settings);
}

ImageSettingsData* ImageSettingsParser::Read(const fs::path& filename, bool load_base_settings)
{
    m_load_base = load_base_settings;
    m_settings_temp = new ImageSettingsData();
    m_settings_temp->m_dependencies.push_back(fs::absolute(filename));

    Parse(filename);
    ImageSettingsData* settings = m_settings_temp;
    m_settings_temp = NULL;
    return settings;
}

bool ImageSettingsParser::HandleMessage(const std::string* parts, unsigned int count, unsigned int line)
{
    auto read_integer = [&](unsigned int index, int& value) {
        const auto& text = parts[index];
        const char* begin = text.data();
        const char* end = begin + text.size();
        // from_chars accepts a minus sign, but needs an explicit skip for a leading plus.
        if (text.size() > 1 && text[0] == '+' && text[1] >= '0' && text[1] <= '9')
            ++begin;
        int parsed;
        const auto result = std::from_chars(begin, end, parsed);
        if (result.ec != std::errc{} || result.ptr != end) {
            cerr << path_to_utf8(data_file) << " : line " << line
                 << " Error : " << text << " is not a valid integer value" << endl;
            return false;
        }
        value = parsed;
        return true;
    };

    if (parts[0].compare("base") == 0) {
        if (count < 2 || count > 3) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 2-3 parameters" << endl;
            return false;
        }

        int inherit = 0;
        if (count == 3 && !read_integer(2, inherit)) {
            return false;
        }

        auto base_name = parts[1];
        auto base = utf8_to_path(base_name);
        auto base_dir = fs::absolute(data_file).parent_path();
#ifndef _WIN32
        if (!base.is_absolute() && base_name.find('\\') != std::string::npos && base_name.front() != '\\' &&
            !(base_name.size() > 1 && base_name[1] == ':')) {
            const auto has_local_asset = [&](const fs::path& directory) {
                boost::system::error_code error;
                return fs::is_regular_file(Find_File_With_Extension(directory / base, ".png"), error) ||
                       fs::is_regular_file(Find_File_With_Extension(directory / base, ".settings"), error);
            };
            // Prefer a real Unix filename containing backslashes over a Windows-style path.
            if (!has_local_asset(base_dir) &&
                !(pResource_Manager && has_local_asset(pResource_Manager->Get_Game_Pixmaps_Directory()))) {
                std::replace(base_name.begin(), base_name.end(), '\\', '/');
                base = utf8_to_path(base_name);
            }
        }
#endif
        std::unique_ptr<ImageSettingsData> base_settings;
        if (inherit && m_load_base) {
            const auto local_base = fs::absolute(base, base_dir);
            auto settings_file = Find_File_With_Extension(local_base, ".settings");
            const auto settings_key = [](const fs::path& filename) {
                boost::system::error_code error;
                if (!fs::is_regular_file(filename, error))
                    return fs::path();
                return fs::canonical(filename, error);
            };
            auto base_key = settings_key(settings_file);
            if (base_key.empty() && !base.is_absolute() && pResource_Manager) {
                const auto local_png = Find_File_With_Extension(local_base, ".png");
                boost::system::error_code local_error;
                if (!fs::is_regular_file(local_png, local_error)) {
                    const auto game_base = pResource_Manager->Get_Game_Pixmaps_Directory() / base;
                    const auto game_settings = Find_File_With_Extension(game_base, ".settings");
                    if (game_settings != settings_file) {
                        // A later local sidecar must be able to override this fallback.
                        m_settings_temp->m_dependencies.push_back(settings_file);
                        settings_file = game_settings;
                        base_key = settings_key(settings_file);
                    }
                }
            }
            if (!base_key.empty()) {
                boost::system::error_code error;
                ImageSettingsParser parser;
                parser.m_base_chain = m_base_chain;
                const fs::path current_key = fs::canonical(data_file, error);
                if (!error) {
                    parser.m_base_chain.insert(current_key);
                }
                if (parser.m_base_chain.count(base_key)) {
                    cerr << "Ignoring circular image settings inheritance: "
                         << path_to_utf8(data_file) << " -> " << path_to_utf8(settings_file) << endl;
                    return false;
                }

                if (m_settings_files_read >= max_settings_inheritance_files) {
                    cerr << "Ignoring image settings inheritance beyond "
                         << max_settings_inheritance_files << " files: "
                         << path_to_utf8(data_file) << " -> " << path_to_utf8(settings_file) << endl;
                }
                else {
                    parser.m_settings_files_read = m_settings_files_read + 1;
                    base_settings.reset(parser.Read(settings_file, true));
                    m_settings_files_read = parser.m_settings_files_read;
                    auto& dependencies = m_settings_temp->m_dependencies;
                    dependencies.insert(dependencies.end(), base_settings->m_dependencies.begin(),
                                        base_settings->m_dependencies.end());
                }
            }
            else {
                m_settings_temp->m_dependencies.push_back(settings_file);
            }
        }

        // A circular directive must leave the preceding base image intact.
        m_settings_temp->m_base = std::move(base);
        m_settings_temp->m_base_dir = std::move(base_dir);
        m_settings_temp->m_base_settings = (inherit != 0);
        if (base_settings)
            m_settings_temp->Apply_Base(base_settings.get());
    }
    else if (parts[0].compare("int_x") == 0) {
        if (count != 2) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 2 parameters" << endl;
            return false;
        }

        return read_integer(1, m_settings_temp->m_int_x);
    }
    else if (parts[0].compare("int_y") == 0) {
        if (count != 2) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 2 parameters"  << endl;
            return false;
        }

        return read_integer(1, m_settings_temp->m_int_y);
    }
    else if (parts[0].compare("col_rect") == 0) {
        if (count != 5) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 5 parameters" << endl;
            return false;
        }

        int values[4];
        for (unsigned int i = 0; i < 4; ++i) {
            if (!read_integer(i + 1, values[i])) {
                return false;
            }
        }

        if (values[2] < 0 || values[3] < 0) {
            cerr << path_to_utf8(data_file) << " : line " << line
                 << " Error : " << parts[0] << " dimensions must be nonnegative" << endl;
            return false;
        }

        // Position and dimensions.
        m_settings_temp->m_col_rect = GLRect(static_cast<float>(values[0]), static_cast<float>(values[1]),
                                             static_cast<float>(values[2]), static_cast<float>(values[3]));
    }
    else if (parts[0] == "width" || parts[0] == "height") {
        if (count != 2) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 2 parameters" << endl;
            return false;
        }

        int dimension;
        if (!read_integer(1, dimension))
            return false;
        if (dimension < 0) {
            cerr << path_to_utf8(data_file) << " : line " << line
                 << " Error : " << parts[0] << " must be nonnegative" << endl;
            return false;
        }

        auto& current = parts[0] == "width" ? m_settings_temp->m_width : m_settings_temp->m_height;
        current = dimension;
    }
    else if (parts[0].compare("rotation") == 0) {
        if (count < 2 || count > 4) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 1-3 angles" << endl;
            return false;
        }

        int x = m_settings_temp->m_rotation_x;
        int y = m_settings_temp->m_rotation_y;
        int z = m_settings_temp->m_rotation_z;
        if (!read_integer(1, x) || (count > 2 && !read_integer(2, y)) ||
            (count > 3 && !read_integer(3, z))) {
            return false;
        }

        m_settings_temp->m_rotation_x = x;
        m_settings_temp->m_rotation_y = y;
        m_settings_temp->m_rotation_z = z;
    }
    else if (parts[0].compare("mipmap") == 0) {
        if (count != 2) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 2 parameters" << endl;
            return false;
        }

        int enabled;
        if (!read_integer(1, enabled)) {
            return false;
        }

        // Allow this setting to override an inherited or earlier value.
        m_settings_temp->m_mipmap = enabled != 0;
    }
    else if (parts[0].compare("editor_tags") == 0) {
        if (count != 2) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 2 parameters" << endl;
            return false;
        }

        m_settings_temp->m_editor_tags = parts[1];
    }
    else if (parts[0].compare("name") == 0) {
        if (count != 2) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 2 parameters" << endl;
            return false;
        }

        m_settings_temp->m_name = parts[1];
    }
    else if (parts[0] == "massivity" || parts[0] == "type") {
        if (count != 2) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 2 parameters" << endl;
            return false;
        }

        if (parts[0] == "type") {
            cerr << path_to_utf8(data_file) << " : line " << line
                 << " Warning: image setting 'type' is deprecated, use 'massivity' instead" << endl;
        }
        const auto value = Get_Massive_Type_Id(parts[1]);
        if (Get_Massive_Type_Name(value) != parts[1]) {
            cerr << path_to_utf8(data_file) << " : line " << line
                 << " Error : unknown massivity " << parts[1] << endl;
            return false;
        }
        m_settings_temp->m_massive_type = value;
    }
    else if (parts[0].compare("ground_type") == 0) {
        if (count != 2) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 2 parameters" << endl;
            return false;
        }

        const auto value = Get_Ground_Type_Id(parts[1]);
        if (Get_Ground_Type_Name(value) != parts[1]) {
            cerr << path_to_utf8(data_file) << " : line " << line
                 << " Error : unknown ground type " << parts[1] << endl;
            return false;
        }
        m_settings_temp->m_ground_type = value;
    }
    else if (parts[0].compare("author") == 0) {
        if (count != 2) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 2 parameters" << endl;
            return false;
        }

        m_settings_temp->m_author = parts[1];
    }
    else if (parts[0].compare("license") == 0) {
        // Ignore, this is only for human information
    }
    else if (parts[0].compare("obsolete") == 0) {
        if (count != 2) {
            cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error :" << endl;
            cerr << "Error : " << parts[0] << " needs 2 parameters" << endl;
            return false;
        }

        int enabled;
        if (!read_integer(1, enabled)) {
            return false;
        }

        // A later directive can clear an inherited obsolete flag.
        m_settings_temp->m_obsolete = enabled != 0;
    }
    else {
        cerr << path_to_utf8(Trim_Filename(data_file, false, false)) << " : line " << line << " Error : ";
        cerr << "Unknown Command : " << parts[0] << endl;
        return false;
    }

    return true;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

ImageSettingsParser* pSettingsParser = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
