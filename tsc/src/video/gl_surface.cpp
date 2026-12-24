/***************************************************************************
 * gl_surface.cpp  -  OpenGL Surface class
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

#include "../video/gl_surface.hpp"
#include "../video/video.hpp"
#include "../video/renderer.hpp"
#include "../video/img_manager.hpp"
#include "../objects/sprite.hpp"
#include "../core/property_helper.hpp"
#include "../core/global_basic.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** *** GLSurface *** *** *** *** *** *** *** *** *** */

GLSurface::GLSurface(void)
{
    m_image = 0;

    m_int_x = 0;
    m_int_y = 0;
    m_start_w = 0;
    m_start_h = 0;
    m_w = 0;
    m_h = 0;
    m_tex_w = 0;
    m_tex_h = 0;

    // internal rotation data
    m_base_rot_x = 0;
    m_base_rot_y = 0;
    m_base_rot_z = 0;

    // collision data
    m_col_pos.m_x = 0;
    m_col_pos.m_y = 0;
    m_col_w = 0;
    m_col_h = 0;

    m_auto_del_img = true;
    m_managed = false;
    m_obsolete = false;

    // default massive type is passive
    m_massive_type = MASS_PASSIVE;

    m_ground_type = GROUND_NORMAL;

    destruction_function = NULL;
}

GLSurface::~GLSurface(void)
{
    // don't delete a managed OpenGL image if still in use by another managed GLSurface
    if (m_auto_del_img && glIsTexture(m_image) && (!m_managed || !Is_Texture_Use_Multiple())) {
        glDeleteTextures(1, &m_image);
    }

    if (destruction_function) {
        destruction_function(this);
    }
}

GLSurface* GLSurface::Copy(void) const
{
    // create copy image
    GLSurface* new_surface = new GLSurface();

    new_surface->Copy_Image_Data(*this);

    return new_surface;
}

void GLSurface::Copy_Image_Data(const GLSurface& source)
{
    // data
    m_particle_texture.reset();
    m_image = source.m_image;
    m_int_x = source.m_int_x;
    m_int_y = source.m_int_y;
    m_start_w = source.m_start_w;
    m_start_h = source.m_start_h;
    m_w = source.m_w;
    m_h = source.m_h;
    m_tex_h = source.m_tex_h;
    m_tex_w = source.m_tex_w;
    m_base_rot_x = source.m_base_rot_x;
    m_base_rot_y = source.m_base_rot_y;
    m_base_rot_z = source.m_base_rot_z;
    m_col_pos = source.m_col_pos;
    m_col_w = source.m_col_w;
    m_col_h = source.m_col_h;
    m_path = source.m_path;
    m_real_png_path = source.m_real_png_path;

    // settings
    m_obsolete = source.m_obsolete;
    m_editor_tags = source.m_editor_tags;
    m_name = source.m_name;
    m_massive_type = source.m_massive_type;
    Set_Ground_Type(source.m_ground_type);
}

void GLSurface::Blit(float x, float y, float z, SurfaceRequest* request /* = NULL */) const
{
    bool create_request = false;

    if (!request) {
        create_request = true;
        // create request
        request = new SurfaceRequest();
    }

    Blit_Data(request);

    // position
    request->m_pos_x += x;
    request->m_pos_y += y;
    request->m_pos_z = z;

    if (create_request) {
        // add request
        pRenderer->Add(request);
    }
}

void GLSurface::Blit_Data(SurfaceRequest* request) const
{
    // texture id
    request->m_texture_id = m_image;

    // position
    request->m_pos_x += m_int_x;
    request->m_pos_y += m_int_y;

    // size
    request->m_w = m_start_w;
    request->m_h = m_start_h;

    // rotation
    request->m_rot_x += m_base_rot_x;
    request->m_rot_y += m_base_rot_y;
    request->m_rot_z += m_base_rot_z;
}

void GLSurface::Save(const std::string& filename)
{
    if (!m_image) {
        cerr << "Couldn't save GLSurface : No Image Texture ID set" << endl;
        return;
    }

    // bind the texture
    glBindTexture(GL_TEXTURE_2D, m_image);

    // create image data
    GLubyte* data = new GLubyte[m_tex_w * m_tex_h * 4];
    // read texture
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, static_cast<GLvoid*>(data));
    // save
    pVideo->Save_Surface(filename, data, m_tex_w, m_tex_h);
    // clear data
    delete[] data;
}

void GLSurface::Set_Ground_Type(GroundType gtype)
{
    m_ground_type = gtype;
}

bool GLSurface::Is_Texture_Use_Multiple(void) const
{
    for (GLSurfaceList::iterator itr = pImage_Manager->objects.begin(); itr != pImage_Manager->objects.end(); ++itr) {
        GLSurface* obj = (*itr);

        if (obj == this) {
            continue;
        }

        if (obj->m_image == m_image) {
            return true;
        }
    }

    return false;
}

std::shared_ptr<const sf::Texture> GLSurface::Get_Particle_Texture()
{
    if (m_particle_texture && m_particle_texture_source == m_image)
        return m_particle_texture;
    if (!m_image || !m_tex_w || !m_tex_h)
        return {};

    // Share an SFML texture across batches for this surface. Restore the
    // old GL binding because the rest of the renderer still uses it.
    GLint previous_binding = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous_binding);
    glBindTexture(GL_TEXTURE_2D, m_image);
    GLint min_filter = 0;
    glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &min_filter);
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(m_tex_w) * m_tex_h * 4);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, previous_binding);

    auto texture = std::make_shared<sf::Texture>();
    if (!texture->resize({m_tex_w, m_tex_h}))
        return {};
    texture->update(pixels.data());
    texture->setSmooth(true);
    if (min_filter == GL_LINEAR_MIPMAP_LINEAR)
        (void)texture->generateMipmap();
    m_particle_texture_source = m_image;
    m_particle_texture = texture;
    return m_particle_texture;
}

std::unique_ptr<SavedTexture> GLSurface::Get_Software_Texture(bool only_filename /* = false */)
{
    auto soft_tex = std::make_unique<SavedTexture>();

    // hardware texture to software texture
    if (!only_filename) {
        // bind the texture
        glBindTexture(GL_TEXTURE_2D, m_image);

        // texture settings
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &soft_tex->m_width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &soft_tex->m_height);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &soft_tex->m_format);

        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &soft_tex->m_wrap_s);
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &soft_tex->m_wrap_t);
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &soft_tex->m_min_filter);
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &soft_tex->m_mag_filter);

        unsigned int bpp;

        if (soft_tex->m_format == GL_RGBA) {
            bpp = 4;
        }
        else if (soft_tex->m_format == GL_RGB) {
            bpp = 3;
        }
        else {
            bpp = 4;
            cerr << "Warning: GLSurface :: Get_Software_Texture : Unknown format" << endl;
        }

        // texture data
        soft_tex->m_pixels = new GLubyte[soft_tex->m_width * soft_tex->m_height * bpp];

        glGetTexImage(GL_TEXTURE_2D, 0, soft_tex->m_format, GL_UNSIGNED_BYTE, soft_tex->m_pixels);
    }

    // surface pointer
    soft_tex->m_base = this;

    return soft_tex;
}

void GLSurface::Load_Software_Texture(SavedTexture* soft_tex)
{
    if (!soft_tex) {
        return;
    }

    m_particle_texture.reset();

    // software texture
    if (soft_tex->m_pixels) {
        GLuint tex_id;
        glGenTextures(1, &tex_id);

        glBindTexture(GL_TEXTURE_2D, tex_id);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, soft_tex->m_wrap_s);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, soft_tex->m_wrap_t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, soft_tex->m_min_filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, soft_tex->m_mag_filter);

        // check if mipmaps are enabled
        bool mipmaps = false;

        // if mipmaps are enabled
        if (soft_tex->m_min_filter == GL_LINEAR_MIPMAP_LINEAR) {
            mipmaps = true;
        }

        // Create Hardware Texture
        pVideo->Create_GL_Texture(soft_tex->m_width, soft_tex->m_height, soft_tex->m_pixels, mipmaps);

        m_image = tex_id;
    }
    // load from file
    else {
        GLSurface* surface_copy = pVideo->Load_GL_Surface(m_path);

        if (!surface_copy) {
            cerr << "Warning: GLSurface :: Load_Software_Texture " << m_path.c_str() << " loading failed" << endl;
            return;
        }

        // Update the shared surface in place, including the dimensions and
        // offsets calculated from the settings file. Keep its ownership flags
        // and destruction callback, since sprites still point to this surface.
        Copy_Image_Data(*surface_copy);
        // keep hardware texture
        surface_copy->m_auto_del_img = false;
        // delete copy
        delete surface_copy;
    }
}

fs::path GLSurface::Get_Path()
{
    return m_path;
}

fs::path GLSurface::Get_Real_PNG_Path()
{
    return m_real_png_path;
}

void GLSurface::Set_Destruction_Function(void (*nfunction)(GLSurface*))
{
    destruction_function = nfunction;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
