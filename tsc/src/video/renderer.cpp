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
#include <SFML/Graphics/Shader.hpp>
#include <cmath>
#include "../network/session.hpp"
#include <optional>
#include "../core/global_basic.hpp"

using namespace std;

namespace TSC {

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

const float doubled_pi = static_cast<float>(M_PI * 2.0f);
static GLuint last_bind_texture = 0;

namespace {

using CachedShader = std::optional<std::unique_ptr<sf::Shader>>;
struct RendererShaders {
    CachedShader sun;
    CachedShader particle;
    CachedShader lighting;
};
RendererShaders renderer_shaders;

GLRect Get_Render_View(float zoom, bool global_scale)
{
    auto view = pActive_Camera->Get_View_Rect();
    if (Game_Mode == MODE_LEVEL && !editor_enabled) {
        // Keep static world textures on the same sampling phase while scrolling.
        const float scale_x = zoom * (global_scale ? global_upscalex : 1.0f);
        const float scale_y = zoom * (global_scale ? global_upscaley : 1.0f);
        if (scale_x > 0.0f)
            view.m_x = std::round(view.m_x * scale_x) / scale_x;
        if (scale_y > 0.0f)
            view.m_y = std::round(view.m_y * scale_y) / scale_y;
    }
    return view;
}

template <typename Factory>
sf::Shader* Get_Cached_Shader(CachedShader& shader, Factory create)
{
    if (!shader)
        shader.emplace(create());
    return shader->get();
}

} // namespace

void Clear_Renderer_Shaders()
{
    renderer_shaders = {};
}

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
        const auto view = Get_Render_View(zoom, m_global_scale);
        if (zoom != 1.0f)
            glScalef(zoom, zoom, 1.0f);

        // Requests already subtract the camera's unzoomed position.
        const float offset_x = pActive_Camera->m_x - view.m_x;
        const float offset_y = pActive_Camera->m_y - view.m_y;
        if (offset_x != 0.0f || offset_y != 0.0f)
            glTranslatef(offset_x, offset_y, 0.0f);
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
        const GLfloat tint[] = {m_combine_color[0], m_combine_color[1], m_combine_color[2], 0.0f};
        glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, tint);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_TEXTURE);
    }
}

void RenderRequestAdvanced::Render_Advanced_Clear(void) const
{
    // clear color modifications
    if (m_combine_type != 0) {
        const GLfloat col[4] = {};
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

namespace {

// Local partner first, then two distinct accents for each network peer.
constexpr float alex_colours[][3] = {
    {1, .91f, .02f}, {0, 1, .30f}, {.08f, .42f, 1}, {1, .06f, .86f},
    {0, 1, 1}, {.64f, .14f, 1}, {1, .56f, .02f}, {.63f, 1, .03f},
    {1, .48f, .68f}, {.02f, .62f, .48f}, {.53f, .67f, 1}, {1, .97f, .9f},
    {.47f, .08f, .28f}, {.06f, .65f, .96f}, {.29f, .24f, .65f},
    {.1f, .52f, .07f}, {.76f, .54f, .97f}
};
static_assert(std::size(alex_colours) == 1 + 2 * Network::max_peers);

sf::Shader* Sun_Shader()
{
    return Get_Cached_Shader(renderer_shaders.sun, []() -> std::unique_ptr<sf::Shader> {
        if (!sf::Shader::isAvailable())
            return {};
        auto result = std::make_unique<sf::Shader>();
        if (!result->loadFromMemory(R"(
            varying vec2 uv;
            varying vec4 tint;
            void main() {
                gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;
                uv = gl_MultiTexCoord0.xy;
                tint = gl_Color;
            }
        )", R"(
            uniform sampler2D image;
            uniform vec2 sun_direction;
            uniform float sun_strength;
            uniform vec4 alex_colour;
            uniform vec3 additive;
            varying vec2 uv;
            varying vec4 tint;
            void main() {
                vec4 base = texture2D(image, uv);
                if (alex_colour.a > 0.0) {
                    // Mask saturated red cloth, leaving skin, boots and outlines intact.
                    float red = base.r - max(base.g, base.b);
                    float mask = smoothstep(0.49, 0.55, red / max(base.r, 0.35));
                    vec3 cloth = alex_colour.rgb * base.r;
                    // Ghost artwork has no red. Tint its greys without changing opacity.
                    if (alex_colour.a > 1.0)
                        base.rgb *= mix(vec3(1.0), alex_colour.rgb, 0.55);
                    else
                        base.rgb = mix(base.rgb, cloth, mask);
                }
                base *= tint;
                base.rgb += additive;
                vec2 dx = dFdx(uv) * 3.0;
                vec2 dy = dFdy(uv) * 3.0;
                // The alpha silhouette supplies an outward normal at the edge.
                // Keep the artist's original shading in opaque interior pixels.
                vec2 rim = vec2(texture2D(image, uv - dx).a - texture2D(image, uv + dx).a,
                                texture2D(image, uv - dy).a - texture2D(image, uv + dy).a);
                float light = clamp(dot(rim, sun_direction), -1.0, 1.0);
                base.rgb *= 1.0 + 0.45 * sun_strength * light;
                gl_FragColor = base;
            }
        )"))
            return {};
        result->setUniform("image", 0);
        return result;
    });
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

    const bool recolour = m_alex_palette && m_alex_palette <= std::size(alex_colours) &&
                          (m_combine_type == 0 || m_combine_type == GL_ADD);
    const bool lit = m_sun.strength > 0.0f && m_combine_type == 0;
    const auto* rgb = alex_colours[recolour ? m_alex_palette - 1 : 0];
    auto* sun = (lit || recolour) ? Sun_Shader() : nullptr;
    if (sun) {
        const float radians = m_sun.angle * static_cast<float>(M_PI / 180.0);
        sun->setUniform("sun_direction", sf::Glsl::Vec2(std::cos(radians), std::sin(radians)));
        sun->setUniform("sun_strength", lit ? m_sun.strength : 0.0f);
        sun->setUniform("alex_colour", sf::Glsl::Vec4(rgb[0], rgb[1], rgb[2],
            recolour ? (m_alex_ghost ? 2.0f : 1.0f) : 0.0f));
        sun->setUniform("additive", m_combine_type == GL_ADD
            ? sf::Glsl::Vec3(m_combine_color[0], m_combine_color[1], m_combine_color[2])
            : sf::Glsl::Vec3(0, 0, 0));
        sf::Shader::bind(sun);
    }
    else if (recolour) {
        // Fixed-function hardware can still distinguish players by a full tint.
        glColor4f(0.3f + 0.7f * rgb[0], 0.3f + 0.7f * rgb[1], 0.3f + 0.7f * rgb[2],
                  m_color.alpha / 255.0f);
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
    if (sun)
        sf::Shader::bind(nullptr);
    else if (recolour)
        glColor4f(1, 1, 1, 1);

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

namespace {

sf::Shader* Particle_Shader()
{
    return Get_Cached_Shader(renderer_shaders.particle, []() -> std::unique_ptr<sf::Shader> {
        if (!sf::Shader::isAvailable())
            return {};
        auto result = std::make_unique<sf::Shader>();
        if (!result->loadFromMemory(R"(
            uniform float texture_width;
            uniform float depth_stride;
            uniform float center_z;
            void main()
            {
                // SFML vertices have no Z component. Pack depth and the U
                // edge into the first texture coordinate.
                float packed_u = gl_MultiTexCoord0.x;
                float z = center_z + (abs(packed_u) - depth_stride);
                float u = packed_u < 0.0 ? 0.0 : texture_width;
                gl_TexCoord[0] = gl_TextureMatrix[0] *
                    vec4(u, gl_MultiTexCoord0.y, 0.0, 1.0);
                gl_FrontColor = gl_Color;
                gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;
                gl_Position.z = -z * gl_Position.w;
            }
        )", R"(
            uniform sampler2D image;
            void main()
            {
                vec4 pixel = gl_Color * texture2D(image, gl_TexCoord[0].xy);
                if (pixel.a <= 0.01)
                    discard;
                gl_FragColor = pixel;
            }
        )"))
            return {};
        result->setUniform("image", sf::Shader::CurrentTexture);
        return result;
    });
}

}

ParticleBatchRequest::ParticleBatchRequest(const SurfaceRequest& sample, std::shared_ptr<const sf::Texture> texture)
    : m_texture(std::move(texture)), m_source(sample.m_texture_id),
      m_no_camera(sample.m_no_camera), m_global_scale(sample.m_global_scale),
      m_source_blend(sample.m_blend_sfactor),
      m_destination_blend(sample.m_blend_dfactor)
{
    m_type = REND_PARTICLE_BATCH;
    m_pos_z = sample.m_pos_z;
}

bool ParticleBatchRequest::Can_Draw(const SurfaceRequest& request)
{
    const bool alpha_blend = request.m_blend_sfactor == GL_SRC_ALPHA &&
                             (request.m_blend_dfactor == GL_ONE || request.m_blend_dfactor == GL_ONE_MINUS_SRC_ALPHA);
    const bool drive_blend = request.m_blend_sfactor == GL_SRC_COLOR && request.m_blend_dfactor == GL_DST_ALPHA;
    return std::isfinite(request.m_pos_z) &&
           request.m_tile_rotation == 0 &&
           request.m_combine_type == 0 && request.m_shadow_pos == 0.0f &&
           (alpha_blend || drive_blend) &&
           Particle_Shader();
}

bool ParticleBatchRequest::Add(const SurfaceRequest& request)
{
    if (!Can_Draw(request) || request.m_texture_id != m_source || request.m_pos_z != m_pos_z ||
        request.m_no_camera != m_no_camera || request.m_global_scale != m_global_scale ||
        request.m_blend_sfactor != m_source_blend || request.m_blend_dfactor != m_destination_blend)
        return false;

    const float half_w = request.m_w * 0.5f;
    const float half_h = request.m_h * 0.5f;
    const float cx = request.m_pos_x + half_w * request.m_scale_x;
    const float cy = request.m_pos_y + half_h * request.m_scale_y;
    constexpr float radians = static_cast<float>(M_PI / 180.0);
    const auto sin_rotation = [radians](float angle) {
        return angle == 0.0f || angle == 180.0f ? 0.0f : std::sin(angle * radians);
    };
    const float sin_x = sin_rotation(request.m_rot_x);
    const float sin_y = sin_rotation(request.m_rot_y);
    const float sin_z = std::sin(request.m_rot_z * radians);
    const float cos_x = std::cos(request.m_rot_x * radians);
    const float cos_y = std::cos(request.m_rot_y * radians);
    const float cos_z = std::cos(request.m_rot_z * radians);
    const float depth_x = request.m_scale_z * (sin_x * sin_z - cos_x * sin_y * cos_z);
    const float depth_y = request.m_scale_z * (sin_x * cos_z + cos_x * sin_y * sin_z);
    // Start a new batch if this quad needs more room in the signed U encoding.
    const float depth_extent = std::abs(depth_x * half_w) + std::abs(depth_y * half_h);
    if (m_vertices.getVertexCount() == 0)
        m_depth_stride = std::max(1.0f, 2.0f * depth_extent);
    if (!std::isfinite(m_depth_stride) || !(depth_extent < m_depth_stride))
        return false;

    const auto size = m_texture->getSize();
    const sf::Color color(request.m_color.red, request.m_color.green, request.m_color.blue, request.m_color.alpha);
    const auto vertex = [&](float x, float y, float u_edge, float v) {
        const float rotated_x = x * cos_z - y * sin_z;
        const float rotated_y = x * sin_z + y * cos_z;
        const float depth_offset = x * depth_x + y * depth_y;
        return sf::Vertex{{cx + rotated_x * cos_y * request.m_scale_x,
                           cy + (rotated_y * cos_x + rotated_x * sin_x * sin_y) * request.m_scale_y},
                          color, {u_edge * (m_depth_stride + depth_offset), v * size.y}};
    };
    const auto add_quad = [&](float top, float bottom, float texture_top, float texture_bottom) {
        const auto tl = vertex(-half_w, top, -1, texture_top);
        const auto tr = vertex(half_w, top, 1, texture_top);
        const auto bl = vertex(-half_w, bottom, -1, texture_bottom);
        const auto br = vertex(half_w, bottom, 1, texture_bottom);
        for (const auto& point : {tl, tr, br, tl, br, bl})
            m_vertices.append(point);
    };
    if (request.m_mirror_texture_vertically) {
        add_quad(-half_h, 0.0f, request.m_texture_top, request.m_texture_bottom);
        add_quad(0.0f, half_h, request.m_texture_bottom, request.m_texture_top);
    }
    else {
        add_quad(-half_h, half_h, request.m_texture_top, request.m_texture_bottom);
    }
    return true;
}

void ParticleBatchRequest::Draw()
{
    auto& window = *pVideo->mp_window;
    auto* shader = Particle_Shader();
    const auto size = window.getSize();
    sf::RenderStates states(shader);
    states.texture = m_texture.get();
    using Factor = sf::BlendMode::Factor;
    if (m_source_blend == GL_SRC_COLOR) {
        states.blendMode = sf::BlendMode(Factor::SrcColor, Factor::DstAlpha);
    }
    else {
        const auto destination = m_destination_blend == GL_ONE ? Factor::One : Factor::OneMinusSrcAlpha;
        states.blendMode = sf::BlendMode(Factor::SrcAlpha, destination);
    }
    if (m_global_scale)
        states.transform.scale({global_upscalex, global_upscaley});
    if (!m_no_camera) {
        const float zoom = pActive_Camera->Get_View_Zoom();
        const auto view = Get_Render_View(zoom, m_global_scale);
        states.transform.scale({zoom, zoom});
        states.transform.translate({-view.m_x, -view.m_y});
    }

    const auto previous_view = window.getView();
    window.pushGLStates();
    window.setView(sf::View(sf::FloatRect({0, 0}, sf::Vector2f(size))));
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    shader->setUniform("depth_stride", m_depth_stride);
    shader->setUniform("center_z", m_pos_z);
    shader->setUniform("texture_width", static_cast<float>(m_texture->getSize().x));
    window.draw(m_vertices, states);
    window.popGLStates();
    window.setView(previous_view);
    last_bind_texture = 0;
}

bool FlashlightBeam::Contains(float target_x, float target_y) const
{
    const float forward = (target_x - x) * direction;
    return forward >= 0.0f && forward < range && std::abs(target_y - y) < 12.0f + forward * 0.36f;
}

LevelLightingRequest::LevelLightingRequest(const GLRect& view, float ambient, const LevelLights& lights,
    FlashlightBeam beam)
    : m_view(view), m_ambient(ambient), m_lights(lights), m_flashlight(beam)
{
    m_type = REND_LEVEL_LIGHTING;
    m_pos_z = 0.5f;
}

void LevelLightingRequest::Draw()
{
    // Draw the darkness over the scene in one pass. World-space fragment coordinates
    // keep lights aligned with level objects when the window or camera changes.
    auto* shader = Get_Cached_Shader(renderer_shaders.lighting, []() -> std::unique_ptr<sf::Shader> {
        if (!sf::Shader::isAvailable())
            return {};
        auto result = std::make_unique<sf::Shader>();
        if (!result->loadFromMemory(R"(
            uniform vec4 view;
            varying vec2 world;
            void main() {
                gl_Position = gl_Vertex;
                vec2 uv = vec2(gl_Vertex.x + 1.0, 1.0 - gl_Vertex.y) * 0.5;
                world = view.xy + uv * view.zw;
            }
        )", R"(
            uniform float ambient;
            uniform int light_count;
            uniform vec4 lights[16];
            uniform vec4 flashlight;
            varying vec2 world;
            void main() {
                float brightness = ambient;
                for (int i = 0; i < light_count; ++i) {
                    vec4 light = lights[i];
                    float distance_to_light = distance(world, light.xy);
                    brightness += light.w * (1.0 - smoothstep(0.0, light.z, distance_to_light));
                }
                float forward = (world.x - flashlight.x) * flashlight.w;
                if (forward >= 0.0 && forward < flashlight.z) {
                    float half_width = 12.0 + forward * 0.36;
                    float edge = 1.0 - smoothstep(half_width * 0.72, half_width, abs(world.y - flashlight.y));
                    brightness += edge * (1.0 - smoothstep(flashlight.z * 0.58, flashlight.z, forward));
                }
                gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0 - clamp(brightness, 0.0, 1.0));
            }
        )"))
            return {};
        return result;
    });
    if (!shader)
        return;

    std::array<sf::Glsl::Vec4, max_level_lights> uniforms{};
    unsigned int count = 0;
    for (const auto& light : m_lights) {
        if (light.radius > 0.0f && light.strength > 0.0f)
            uniforms[count++] = {light.x, light.y, light.radius, light.strength};
    }
    shader->setUniform("view", sf::Glsl::Vec4(m_view.m_x, m_view.m_y, m_view.m_w, m_view.m_h));
    shader->setUniform("ambient", m_ambient);
    shader->setUniform("flashlight", sf::Glsl::Vec4(m_flashlight.x, m_flashlight.y,
        m_flashlight.range, m_flashlight.direction));
    shader->setUniform("light_count", static_cast<int>(count));
    if (count)
        shader->setUniformArray("lights", uniforms.data(), count);

    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    sf::Shader::bind(shader);
    glBegin(GL_TRIANGLE_STRIP);
    glVertex2f(-1.0f, 1.0f);
    glVertex2f(-1.0f, -1.0f);
    glVertex2f(1.0f, 1.0f);
    glVertex2f(1.0f, -1.0f);
    glEnd();
    sf::Shader::bind(nullptr);
    glPopAttrib();
}

/**
 * Executes all render requests collected via Add().
 */
void RenderQueue::Render(bool clear /* = true */)
{
    // Sort by depth, keeping equal-depth overlays in submission order.
    std::stable_sort(m_render_data.begin(), m_render_data.end(), ZposSort());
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
