/***************************************************************************
 * renderer.h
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

#ifndef TSC_RENDERER_HPP
#define TSC_RENDERER_HPP

#include <array>
#include "../video/video.hpp"
#include "../core/math/line.hpp"
#include "../core/math/rect.hpp"
#include <SFML/Graphics/VertexArray.hpp>
#include <memory>

namespace TSC {

    /* *** *** *** *** *** *** *** RenderType *** *** *** *** *** *** *** *** *** *** */

    enum RenderType {
        REND_NOTHING = 0,
        REND_CLEAR = 1,
        REND_RECT = 2,
        REND_GRADIENT = 3,
        REND_SURFACE = 4,
        REND_TEXT = 5,
        REND_LINE = 6,
        REND_CIRCLE = 7,
        REND_PARTICLE_BATCH = 8,
        REND_LEVEL_LIGHTING = 9
    };

    /* *** *** *** *** *** *** RenderRequest *** *** *** *** *** *** *** *** *** *** *** */

    class RenderRequest {
    public:
        RenderRequest(void);
        virtual ~RenderRequest(void);

        // draw
        virtual void Draw(void);

        // render type
        RenderType m_type;
        // Z position
        float m_pos_z;
        // times to render until deletion
        int m_render_count;
    };

    typedef vector<RenderRequest*> RenderList;

    inline constexpr unsigned int max_level_lights = 16;

    struct LevelLight {
        float x = 0.0f;
        float y = 0.0f;
        float radius = 0.0f;
        float strength = 0.0f;
    };

    using LevelLights = std::array<LevelLight, max_level_lights>;

    struct SunLight {
        float angle = 45.0f;
        float strength = 0.0f;
    };

    struct FlashlightBeam {
        float x = 0.0f;
        float y = 0.0f;
        float range = 0.0f;
        float direction = 1.0f;

        bool Contains(float target_x, float target_y) const;
    };

    class LevelLightingRequest final : public RenderRequest {
    public:
        LevelLightingRequest(const GLRect& view, float ambient, const LevelLights& lights,
            FlashlightBeam beam = {});
        void Draw() override;

    private:
        GLRect m_view;
        float m_ambient;
        LevelLights m_lights;
        FlashlightBeam m_flashlight;
    };

    /* *** *** *** *** *** *** ClearRequest *** *** *** *** *** *** *** *** *** *** *** */

    class ClearRequest : public RenderRequest {
    public:
        ClearRequest(void);
        virtual ~ClearRequest(void);

        // draw
        virtual void Draw(void);
    };

    /* *** *** *** *** *** *** RenderRequestAdvanced *** *** *** *** *** *** *** *** *** *** *** */

    class RenderRequestAdvanced : public RenderRequest {
    public:
        RenderRequestAdvanced(void);
        virtual ~RenderRequestAdvanced(void);

        // render basic state
        void Render_Basic(void);
        // clear basic render state
        void Render_Basic_Clear(void) const;

        // render advanced state
        void Render_Advanced(void);
        // clear advanced render state
        void Render_Advanced_Clear(void) const;

        // global scale
        bool m_global_scale;
        // if not set camera position is subtracted
        bool m_no_camera;

        // rotation
        float m_rot_x;
        float m_rot_y;
        float m_rot_z;
        // blending
        GLenum m_blend_sfactor;
        GLenum m_blend_dfactor;
        // shadow position
        float m_shadow_pos;
        // shadow color
        Color m_shadow_color;

        // combine type
        GLint m_combine_type;
        // combine color
        float m_combine_color[3];
    };

    /* *** *** *** *** *** *** LineRequest *** *** *** *** *** *** *** *** *** *** *** */

    class LineRequest : public RenderRequestAdvanced {
    public:
        LineRequest(void);
        virtual ~LineRequest(void);

        // draw
        virtual void Draw(void);

        // color
        Color m_color;
        // position
        GLLine m_line;
        // width
        float m_line_width;
        // stipple pattern
        GLushort m_stipple_pattern;
    };

    /* *** *** *** *** *** *** RectRequest *** *** *** *** *** *** *** *** *** *** *** */

    class RectRequest : public RenderRequestAdvanced {
    public:
        RectRequest(void);
        virtual ~RectRequest(void);

        // draw
        virtual void Draw(void);
        // color
        Color m_color;
        // rect
        GLRect m_rect;
        // rect is filled
        bool m_filled;
        // scale
        float m_scale_x;
        float m_scale_y;
        float m_scale_z;
        // line width (only used if not filled)
        float m_line_width;
        // stipple pattern (only used if not filled)
        GLushort m_stipple_pattern;
    };

    /* *** *** *** *** *** *** GradientRequest *** *** *** *** *** *** *** *** *** *** *** */

    class GradientRequest : public RenderRequestAdvanced {
    public:
        GradientRequest(void);
        virtual ~GradientRequest(void);

        // draw
        virtual void Draw(void);

        // rect
        GLRect m_rect;
        // direction
        ObjectDirection m_dir;
        // colors
        Color m_color_1;
        Color m_color_2;
    };

    /* *** *** *** *** *** *** CircleRequest *** *** *** *** *** *** *** *** *** *** *** */

    class CircleRequest : public RenderRequestAdvanced {
    public:
        CircleRequest(void);
        virtual ~CircleRequest(void);

        // draw
        virtual void Draw(void);
        // color
        Color m_color;
        // position
        GLPoint m_pos;
        // radius
        float m_radius;
        // if set circle is not filled
        float m_line_width;
    };

    /* *** *** *** *** *** *** SurfaceRequest *** *** *** *** *** *** *** *** *** *** *** */

    class SurfaceRequest : public RenderRequestAdvanced {
    public:
        SurfaceRequest(void);
        virtual ~SurfaceRequest(void);

        // Draw
        virtual void Draw(void);

        // texture id
        GLuint m_texture_id;
        // position
        float m_pos_x;
        float m_pos_y;
        // scale
        float m_scale_x;
        float m_scale_y;
        float m_scale_z;
        // size
        float m_w;
        float m_h;

        // A placed tile turns in screen space after its asset transform.
        int m_tile_rotation = 0;

        float m_texture_top = 0.0f;
        float m_texture_bottom = 1.0f;
        bool m_mirror_texture_vertically = false;
        SunLight m_sun{};
        // Zero keeps the original texture. Only Alex sprites opt into a palette.
        unsigned int m_alex_palette = 0;
        bool m_alex_ghost = false;

        // color
        Color m_color;

        // delete texture after request finished
        bool m_delete_texture;
    };

    class ParticleBatchRequest final : public RenderRequest {
    public:
        ParticleBatchRequest(const SurfaceRequest& sample, std::shared_ptr<const sf::Texture> texture);
        static bool Can_Draw(const SurfaceRequest& request);
        bool Add(const SurfaceRequest& request);
        void Draw() override;

    private:
        std::shared_ptr<const sf::Texture> m_texture;
        sf::VertexArray m_vertices{sf::PrimitiveType::Triangles};
        float m_depth_stride = 1.0f;
        GLuint m_source;
        bool m_no_camera;
        bool m_global_scale;
        GLenum m_source_blend;
        GLenum m_destination_blend;
    };

    /* *** *** *** *** *** *** RenderQueue *** *** *** *** *** *** *** *** *** *** *** */

    class RenderQueue {
    public:
        RenderQueue(unsigned int reserve_items);
        ~RenderQueue(void);

        /* Add a Render Request
        */
        void Add(RenderRequest* obj);

        /* Render current data
         * clear: if set clear the finished data after rendering
        */
        void Render(bool clear = true);

        /* Reduce the render count
         * amount : render count decrease amount
         * clear: if set clear the finished data after rendering
        */
        void Fake_Render(unsigned int amount = 1, bool clear = true);

        /* clear the render data
         * if force is given all objects will be removed
        */
        void Clear(bool force = true);

        // render data array
        RenderList m_render_data;

        // Z position sort
        struct ZposSort {
            bool operator()(const RenderRequest* a, const RenderRequest* b) const
            {
                return a->m_pos_z < b->m_pos_z;
            }
        };
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

// Renderer class
    extern RenderQueue* pRenderer;
    extern RenderQueue* pRenderer_current;
    void Clear_Renderer_Shaders();

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
