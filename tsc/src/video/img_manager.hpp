/***************************************************************************
 * img_manager.h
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

#ifndef TSC_IMG_MANAGER_HPP
#define TSC_IMG_MANAGER_HPP

#include <array>
#include <memory>

#include "../core/global_basic.hpp"
#include "../video/video.hpp"
#include "../core/obj_manager.hpp"
#include "../video/gl_surface.hpp"

namespace TSC {

    /* *** *** *** *** *** SavedTexture *** *** *** *** *** *** *** *** *** *** *** *** */

// software texture data
    class SavedTexture {
    public:
        SavedTexture(void);
        ~SavedTexture(void);

        // base surface
        GLSurface* m_base;

        // pixel data
        GLubyte* m_pixels;

        // size
        GLint m_width;
        GLint m_height;
        // format
        GLint m_format;

        // settings
        GLint m_min_filter;
        GLint m_mag_filter;
        GLint m_wrap_s;
        GLint m_wrap_t;
    };

    typedef vector<std::unique_ptr<SavedTexture>> SavedTextureList;
    typedef vector<GLSurface*> GLSurfaceList;

    /* *** *** *** *** *** *** ImageManager *** *** *** *** *** *** *** *** *** *** *** */

//  Keeps track of all the images in memory
//
// Operators:
//  - ImageManager [path]
//  - ImageManager [identifier]
    class ImageManager : public ObjectManager<GLSurface> {
    public:
        ImageManager(void);
        virtual ~ImageManager(void);

        // Add a surface
        virtual void Add(GLSurface* obj);

        // Return the surface by path
        GLSurface* Get_Pointer(const boost::filesystem::path& path);

        GLSurface* Fireball_Frame(std::size_t index);
        const std::array<GLSurface*, 4>& Fireball_Frames();

        // Return the copied image
        GLSurface* Copy(const boost::filesystem::path& path);

        GLSurface* operator [](unsigned int identifier)
        {
            return ObjectManager<GLSurface>::Get_Pointer(identifier);
        }

        GLSurface* operator [](const std::string& path)
        {
            return Get_Pointer(path);
        }

        /* Save hardware textures in software memory
         * from_file: if set don't store in software memory but load again from file
         * draw_gui : if set use the loading screen gui for drawing
        */
        void Grab_Textures(bool from_file = false, bool draw_gui = false);

        /* Load the saved software textures back into hardware textures or
         * load textures from file if set
         * draw_gui : if set use the loading screen gui for drawing
        */
        void Restore_Textures(bool draw_gui = false);

        // Delete all surface textures, but keep object vector entries
        void Delete_Image_Textures(void);

        // Delete all hardware surfaces
        void Delete_Hardware_Textures(void);

        // Delete all Surfaces
        virtual void Delete_All(void);

        virtual bool Delete(size_t array_num, bool delete_data = true);
        virtual bool Delete(GLSurface* obj, bool delete_data = true);

        // highest opengl texture id found
        GLuint m_high_texture_id;

    private:
        // saved textures for reloading
        SavedTextureList m_saved_textures;

        std::unordered_map<std::string, GLSurface*> m_images_by_path;
        std::array<GLSurface*, 4> m_fireball_frames{};
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

// Image Manager
    extern ImageManager* pImage_Manager;

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
