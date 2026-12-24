/***************************************************************************
 * gl_surface.h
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

#ifndef TSC_GL_SURFACE_HPP
#define TSC_GL_SURFACE_HPP

#include "../core/global_basic.hpp"
#include "../core/math/point.hpp"
#include <SFML/Graphics/Texture.hpp>
#include <memory>

namespace TSC {

    /* *** *** *** *** *** *** *** *** OpenGL Surface *** *** *** *** *** *** *** *** *** */

    class GLSurface {
    public:
        GLSurface(void);
        ~GLSurface(void);

        /* Blit the surface on the given position
         * if request is NULL automatically creates the request
        */
        void Blit(float x, float y, float z, SurfaceRequest* request = NULL) const;
        // Blit only the surface data on the given request
        void Blit_Data(SurfaceRequest* request) const;
        std::shared_ptr<const sf::Texture> Get_Particle_Texture();

        // Copy GLSurface and return it
        GLSurface* Copy(void) const;

        // Save the texture to a file
        void Save(const std::string& filename);

        // Set the ground type
        void Set_Ground_Type(GroundType gtype);

        // Check if the OpenGL texture is used by another GLSurface
        bool Is_Texture_Use_Multiple(void) const;

        /* Return a software texture copy
         * only_filename: if set doesn't save the software texture but only the filename
        */
        std::unique_ptr<SavedTexture> Get_Software_Texture(bool only_filename = false);
        // Load a software texture
        void Load_Software_Texture(SavedTexture* soft_tex);

        // Return the filename if created from a file, otherwise an
        // empty boost::filesystem::path instance.
        boost::filesystem::path Get_Path();
        // Like Get_Path(), but returns the path to the fully resolved PNG
        // file that was actually loaded, with all "base" commands and
        // .settings<->.png mappings resolved.
        boost::filesystem::path Get_Real_PNG_Path();
        // Set a function called on destruction
        void Set_Destruction_Function(void (*nfunction)(GLSurface*));

        // GL texture number
        GLuint m_image;
        // internal drawing offset
        float m_int_x;
        float m_int_y;
        // starting drawing dimension without modifications like rotation and scaling
        float m_start_w;
        float m_start_h;
        // final drawing dimension
        float m_w;
        float m_h;
        // texture dimension
        unsigned int m_tex_w;
        unsigned int m_tex_h;
        // internal rotation
        float m_base_rot_x;
        float m_base_rot_y;
        float m_base_rot_z;
        // image collision data
        GLPoint m_col_pos;
        float m_col_w;
        float m_col_h;

        // origin if created from a file
        // Note this may be set to a .settings file
        boost::filesystem::path m_path;
        // Like m_path, but this is always set to the fully resolved path
        // of the actual PNG file, i.e. it has any .settings<->.png file
        // mappings resolved as well as any "base" commands in a .settings file.
        // In other words: This is the PNG file that was loaded.
        boost::filesystem::path m_real_png_path;
        // should the image be deleted
        bool m_auto_del_img;
        // if managed over the image manager
        bool m_managed;
        // if the image is tagged as obsolete
        bool m_obsolete;

        // editor tags
        std::string m_editor_tags;
        // name
        std::string m_name;
        // default sprite massivity
        MassiveType m_massive_type;
        // ground type
        GroundType m_ground_type;
    private:
        void Copy_Image_Data(const GLSurface& source);
        std::shared_ptr<const sf::Texture> m_particle_texture;
        GLuint m_particle_texture_source = 0;
        // function called on destruction
        void (*destruction_function)(GLSurface*);
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
