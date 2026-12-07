/***************************************************************************
 * renderer.cpp  -  Render Queueing
 *
 * Copyright © 2006 - 2011 Florian Richter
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

#include "../core/global_basic.hpp"
#include "../video/renderer.hpp"
#include "../core/game_core.hpp"
#include "../core/global_basic.hpp"

using namespace std;

namespace TSC {

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

const float doubled_pi = static_cast<float>(M_PI * 2.0f);
static GLuint last_bind_texture = 0;

/* *** *** *** *** *** *** RenderRequest *** *** *** *** *** *** *** *** *** *** *** */

RenderRequest::RenderRequest(void)
{
    m_type = REND_NOTHING;
    m_pos_z = 0.0f;
    m_render_count = 1;
}

RenderRequest::~RenderRequest(void)
{

}

void RenderRequest::Draw(void)
{
    // virtual
}

/* *** *** *** *** *** *** ClearRequest *** *** *** *** *** *** *** *** *** *** *** */

ClearRequest::ClearRequest(void)
    : RenderRequest()
{
    m_type = REND_CLEAR;
}

ClearRequest::~ClearRequest(void)
{

}

void ClearRequest::Draw(void)
{
    // clear screen
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    // clear the matrix (default position and orientation)
    glLoadIdentity();
}

/* *** *** *** *** *** *** RenderRequestAdvanced *** *** *** *** *** *** *** *** *** *** *** */

RenderRequestAdvanced::RenderRequestAdvanced(void)
    : RenderRequest()
{
    m_global_scale = true;
    m_no_camera = true;

    m_rot_x = 0.0f;
    m_rot_y = 0.0f;
    m_rot_z = 0.0f;

    m_blend_sfactor = GL_SRC_ALPHA;
    m_blend_dfactor = GL_ONE_MINUS_SRC_ALPHA;

    m_shadow_pos = 0.0f;
    m_shadow_color = static_cast<uint8_t>(0);

    m_combine_type = 0;
    m_combine_color[0] = 0.0f;
    m_combine_color[1] = 0.0f;
    m_combine_color[2] = 0.0f;
}

RenderRequestAdvanced::~RenderRequestAdvanced(void)
{

}

void RenderRequestAdvanced::Render_Basic(void)
{
    // tried to replace this with gl push and pop but that was a lot slower on a Radeon X850 Pro
    // clear the matrix (default position and orientation)
    glLoadIdentity();

    // global scale
    if (m_global_scale && (global_upscalex != 1.0f || global_upscaley != 1.0f)) {
        glScalef(global_upscalex, global_upscaley, 1.0f);
    }

    if (!m_no_camera) {
        const float zoom = pActive_Camera->Get_View_Zoom();
        if (zoom != 1.0f) {
            const auto view = pActive_Camera->Get_View_Rect();
            glScalef(zoom, zoom, 1.0f);
            // Requests already subtract the camera's unzoomed position.
            glTranslatef(pActive_Camera->m_x - view.m_x, pActive_Camera->m_y - view.m_y, 0.0f);
        }
    }

    // blend factor
    if (m_blend_sfactor != GL_SRC_ALPHA || m_blend_dfactor != GL_ONE_MINUS_SRC_ALPHA) {
        glBlendFunc(m_blend_sfactor, m_blend_dfactor);
    }
}

void RenderRequestAdvanced::Render_Basic_Clear(void) const
{
    // clear blend factor
    if (m_blend_sfactor != GL_SRC_ALPHA || m_blend_dfactor != GL_ONE_MINUS_SRC_ALPHA) {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

    // if debug build check for errors
#ifdef _DEBUG
    // glGetError only saves one error flag
    GLenum error = glGetError();

    if (error != GL_NO_ERROR) {
        cerr << "RenderRequest : GL Error found : " << gluErrorString(error) << endl;
    }
#endif
}

void RenderRequestAdvanced::Render_Advanced(void)
{
    // rotation
    if (m_rot_x != 0.0f) {
        glRotatef(m_rot_x, 1.0f, 0.0f, 0.0f);
    }
    if (m_rot_y != 0.0f) {
        glRotatef(m_rot_y, 0.0f, 1.0f, 0.0f);
    }
    if (m_rot_z != 0.0f) {
        glRotatef(m_rot_z, 0.0f, 0.0f, 1.0f);
    }

    // Color Combine
    if (m_combine_type != 0) {
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, m_combine_type);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_CONSTANT);
        glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, m_combine_color);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_TEXTURE);
    }
}

void RenderRequestAdvanced::Render_Advanced_Clear(void) const
{
    // clear color modifications
    if (m_combine_type != 0) {
        float col[3] = { 0.0f, 0.0f, 0.0f };
        glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, col);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    }
}

/* *** *** *** *** *** *** LineRequest *** *** *** *** *** *** *** *** *** *** *** */

LineRequest::LineRequest(void)
    : RenderRequestAdvanced()
{
    m_type = REND_LINE;
    m_color = static_cast<uint8_t>(0);
    m_line = GLLine(0.0f, 0.0f, 0.0f, 0.0f);
    m_line_width = 1.0f;
    m_stipple_pattern = 0;
}

LineRequest::~LineRequest(void)
{

}

void LineRequest::Draw(void)
{
    Render_Basic();

    // set camera position
    if (!m_no_camera) {
        glTranslatef(-pActive_Camera->m_x, -pActive_Camera->m_y, m_pos_z);
    }
    else {
        // only z position
        glTranslatef(0.0f, 0.0f, m_pos_z);
    }

    Render_Advanced();

    // color
    if (m_color.red != 255 || m_color.green != 255 || m_color.blue != 255 || m_color.alpha != 255) {
        glColor4ub(m_color.red, m_color.green, m_color.blue, m_color.alpha);
    }

    if (glIsEnabled(GL_TEXTURE_2D)) {
        glDisable(GL_TEXTURE_2D);
    }

    // change width
    if (m_line_width != 1.0f) {
        glLineWidth(m_line_width);
    }
    // enable stipple pattern
    if (m_stipple_pattern != 0) {
        glEnable(GL_LINE_STIPPLE);
        glLineStipple(2, m_stipple_pattern);
    }

    glBegin(GL_LINES);
    glVertex2f(m_line.m_x1, m_line.m_y1);
    glVertex2f(m_line.m_x2, m_line.m_y2);
    glEnd();

    // clear stipple pattern
    if (m_stipple_pattern != 0) {
        glDisable(GL_LINE_STIPPLE);
    }
    // clear line width
    if (m_line_width != 1.0f) {
        glLineWidth(1.0f);
    }

    // clear color
    if (m_color.red != 255 || m_color.green != 255 || m_color.blue != 255 || m_color.alpha != 255) {
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    }

    Render_Advanced_Clear();
    Render_Basic_Clear();
}

/* *** *** *** *** *** *** RectRequest *** *** *** *** *** *** *** *** *** *** *** */

RectRequest::RectRequest(void)
    : RenderRequestAdvanced()
{
    m_type = REND_RECT;
    m_color = static_cast<uint8_t>(0);

    m_rect = GLRect(0.0f, 0.0f, 0.0f, 0.0f);
    m_filled = true;
    m_scale_x = 1.0f;
    m_scale_y = 1.0f;
    m_scale_z = 1.0f;

    m_line_width = 1.0f;
    m_stipple_pattern = 0;
}

RectRequest::~RectRequest(void)
{

}

void RectRequest::Draw(void)
{
    Render_Basic();

    // get half the size
    const float half_w = m_rect.m_w / 2;
    const float half_h = m_rect.m_h / 2;
    // position
    float final_pos_x = m_rect.m_x + (half_w * m_scale_x);
    float final_pos_y = m_rect.m_y + (half_h * m_scale_y);

    // set camera position
    if (!m_no_camera) {
        final_pos_x -= pActive_Camera->m_x;
        final_pos_y -= pActive_Camera->m_y;
    }

    glTranslatef(final_pos_x, final_pos_y, m_pos_z);

    // scale
    if (m_scale_x != 1.0f || m_scale_y != 1.0f || m_scale_z != 1.0f) {
        glScalef(m_scale_x, m_scale_y, m_scale_z);
    }

    Render_Advanced();

    // color
    if (m_color.red != 255 || m_color.green != 255 || m_color.blue != 255 || m_color.alpha != 255) {
        glColor4ub(m_color.red, m_color.green, m_color.blue, m_color.alpha);
    }

    if (glIsEnabled(GL_TEXTURE_2D)) {
        glDisable(GL_TEXTURE_2D);
    }

    if (m_filled) {
        glBegin(GL_POLYGON);
    }
    else {
        // change width
        if (m_line_width != 1.0f) {
            glLineWidth(m_line_width);
        }
        // enable stipple pattern
        if (m_stipple_pattern != 0) {
            glEnable(GL_LINE_STIPPLE);
            glLineStipple(2, m_stipple_pattern);
        }

        glBegin(GL_LINE_LOOP);
    }
    // top left
    glVertex2f(-half_w, -half_h);
    // top right
    glVertex2f(half_w, -half_h);
    // bottom right
    glVertex2f(half_w, half_h);
    // bottom left
    glVertex2f(-half_w, half_h);
    glEnd();

    // clear stipple pattern
    if (m_stipple_pattern != 0) {
        glDisable(GL_LINE_STIPPLE);
    }
    // clear line width
    if (m_line_width != 1.0f) {
        glLineWidth(1.0f);
    }

    // clear color
    if (m_color.red != 255 || m_color.green != 255 || m_color.blue != 255 || m_color.alpha != 255) {
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    }

    Render_Advanced_Clear();
    Render_Basic_Clear();
}

/* *** *** *** *** *** *** GradientRequest *** *** *** *** *** *** *** *** *** *** *** */

GradientRequest::GradientRequest(void)
    : RenderRequestAdvanced()
{
    m_type = REND_GRADIENT;
    m_rect = GLRect(0.0f, 0.0f, 0.0f, 0.0f);
    m_dir = DIR_UNDEFINED;
    m_color_1 = static_cast<uint8_t>(0);
    m_color_2 = static_cast<uint8_t>(0);
}

GradientRequest::~GradientRequest(void)
{

}

void GradientRequest::Draw(void)
{
    Render_Basic();

    // set camera position
    if (!m_no_camera) {
        glTranslatef(m_rect.m_x - pActive_Camera->m_x, m_rect.m_y - pActive_Camera->m_y, m_pos_z);
    }
    // ignore camera position
    else {
        glTranslatef(m_rect.m_x, m_rect.m_y, m_pos_z);
    }

    if (glIsEnabled(GL_TEXTURE_2D)) {
        glDisable(GL_TEXTURE_2D);
    }

    Render_Advanced();

    if (m_dir == DIR_VERTICAL) {
        glBegin(GL_POLYGON);
        glColor4ub(m_color_1.red, m_color_1.green, m_color_1.blue, m_color_1.alpha);
        glVertex2f(0.0f, 0.0f);
        glVertex2f(m_rect.m_w, 0.0f);
        glColor4ub(m_color_2.red, m_color_2.green, m_color_2.blue, m_color_2.alpha);
        glVertex2f(m_rect.m_w, m_rect.m_h);
        glVertex2f(0.0f, m_rect.m_h);
        glEnd();

    }
    else if (m_dir == DIR_HORIZONTAL) {
        glBegin(GL_POLYGON);
        glColor4ub(m_color_1.red, m_color_1.green, m_color_1.blue, m_color_1.alpha);
        glVertex2f(0.0f, m_rect.m_h);
        glVertex2f(0.0f, 0.0f);
        glColor4ub(m_color_2.red, m_color_2.green, m_color_2.blue, m_color_2.alpha);
        glVertex2f(m_rect.m_w, 0.0f);
        glVertex2f(m_rect.m_w, m_rect.m_h);
        glEnd();
    }

    // clear color
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    Render_Advanced_Clear();
    Render_Basic_Clear();
}

/* *** *** *** *** *** *** CircleRequest *** *** *** *** *** *** *** *** *** *** *** */

CircleRequest::CircleRequest(void)
    : RenderRequestAdvanced()
{
    m_type = REND_CIRCLE;
    m_color = static_cast<uint8_t>(0);
    m_pos = GLPoint(0.0f, 0.0f);
    m_radius = 0.1f;
    // default is filled
    m_line_width = 0;
}

CircleRequest::~CircleRequest(void)
{

}

void CircleRequest::Draw(void)
{
    Render_Basic();

    // set camera position
    if (!m_no_camera) {
        glTranslatef(m_pos.m_x - pActive_Camera->m_x, m_pos.m_y - pActive_Camera->m_y, m_pos_z);
    }
    // ignore camera position
    else {
        glTranslatef(m_pos.m_x, m_pos.m_y, m_pos_z);
    }

    Render_Advanced();

    // color
    if (m_color.red != 255 || m_color.green != 255 || m_color.blue != 255 || m_color.alpha != 255) {
        glColor4ub(m_color.red, m_color.green, m_color.blue, m_color.alpha);
    }

    if (glIsEnabled(GL_TEXTURE_2D)) {
        glDisable(GL_TEXTURE_2D);
    }

    // not filled
    if (m_line_width) {
        // set line width
        glLineWidth(m_line_width);

        glBegin(GL_LINE_STRIP);
    }
    // filled
    else {
        glBegin(GL_TRIANGLE_FAN);

        // start with center
        glVertex2f(0.0f, 0.0f);
    }

    // set step size based on radius
    float step_size = 1.0f / (m_radius * 0.05f);

    // minimum step size
    if (step_size > 0.2f) {
        step_size = 0.2f;
    }

    float angle = 0.0f;

    while (angle < doubled_pi) {
        glVertex2f(m_radius * sin(angle), m_radius * cos(angle));
        angle += step_size;
    }

    // draw to end
    angle = doubled_pi;
    glVertex2f(m_radius * sin(angle), m_radius * cos(angle));

    glEnd();

    // clear line width
    if (m_line_width != 1) {
        glLineWidth(1.0f);
    }

    // clear color
    if (m_color.red != 255 || m_color.green != 255 || m_color.blue != 255 || m_color.alpha != 255) {
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    }

    Render_Advanced_Clear();
    Render_Basic_Clear();
}

/* *** *** *** *** *** *** SurfaceRequest *** *** *** *** *** *** *** *** *** *** *** */

SurfaceRequest::SurfaceRequest(void)
    : RenderRequestAdvanced()
{
    m_type = REND_SURFACE;
    m_texture_id = 0;

    m_pos_x = 0.0f;
    m_pos_y = 0.0f;

    m_w = 0.0f;
    m_h = 0.0f;

    m_scale_x = 1.0f;
    m_scale_y = 1.0f;
    m_scale_z = 1.0f;

    m_color = static_cast<uint8_t>(255);

    m_delete_texture = false;
}

SurfaceRequest::~SurfaceRequest(void)
{
    if (m_delete_texture && glIsTexture(m_texture_id)) {
        glDeleteTextures(1, &m_texture_id);
    }
}

void SurfaceRequest::Draw(void)
{
    // draw shadow
    if (m_shadow_pos) {
        // shadow position
        m_pos_x += m_shadow_pos;
        m_pos_y += m_shadow_pos;
        m_pos_z -= 0.000001f;

        // save data
        const Color temp_color = m_color;
        const float temp_shadow_pos = m_shadow_pos;
        const GLint temp_combine_type = m_combine_type;
        const float temp_combine_color[3] = { m_combine_color[0], m_combine_color[1], m_combine_color[2] };

        // temporarily unset to prevent endless loop
        m_shadow_pos = 0;
        // shadow as a white texture
        m_color = black;
        // keep m_shadow_color alpha
        m_color.alpha = m_shadow_color.alpha;
        // combine color
        m_combine_type = GL_REPLACE;
        m_combine_color[0] = static_cast<float>(m_shadow_color.red) / 260;
        m_combine_color[1] = static_cast<float>(m_shadow_color.green) / 260;
        m_combine_color[2] = static_cast<float>(m_shadow_color.blue) / 260;

        // draw shadow
        Draw();

        // set back data
        m_shadow_pos = temp_shadow_pos;
        m_color = temp_color;
        m_combine_type = temp_combine_type;
        m_combine_color[0] = temp_combine_color[0];
        m_combine_color[1] = temp_combine_color[1];
        m_combine_color[2] = temp_combine_color[2];
        m_pos_z += 0.000001f;

        // move back to original position
        m_pos_x -= m_shadow_pos;
        m_pos_y -= m_shadow_pos;
    }

    Render_Basic();

    // get half the size
    const float half_w = m_w / 2;
    const float half_h = m_h / 2;
    // position
    float final_pos_x = m_pos_x + (half_w * m_scale_x);
    float final_pos_y = m_pos_y + (half_h * m_scale_y);

    // set camera position
    if (!m_no_camera) {
        final_pos_x -= pActive_Camera->m_x;
        final_pos_y -= pActive_Camera->m_y;
    }

    glTranslatef(final_pos_x, final_pos_y, m_pos_z);
    if (m_tile_rotation != 0) {
        glRotatef(static_cast<float>(m_tile_rotation), 0.0f, 0.0f, 1.0f);
    }


    // scale
    if (m_scale_x != 1.0f || m_scale_y != 1.0f || m_scale_z != 1.0f) {
        glScalef(m_scale_x, m_scale_y, m_scale_z);
    }

    Render_Advanced();

    // color
    if (m_color.red != 255 || m_color.green != 255 || m_color.blue != 255 || m_color.alpha != 255) {
        glColor4ub(m_color.red, m_color.green, m_color.blue, m_color.alpha);
    }

    if (!glIsEnabled(GL_TEXTURE_2D)) {
        glEnable(GL_TEXTURE_2D);
    }

    // only bind if not the same texture
    if (last_bind_texture != m_texture_id) {
        glBindTexture(GL_TEXTURE_2D, m_texture_id);
        last_bind_texture = m_texture_id;
    }

    /* vertex arrays should not be used to draw simple primitives as it
     * does have no positive performance gain
    */
    const auto draw_quad = [half_w](float top, float bottom, float texture_top, float texture_bottom) {
        glTexCoord2f(0.0f, texture_top);
        glVertex2f(-half_w, top);
        glTexCoord2f(1.0f, texture_top);
        glVertex2f(half_w, top);
        glTexCoord2f(1.0f, texture_bottom);
        glVertex2f(half_w, bottom);
        glTexCoord2f(0.0f, texture_bottom);
        glVertex2f(-half_w, bottom);
    };

    glBegin(GL_QUADS);
    if (m_mirror_texture_vertically) {
        draw_quad(-half_h, 0.0f, m_texture_top, m_texture_bottom);
        draw_quad(0.0f, half_h, m_texture_bottom, m_texture_top);
    }
    else {
        draw_quad(-half_h, half_h, m_texture_top, m_texture_bottom);
    }
    glEnd();

    // clear color
    if (m_color.red != 255 || m_color.green != 255 || m_color.blue != 255 || m_color.alpha != 255) {
        /* alpha is automatically 1 for glColor3f
         * update : not on the shitty intel drivers :(
        */
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    }

    Render_Advanced_Clear();
    Render_Basic_Clear();
}

/* *** *** *** *** *** *** RenderQueue *** *** *** *** *** *** *** *** *** *** *** */

RenderQueue::RenderQueue(unsigned int reserve_items)
{
    m_render_data.reserve(reserve_items);
}

RenderQueue::~RenderQueue(void)
{
    Clear();
}

void RenderQueue::Add(RenderRequest* obj)
{
    if (!obj) {
        return;
    }

    // if no type
    if (obj->m_type == REND_NOTHING) {
        delete obj;
        return;
    }
    else {
        // Add to render queue
        m_render_data.push_back(obj);
    }
}

/**
 * Executes all render requests collected via Add().
 */
void RenderQueue::Render(bool clear /* = true */)
{
    // z position sort
    std::sort(m_render_data.begin(), m_render_data.end(), ZposSort());
    // reset last texture
    last_bind_texture = 0;

    for (RenderList::iterator itr = m_render_data.begin(); itr != m_render_data.end(); ++itr) {
        RenderRequest* obj = (*itr);

        obj->Draw();
        obj->m_render_count--;
    }

    if (clear) {
        Clear(false);
    }
}

void RenderQueue::Fake_Render(unsigned int amount /* = 1 */, bool clear /* = true */)
{
    for (RenderList::iterator itr = m_render_data.begin(); itr != m_render_data.end(); ++itr) {
        RenderRequest* obj = (*itr);
        obj->m_render_count -= amount;
    }

    if (clear) {
        Clear(false);
    }
}

void RenderQueue::Clear(bool force /* = true */)
{
    for (RenderList::iterator itr = m_render_data.begin(); itr != m_render_data.end();) {
        RenderRequest* obj = (*itr);

        // if forced or finished rendering
        if (force || obj->m_render_count <= 0) {
            itr = m_render_data.erase(itr);
            delete obj;
        }
        // increment
        else {
            ++itr;
        }
    }
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

RenderQueue* pRenderer = NULL;
RenderQueue* pRenderer_current = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
