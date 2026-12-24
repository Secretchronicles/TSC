/***************************************************************************
 * img_manager.cpp  -  Image Handler/Manager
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

#include "../video/img_manager.hpp"
#include "../video/renderer.hpp"
#include "../video/loading_screen.hpp"
#include "../core/i18n.hpp"
#include "../core/global_basic.hpp"
#include "../core/property_helper.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** SavedTexture *** *** *** *** *** *** *** *** *** *** *** *** */

SavedTexture::SavedTexture(void)
{
    m_base = NULL;
    m_pixels = NULL;

    m_width = 0;
    m_height = 0;
    m_format = 0;

    m_min_filter = 0;
    m_mag_filter = 0;
    m_wrap_s = 0;
    m_wrap_t = 0;
}

SavedTexture::~SavedTexture(void)
{
    if (m_pixels) {
        delete[] m_pixels;
    }
}

/* *** *** *** *** *** *** ImageManager *** *** *** *** *** *** *** *** *** *** *** */

ImageManager::ImageManager(void)
    : ObjectManager<GLSurface>()
{
    m_high_texture_id = 0;
}

ImageManager::~ImageManager(void)
{
    ImageManager::Delete_All();
}

void ImageManager::Add(GLSurface* obj)
{
    if (!obj) {
        return;
    }

    // it is now managed
    obj->m_managed = true;

    // A newer surface takes precedence when artwork is replaced.
    ObjectManager<GLSurface>::Add(obj);
    auto [entry, inserted] = m_images_by_path.try_emplace(path_to_utf8(obj->m_path), obj);
    if (!inserted) {
        entry->second = obj;
        m_fireball_frames = {};
    }
}

GLSurface* ImageManager::Get_Pointer(const fs::path& path)
{
    const auto image = m_images_by_path.find(path_to_utf8(path));
    return image == m_images_by_path.end() ? nullptr : image->second;
}

GLSurface* ImageManager::Fireball_Frame(std::size_t index)
{
    static constexpr std::array<const char*, 4> filenames = {
        "animation/particles/fire_1.png",
        "animation/particles/fire_2.png",
        "animation/particles/fire_3.png",
        "animation/particles/fire_4.png"
    };
    auto& frame = m_fireball_frames[index];
    if (!frame)
        frame = pVideo->Get_Surface(filenames[index]);
    return frame;
}

const std::array<GLSurface*, 4>& ImageManager::Fireball_Frames()
{
    for (std::size_t remaining = m_fireball_frames.size(); remaining > 0; --remaining)
        Fireball_Frame(remaining - 1);
    return m_fireball_frames;
}

GLSurface* ImageManager::Copy(const fs::path& path)
{
    const auto* image = Get_Pointer(path);
    return image ? image->Copy() : nullptr;
}

// Must be called on the loading screen, i.e. after Loading_Screen_Init() and
// before Loading_Screen_Exit().
void ImageManager::Grab_Textures(bool from_file /* = false */, bool draw_gui /* = false */)
{
    // progress bar
    CEGUI::ProgressBar* progress_bar = NULL;

    if (draw_gui) {
        // get progress bar
        progress_bar = static_cast<CEGUI::ProgressBar*>(CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->getChild("loadingroot/progress_bar"));
        progress_bar->setProgress(0);
        // set loading screen text
        Loading_Screen_Draw_Text(_("Saving Textures"));
    }

    unsigned int loaded_files = 0;
    unsigned int file_count = objects.size();

    // save all textures
    for (GLSurfaceList::iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        // get surface
        GLSurface* obj = (*itr);

        // skip surfaces with an already deleted texture
        if (!glIsTexture(obj->m_image)) {
            continue;
        }

        // get software texture and save it to software memory
        m_saved_textures.push_back(obj->Get_Software_Texture(from_file));
        // delete hardware texture
        if (glIsTexture(obj->m_image)) {
            glDeleteTextures(1, &obj->m_image);
        }

        // count files
        loaded_files++;

        // draw
        if (draw_gui) {
            // update progress
            progress_bar->setProgress(static_cast<float>(loaded_files) / static_cast<float>(file_count));

            Loading_Screen_Draw();
        }
    }
}

void ImageManager::Restore_Textures(bool draw_gui /* = false */)
{
    // progress bar
    CEGUI::ProgressBar* progress_bar = NULL;

    if (draw_gui) {
        // get progress bar
        progress_bar = static_cast<CEGUI::ProgressBar*>(CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->getChild("loadingroot/progress_bar"));
        progress_bar->setProgress(0);
        // set loading screen text
        Loading_Screen_Draw_Text(_("Restoring Textures"));
    }

    unsigned int loaded_files = 0;
    // If restoration throws, discard the remaining backups with this call.
    SavedTextureList backups;
    backups.swap(m_saved_textures);
    unsigned int file_count = backups.size();

    // load back into hardware textures
    for (auto& backup : backups) {
        backup->m_base->Load_Software_Texture(backup.get());
        backup.reset();

        // count files
        loaded_files++;

        // draw
        if (draw_gui) {
            // update progress
            progress_bar->setProgress(static_cast<float>(loaded_files) / static_cast<float>(file_count));

            Loading_Screen_Draw();
        }
    }
}

void ImageManager::Delete_Image_Textures(void)
{
    for (GLSurfaceList::iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        // get object
        GLSurface* obj = (*itr);

        if (obj->m_auto_del_img && glIsTexture(obj->m_image)) {
            glDeleteTextures(1, &obj->m_image);
        }
    }
}

bool ImageManager::Delete(size_t array_num, bool delete_data)
{
    if (array_num >= objects.size())
        return false;

    auto* surface = objects[array_num];
    // A pending restore must never write through a removed surface.
    m_saved_textures.erase(std::remove_if(m_saved_textures.begin(), m_saved_textures.end(),
        [surface](const auto& backup) { return backup->m_base == surface; }), m_saved_textures.end());
    auto image = m_images_by_path.find(path_to_utf8(surface->m_path));
    objects.erase(objects.begin() + array_num);
    if (image != m_images_by_path.end() && image->second == surface) {
        const auto previous = std::find_if(objects.rbegin(), objects.rend(), [surface](const GLSurface* candidate) {
            return candidate->m_path == surface->m_path;
        });
        if (previous != objects.rend())
            image->second = *previous;
        else
            m_images_by_path.erase(image);
    }
    m_fireball_frames = {};

    if (delete_data)
        delete surface;
    return true;
}

bool ImageManager::Delete(GLSurface* obj, bool delete_data)
{
    const auto image = std::find(objects.begin(), objects.end(), obj);
    return image != objects.end() && Delete(static_cast<std::size_t>(image - objects.begin()), delete_data);
}

void ImageManager::Delete_Hardware_Textures(void)
{
    // delete all hardware surfaces
    for (GLuint i = 0; i < m_high_texture_id; i++) {
        if (glIsTexture(i)) {
            cout << "ImageManager : deleting texture " << i << endl;
            glDeleteTextures(1, &i);
        }
    }

    m_high_texture_id = 0;
}

void ImageManager::Delete_All(void)
{
    m_saved_textures.clear();
    // stops GLSurface destructor from checking if GL texture id still in use
    Delete_Image_Textures();
    ObjectManager<GLSurface>::Delete_All();
    m_images_by_path.clear();
    m_fireball_frames = {};
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

ImageManager* pImage_Manager = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
