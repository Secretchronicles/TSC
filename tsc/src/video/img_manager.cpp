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

    // Add and remember index where it was stored
    ObjectManager<GLSurface>::Add(obj);
    auto [entry, inserted] = m_index_table.try_emplace(path_to_utf8(obj->m_path), objects.size() - 1);
    if (!inserted) {
        entry->second = objects.size() - 1;
        m_fireball_frames = {};
    }
}

GLSurface* ImageManager::Get_Pointer(const fs::path& path)
{
    std::unordered_map<std::string, size_t>::iterator iter =
        m_index_table.find(path_to_utf8(path));

    if (iter == m_index_table.end()) {
        // not found
        return NULL;
    }
    else {
        return objects[iter->second];
    }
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
    std::unordered_map<std::string, size_t>::iterator iter =
        m_index_table.find(path_to_utf8(path));

    if (iter == m_index_table.end()) {
        // not found
        return NULL;
    }
    else {
        return objects[iter->second]->Copy();
    }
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
    unsigned int file_count = m_saved_textures.size();

    // load back into hardware textures
    for (SavedTextureList::iterator itr = m_saved_textures.begin(); itr != m_saved_textures.end(); ++itr) {
        // get saved texture
        SavedTexture* soft_tex = (*itr);

        // load it
        soft_tex->m_base->Load_Software_Texture(soft_tex);
        // delete
        delete soft_tex;

        // count files
        loaded_files++;

        // draw
        if (draw_gui) {
            // update progress
            progress_bar->setProgress(static_cast<float>(loaded_files) / static_cast<float>(file_count));

            Loading_Screen_Draw();
        }
    }

    m_saved_textures.clear();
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
    if (array_num < objects.size()) {
        std::string filepath = path_to_utf8(objects[array_num]->m_path);
        objects.erase(objects.begin() + array_num);
        m_index_table.erase(filepath);
        m_fireball_frames = {};
    }

    if (delete_data) {
        delete objects[array_num];
    }

    return true;
}

bool ImageManager::Delete(GLSurface* obj, bool delete_data)
{
    std::string filepath = path_to_utf8(obj->m_path);
    if (ObjectManager::Delete(obj, delete_data)) {
        m_index_table.erase(filepath);
        m_fireball_frames = {};
        return true;
    }
    else {
        return false;
    }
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
    // stops GLSurface destructor from checking if GL texture id still in use
    Delete_Image_Textures();
    ObjectManager<GLSurface>::Delete_All();
    m_index_table.clear();
    m_fireball_frames = {};
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

ImageManager* pImage_Manager = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
