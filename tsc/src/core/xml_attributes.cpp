/***************************************************************************
 * xml_attributes.cpp - XML attributes editing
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

#include "xml_attributes.hpp"
#include "filesystem/resource_manager.hpp"
#include "property_helper.hpp"

namespace TSC {

void XmlAttributes::relocate_image(const std::string& filename_old, const std::string& filename_new, const std::string& attribute_name /* = "image" */)
{
    const auto current = find(attribute_name);
    if (current == end())
        return;

    // Headless conversion can resolve relative artwork names without loading game data.
    if (current->second == filename_old ||
        (pResource_Manager &&
         current->second == path_to_utf8(pResource_Manager->Get_Game_Pixmaps_Directory() / filename_old))) {
        current->second = filename_new;
    }
}

void XmlAttributes::Normalize_Relative_Asset_Path(const std::string& key, [[maybe_unused]] const char* data_subdirectory)
{
    const auto entry = find(key);
    if (entry == end())
        return;
    auto& name = entry->second;
    if (name.find('\\') == std::string::npos || name.front() == '/' || name.front() == '\\' ||
        (name.size() > 1 && name[1] == ':'))
        return;
#ifndef _WIN32
    // A backslash can also be a literal filename character on Unix.
    const auto directory = pResource_Manager ? pResource_Manager->Get_Game_Data_Directory()
                                             : ResourceManager().Get_Game_Data_Directory();
    boost::system::error_code error;
    if (boost::filesystem::is_regular_file(directory / data_subdirectory / utf8_to_path(name), error))
        return;
#endif
    std::replace(name.begin(), name.end(), '\\', '/');
}

void XmlAttributes::Upgrade_Grey_Slider_Artwork(bool platform)
{
    relocate_image("slider/grey_1/slider_left.png", "ground/green_1/slider/1/brown/left.png",
                   platform ? "image_top_left" : "image");
    relocate_image("slider/grey_1/slider_middle.png", "ground/green_1/slider/1/brown/middle.png",
                   platform ? "image_top_middle" : "image");
    relocate_image("slider/grey_1/slider_right.png", "ground/green_1/slider/1/brown/right.png",
                   platform ? "image_top_right" : "image");
}

float XmlAttributes::Upgrade_Level_Y(float position, int engine_version)
{
    return engine_version < 35 ? position - 600.0f : position;
}

void XmlAttributes::Upgrade_Level_Y_Property(int engine_version, const std::string& key)
{
    const auto value = find(key);
    if (engine_version < 35 && value != end())
        value->second = float_to_string(Upgrade_Level_Y(string_to_float(value->second), engine_version));
}

bool XmlAttributes::exists(const std::string& key)
{
    if (count(key) > 0)
        return true;
    else
        return false;
}
}
