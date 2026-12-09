/***************************************************************************
 * img_set.cpp  -  Image set container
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

#include "../core/math/random.hpp"
#include "../core/game_core.hpp"
#include "../core/framerate.hpp"
#include "../video/gl_surface.hpp"
#include "../video/renderer.hpp"
#include "../core/i18n.hpp"
#include "../core/file_parser.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/math/utilities.hpp"
#include "../core/global_basic.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** ImageSet::FrameInfo *** *** *** *** *** *** *** *** *** *** */
ImageSet::FrameInfo::FrameInfo()
{
    m_time_min = 0;
    m_time_max = 0;
}

/* *** *** *** *** *** *** *** ImageSet::Parser *** *** *** *** *** *** *** *** *** *** */
ImageSet::Parser::Parser(uint32_t time)
    : m_time_min(time), m_time_max(time)
{
}

namespace {

bool Read_Integer(const std::string& text, int& value)
{
    const auto* end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, value);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

bool Read_Frame_Time(const std::string* parts, unsigned int count, uint32_t& minimum, uint32_t& maximum)
{
    int first, last;
    if (count == 0 || count > 2 || !Read_Integer(parts[0], first) || first < 0)
        return false;
    last = first;
    if (count == 2 && (!Read_Integer(parts[1], last) || last < first))
        return false;
    minimum = first;
    maximum = last;
    return true;
}

} // namespace

bool ImageSet::Parser::HandleMessage(const std::string* parts, unsigned int count, unsigned int /*line*/)
{
    if (parts[0] == "time")
        return Read_Frame_Time(parts + 1, count - 1, m_time_min, m_time_max);

    // Combine a relative frame filename with the image set's directory.
    FrameInfo info;
    const auto frame = utf8_to_path(parts[0]);
    info.m_filename = frame.is_absolute() ? frame : data_file.parent_path() / frame;
    info.m_time_min = m_time_min;
    info.m_time_max = m_time_max;

    for (unsigned int index = 1; index < count; ++index) {
        if (parts[index] == "time") {
            unsigned int arguments = 1;
            if (index + 2 < count && parts[index + 2] != "branch" && parts[index + 2] != "time")
                arguments = 2;
            if (arguments >= count - index ||
                !Read_Frame_Time(parts + index + 1, arguments, info.m_time_min, info.m_time_max))
                return false;
            index += arguments;
        }
        else if (parts[index] == "branch") {
            int target, chance;
            if (index + 2 >= count || !Read_Integer(parts[index + 1], target) ||
                !Read_Integer(parts[index + 2], chance) || chance < 0 || chance > 100)
                return false;
            info.m_branches.emplace_back(target, chance);
            index += 2;
        }
    }
    m_images.push_back(std::move(info));
    return true;
}

/* *** *** *** *** *** *** *** ImageSet::Surface *** *** *** *** *** *** *** *** *** *** */

ImageSet::Surface::Surface(void)
{
    m_image = NULL;
    m_time = 0;
}

ImageSet::Surface::~Surface(void)
{
    //
}

void ImageSet::Surface::Enter(void)
{
    // set random time for this frame
    m_time = m_info.m_time_min + Gameplay_Random(m_info.m_time_max - m_info.m_time_min + 1);
}

int ImageSet::Surface::Leave(void)
{
    // determine any branching to other frames
    if(m_info.m_branches.size() == 0)
        return -1;

    int rnd = Gameplay_Random(100) + 1; // 1 to 100 inclusive
    for(FrameInfo::ListType::iterator it = m_info.m_branches.begin(); it != m_info.m_branches.end(); ++it)
    {
        // first is frame number, second is percentage
        if(rnd <= it->second) {
            return it->first;
        }

        // remove that from rnd
        rnd = rnd - it->second;
    }

    // no branch
    return -1;
}

/* *** *** *** *** *** *** *** ImageSet *** *** *** *** *** *** *** *** *** *** */

ImageSet::ImageSet()
{
    // animation data
    m_curr_img = -1;
    m_anim_enabled = false;
    m_anim_img_start = 0;
    m_anim_img_end = 0;
    m_anim_time_default = 1000;
    m_anim_counter = 0;
    m_anim_last_update = pFramerate->m_update_serial - 1;
    m_anim_mod = 1.0f;
}

ImageSet::~ImageSet()
{
}

void ImageSet::Add_Image(GLSurface* image, uint32_t time /* = 0 */)
{
    // set to default time
    if (time == 0) {
        time = m_anim_time_default;
    }

    Surface obj;
    obj.m_image = image;
    obj.m_time = time;

    // we may not be adding from an image set, so set up some initial information
    obj.m_info.m_time_min = time;
    obj.m_info.m_time_max = time;

    m_images.push_back(obj);
}

bool ImageSet::Add_Image_Set(const std::string& name, boost::filesystem::path path, uint32_t time /* = 0 */, int* start_num /* = NULL */, int* end_num /* = NULL */)
{
    int start, end;
    boost::filesystem::path filename;

    // Set to -1 until added
    if(start_num)
        *start_num = -1;

    if(end_num)
        *end_num = -1;

    start = m_images.size();
    if (Lowercase_File_Extension(path) == ".png") {
        // Adding a single image
        filename = path;
        GLSurface* surface = pVideo->Get_Surface(path);
        if(surface) {
            Add_Image(surface, time);
        }
    }
    else {
        // Parse the animation file
        filename = path.is_absolute() ? path : pResource_Manager->Get_Game_Pixmap(path_to_utf8(path));

        boost::system::error_code error;
        if (!fs::is_regular_file(filename, error)) {
            cerr << "Warning: Unable to load image set: " << name << " " << Get_Identity() << endl;
            return false;
        }

        Parser parser(time);
        if(!parser.Parse(filename, true)) {
            cerr << "Warning: Unable to parse image set: " << filename << endl;
            return false;
        }

        if(parser.m_images.size() == 0) {
            cerr << "Warning: Empty image set: " << filename << endl;
            return false;
        }

        // A missing frame must not change the meaning of authored branch numbers.
        std::vector<int> loaded_indices(parser.m_images.size(), -1);
        for (std::size_t index = 0; index < parser.m_images.size(); ++index) {
            const auto& frame = parser.m_images[index];
            if (auto* surface = pVideo->Get_Surface(frame.m_filename)) {
                loaded_indices[index] = static_cast<int>(m_images.size()) - start;
                Add_Image(surface, frame.m_time_min);
                m_images.back().m_info = frame;
            }
        }
        for (std::size_t index = start; index < m_images.size(); ++index) {
            for (auto& branch : m_images[index].m_info.m_branches) {
                const int target = branch.first;
                branch.first = target >= 0 && static_cast<std::size_t>(target) < loaded_indices.size()
                    ? loaded_indices[target] : -1;
            }
        }
    }
    end = m_images.size() - 1;

    // Add the item
    if(end >= start) {
        m_named_ranges[name] = std::pair<int, int>(start, end);

        if(start_num)
            *start_num = start;

        if(end_num)
            *end_num = end;

        return true;
    }
    else {
        cerr << "Warning: No image set added: " << filename << endl;
        return false;
    }
}

bool ImageSet::Set_Image_Set(const std::string& name, bool new_startimage /* =false */)
{
    NameMap::iterator it = m_named_ranges.find(name);

    if(it == m_named_ranges.end()) {
        // Keep the current frame and animation when the requested set is unavailable.
        cerr << "Warning: Named image set not found: " << name << " " << Get_Identity() << endl;
        return false;
    }
    else {
        int start = it->second.first;
        int end = it->second.second;

        Set_Image_Num(start, new_startimage);
        Set_Animation_Image_Range(start, end);
        Set_Animation((end > start)); // True if more than one image
        Reset_Animation();

        // Enter in Update_Animation only calls after leaving the current
        // frame, so we need to call the initial Enter here.
        if(start >= 0 && start < static_cast<int>(m_images.size())) {
            m_images[start].Enter();
        }

        return true;
    }
}

void ImageSet::Set_Image_Num(const int num, bool new_startimage /* = false */)
{
    if (m_curr_img == num && (!new_startimage || num < 0)) {
        return;
    }

    if (num >= static_cast<int>(m_images.size())) {
        TSC_DEBUG_LOG("Warning : Object image number " << num << " outside the array size "
                      << m_images.size() << " " << Get_Identity() << "\n");
        return;
    }

    m_curr_img = num;

    if (m_curr_img < 0) {
        // BUG: Setting m_image to NULL may crash if code direclty access m_image such as m_image->m_w
        // This may happen if a loaded image set does not exist but the code still calls Set_Image_Set
        // then tries to acces m_image. Perhaps this should set some type of blank image instead.
        Set_Image_Set_Image(NULL, new_startimage);
    }
    else {
        Set_Image_Set_Image(m_images[m_curr_img].m_image, new_startimage);
    }
}

GLSurface* ImageSet::Get_Image(const unsigned int num) const
{
    if (num >= m_images.size()) {
        return NULL;
    }

    return m_images[num].m_image;
}

void ImageSet::Clear_Images(bool reset_image/*=false*/, bool reset_startimage/*=false*/)
{
    m_curr_img = -1;
    m_images.clear();
    m_named_ranges.clear();

    if(reset_image) {
        Set_Image_Set_Image(NULL, reset_startimage);
    }
}

void ImageSet::Update_Animation(void)
{
    // prevent calling twice within the same update cycle
    if (m_anim_last_update == pFramerate->m_update_serial) {
        return;
    }
    m_anim_last_update = pFramerate->m_update_serial;

    if (!m_anim_enabled || m_anim_paused || m_anim_img_end == 0 || m_images.empty()) {
        return;
    }

    // Some frames may be missing, even if the caller uses a fixed frame range.
    const int last_frame = std::min(m_anim_img_end, static_cast<int>(m_images.size()) - 1);
    if (m_anim_img_start < 0 || last_frame < m_anim_img_start) {
        return;
    }

    m_anim_counter += pFramerate->m_elapsed_ticks;

    // out of range
    if (m_curr_img < 0 || m_curr_img >= static_cast<int>(m_images.size())) {
        cerr << "Warning: Animation image " << m_curr_img << " for " << Get_Identity() << " out of range (max " << (m_images.size() - 1) << "). Forcing start image." << endl;
        Set_Image_Num(m_anim_img_start);
        return;
    }

    Surface& image = m_images[m_curr_img];

    if (static_cast<uint32_t>(m_anim_counter * m_anim_mod) >= image.m_time) {
        // leave old image
        const int branch_target = image.Leave();
        if (branch_target >= 0 && branch_target <= last_frame - m_anim_img_start) {
            Set_Image_Num(m_anim_img_start + branch_target);
        }
        else if (m_curr_img >= last_frame) {
            Set_Image_Num(m_anim_img_start);
        }
        else {
            Set_Image_Num(m_curr_img + 1);
        }

        // enter new image after updating animation counter
        m_anim_counter = static_cast<uint32_t>(m_anim_counter * m_anim_mod) - image.m_time;
        m_images[m_curr_img].Enter();
    }

    return;
}

void ImageSet::Set_Time_All(const uint32_t time, const bool default_time /* = false */)
{
    for (SurfaceList::iterator itr = m_images.begin(); itr != m_images.end(); ++itr) {
        Surface& obj = (*itr);
        obj.m_time = time;
        obj.m_info.m_time_min = time;
        obj.m_info.m_time_max = time;
    }

    if (default_time) {
        Set_Default_Time(time);
    }
}

/* static */
GLSurface* ImageSet::Fetch_Single_Image(const fs::path& path, int idx /*= 0*/)
{
    SimpleImageSet images;

    // Create the image set, then return the specified frame if it exists
    if(images.Add_Image_Set("main", path)) {
        // for a single image set added, the first frame is at 0
        return images.Get_Image(static_cast<unsigned int>(idx));
    }
    else {
        return NULL;
    }
}

/* *** *** *** *** *** *** SimpleImageSet *** *** *** *** *** *** *** *** *** */
SimpleImageSet::SimpleImageSet()
    : m_image(NULL)
{
}

SimpleImageSet::~SimpleImageSet()
{
}

std::string SimpleImageSet::Get_Identity(void)
{
    return m_identity;
}

void SimpleImageSet::Set_Image_Set_Image(GLSurface* new_image, bool new_startimage /*=false*/)
{
    m_image = new_image;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
