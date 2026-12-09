/***************************************************************************
 * animation.cpp  -  Animation and Particle classes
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

#include "../core/math/random.hpp"
#include "../level/object_factory.hpp"
#include "../video/animation.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../video/gl_surface.hpp"
#include "../video/img_manager.hpp"
#include "../video/renderer.hpp"
#include "../core/math/utilities.hpp"
#include "../core/i18n.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/filesystem/relative.hpp"
#include "../core/xml_attributes.hpp"
#include "../user/savegame/save_level.hpp"
#include "../input/mouse.hpp"
#include "../core/global_basic.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_settings.hpp"
#include "../level/level_editor.hpp"
#include "../overworld/world_editor.hpp"

#include <algorithm>
#include <cmath>
#include <new>

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** Base Animation class *** *** *** *** *** *** *** *** *** *** */

Animation::Animation(SpriteManager* sprite_manager, std::string type_name /* = "sprite" */)
    : MovingSprite(sprite_manager, type_name)
{
    m_sprite_array = ARRAY_ANIM;
    m_type = TYPE_ACTIVE_SPRITE;
    m_massive_type = MASS_PASSIVE;
    Set_Spawned(true);
    m_can_be_on_ground = false;

    m_pos_z = 0.07000f;
    m_pos_z_rand = 0.0f;
    m_time_to_live = 0.0f;
    m_time_to_live_rand = 0.0f;

    m_fading_speed = 1.0f;
}

Animation::~Animation(void)
{
    //
}

void Animation::Init_Anim(void)
{
    // virtual
}

void Animation::Update(void)
{
    // virtual
}

void Animation::Draw(SurfaceRequest* request /* = NULL */)
{
}

void Animation::Set_Time_to_Live(float time, float time_rand /* = 0.0f */)
{
    m_time_to_live = time;
    m_time_to_live_rand = time_rand;
}

void Animation::Set_Fading_Speed(float speed)
{
    m_fading_speed = speed;

    if (m_fading_speed <= 0.0f) {
        m_fading_speed = 0.1f;
    }
}

void Animation::Set_Pos_Z(float pos, float pos_rand /* = 0.0f */)
{
    m_pos_z = pos;
    m_pos_z_rand = pos_rand;
}

/* *** *** *** *** *** *** *** AnimationJewel *** *** *** *** *** *** *** *** *** *** */

AnimationJewel::AnimationJewel(SpriteManager* sprite_manager, float posx, float posy, float height /* = 40.0f */, float width /* = 20.0f */)
    : Animation(sprite_manager)
{
    Add_Image(pVideo->Get_Surface("animation/light_1/1.png"));
    Add_Image(pVideo->Get_Surface("animation/light_1/2.png"));
    Add_Image(pVideo->Get_Surface("animation/light_1/3.png"));

    Set_Pos(posx, posy, true);
    m_rect.m_w = width;
    m_rect.m_h = height;

    for (unsigned int i = 0; i < 4; i++) {
        Sprite* obj = new Sprite(m_sprite_manager);
        obj->Set_Image(m_images[0].m_image);
        obj->Set_Pos(m_pos_x + Presentation_Random_Float(0.0f, m_rect.m_w), m_pos_y + Presentation_Random_Float(0.0f, m_rect.m_h));
        obj->m_pos_z = m_pos_z;
        obj->Set_Scale_X(m_scale_x, true);
        obj->Set_Scale_Y(m_scale_y, true);
        obj->Set_Color(m_color);
        obj->Set_Color_Combine(m_combine_color[0], m_combine_color[1], m_combine_color[2], m_combine_type);

        m_objects.push_back(obj);
    }
}

AnimationJewel::~AnimationJewel(void)
{
    // clear
    for (BlinkPointList::iterator itr = m_objects.begin(); itr != m_objects.end(); ++itr) {
        delete *itr;
    }

    m_objects.clear();
}

void AnimationJewel::Update(void)
{
    if (!m_active || editor_enabled) {
        return;
    }

    m_time_to_live += pFramerate->m_speed_factor * m_fading_speed;

    unsigned int count = 0;

    // update the fixed points
    for (BlinkPointList::iterator itr = m_objects.begin(); itr != m_objects.end(); ++itr) {
        // get object
        Sprite* obj = (*itr);

        switch (count) {
        case 0: {
            if (m_time_to_live < 3.0f) {
                obj->Set_Image(m_images[0].m_image);
            }
            else if (m_time_to_live < 6.0f) {
                obj->Set_Image(m_images[0].m_image);
            }
            else if (m_time_to_live < 9.0f) {
                obj->Set_Image(m_images[1].m_image);
            }
            else if (m_time_to_live < 12.0f) {
                obj->Set_Image(m_images[0].m_image);
            }
            break;
        }
        case 1: {
            if (m_time_to_live < 3.0f) {
                obj->Set_Image(m_images[0].m_image);
            }
            else if (m_time_to_live < 6.0f) {
                obj->Set_Image(m_images[1].m_image);
            }
            else if (m_time_to_live < 9.0f) {
                obj->Set_Image(m_images[2].m_image);
            }
            else if (m_time_to_live < 12.0f) {
                obj->Set_Image(m_images[1].m_image);
            }
            break;
        }
        case 2: {
            if (m_time_to_live < 3.0f) {
                obj->Set_Image(m_images[1].m_image);
            }
            else if (m_time_to_live < 6.0f) {
                obj->Set_Image(m_images[2].m_image);
            }
            else if (m_time_to_live < 9.0f) {
                obj->Set_Image(m_images[0].m_image);
            }
            else if (m_time_to_live < 12.0f) {
                obj->Set_Image(m_images[0].m_image);
            }
            break;
        }
        case 3: {
            if (m_time_to_live < 3.0f) {
                obj->Set_Image(m_images[0].m_image);
            }
            else if (m_time_to_live < 6.0f) {
                obj->Set_Image(m_images[1].m_image);
            }
            else if (m_time_to_live < 9.0f) {
                obj->Set_Image(m_images[0].m_image);
            }
            else if (m_time_to_live < 12.0f) {
                obj->Set_Image(m_images[0].m_image);
            }
            break;
        }
        default: {
            break;
        }
        }

        obj->Set_Scale(1.1f - (m_time_to_live / 12));
        count++;
    }
}

void AnimationJewel::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_active) {
        return;
    }

    // draw the fixed points
    for (BlinkPointList::iterator itr = m_objects.begin(); itr != m_objects.end(); ++itr) {
        // get object
        Sprite* obj = (*itr);

        obj->Draw();
    }

    if (m_time_to_live > 11.0f || m_time_to_live < 0.0f) {
        Set_Active(false);
    }
}

/* *** *** *** *** *** *** *** AnimationFireball *** *** *** *** *** *** *** *** *** *** */

AnimationFireball::AnimationFireball(SpriteManager* sprite_manager, float posx, float posy, unsigned int power /* = 5 */)
    : Animation(sprite_manager), m_particle_count(power)
{
    Set_Pos(posx, posy, true);

    if (power == 0) {
        return;
    }

    m_frames = pImage_Manager->Fireball_Frames();
    if (power > m_particles.size())
        m_large_burst.resize(power);

    auto* particles = Particles();
    for (unsigned int i = 0; i < m_particle_count; ++i) {
        auto& particle = particles[i];
        particle.velocity_x = Presentation_Random_Float(-2.5f, 5);
        particle.velocity_y = Presentation_Random_Float(-2.5f, 5);

        particle.z = m_pos_z;
        if (m_pos_z_rand > 0) {
            particle.z += Presentation_Random_Float(0, m_pos_z_rand);
        }

        particle.remaining = Presentation_Random_Float(8, 13);
    }
}

void AnimationFireball::Update(void)
{
    if (!m_active || editor_enabled) {
        return;
    }

    m_time_to_live += pFramerate->m_speed_factor * m_fading_speed;

    auto* particles = Particles();
    for (unsigned int i = 0; i < m_particle_count; ++i) {
        auto& particle = particles[i];
        if (particle.remaining > 8) {
            particle.frame = 0;
        }
        else if (particle.remaining > 5) {
            particle.frame = 1;
        }
        else if (particle.remaining > 3) {
            particle.frame = 2;
        }
        else {
            particle.frame = 3;
        }

        particle.remaining -= pFramerate->m_speed_factor * m_fading_speed;
        const float scale = particle.remaining / 10;
        if (!Is_Float_Equal(scale, 0.0f)) {
            particle.scale = scale;
        }

        if (!Is_Float_Equal(particle.velocity_x, 0.0f) || !Is_Float_Equal(particle.velocity_y, 0.0f)) {
            particle.x += particle.velocity_x * pFramerate->m_speed_factor;
            particle.y += particle.velocity_y * pFramerate->m_speed_factor;
        }
    }

    if (m_time_to_live > 12.0f || m_time_to_live < 0.0f) {
        Set_Active(false);
    }
}

void AnimationFireball::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_active) {
        return;
    }

    const auto* particles = Particles();
    for (unsigned int i = 0; i < m_particle_count; ++i) {
        const auto& particle = particles[i];
        // Bursts start with the last flame image and fade toward the first.
        auto* image = m_frames[m_frames.size() - 1 - particle.frame];
        if (!image)
            continue;
        auto* particle_request = new SurfaceRequest();
        image->Blit(particle.x - (pActive_Camera->m_x - m_pos_x),
                    particle.y - (pActive_Camera->m_y - m_pos_y),
                    particle.z, particle_request);
        particle_request->m_scale_x = particle.scale;
        particle_request->m_scale_y = particle.scale;
        particle_request->m_color = m_color;
        pRenderer->Add(particle_request);
    }
}

/* *** *** *** *** *** *** *** Particle *** *** *** *** *** *** *** *** *** *** */

Particle::Particle(ParticleEmitter* parent)
    : MovingSprite(parent->m_sprite_manager)
{
    m_can_be_on_ground = false;
    // scale centered
    Set_Scale_Directions(true, true, true, true);

    m_time_to_live = 0.0f;
    m_const_rot_x = 0.0f;
    m_const_rot_y = 0.0f;
    m_const_rot_z = 0.0f;
    m_gravity_x = 0.0f;
    m_gravity_y = 0.0f;

    m_fade_pos = 1.0f;

    m_parent = parent;
}

Particle::~Particle(void)
{

}

void Particle::Update(void)
{
    // update fade modifier
    m_fade_pos -= ((static_cast<float>(speedfactor_fps) * 0.001f) * pFramerate->m_speed_factor) / m_time_to_live;

    // finished fading
    if (m_fade_pos <= 0.0f) {
        m_fade_pos = 0.0f;
        Set_Active(false);
        return;
    }

    // with size fading
    if (m_parent->m_fade_size) {
        Set_Scale(m_start_scale_x * m_fade_pos);
    }

    // move
    Move(m_velx, m_vely);
    // todo : gravity maximum
    Add_Velocity(m_gravity_x, m_gravity_y);

    // constant rotation
    if (!Is_Float_Equal(m_const_rot_x, 0.0f)) {
        Add_Rotation_X(m_const_rot_x * pFramerate->m_speed_factor);
    }
    if (!Is_Float_Equal(m_const_rot_y, 0.0f)) {
        Add_Rotation_Y(m_const_rot_y * pFramerate->m_speed_factor);
    }
    if (!Is_Float_Equal(m_const_rot_z, 0.0f)) {
        Add_Rotation_Z(m_const_rot_z * pFramerate->m_speed_factor);
    }
}

void Particle::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_image) {
        return;
    }

    bool create_request = false;

    if (!request) {
        create_request = true;
        // create request
        request = new SurfaceRequest();
    }

    Draw_Image_Normal(request);

    // based on emitter position
    if (m_parent->m_particle_based_on_emitter_pos > 0.0f) {
        request->m_pos_x += (m_parent->m_pos_x * m_parent->m_particle_based_on_emitter_pos);
        request->m_pos_y += (m_parent->m_pos_y * m_parent->m_particle_based_on_emitter_pos);
    }

    // blending
    if (m_parent->m_blending == BLEND_ADD) {
        request->m_blend_sfactor = GL_SRC_ALPHA;
        request->m_blend_dfactor = GL_ONE;
    }
    else if (m_parent->m_blending == BLEND_DRIVE) {
        request->m_blend_sfactor = GL_SRC_COLOR;
        request->m_blend_dfactor = GL_DST_ALPHA;
    }

    // color fading
    if (m_parent->m_fade_color) {
        request->m_color.red = static_cast<uint8_t>(m_color.red * m_fade_pos);
        request->m_color.green = static_cast<uint8_t>(m_color.green * m_fade_pos);
        request->m_color.blue = static_cast<uint8_t>(m_color.blue * m_fade_pos);
    }

    // alpha fading
    if (m_parent->m_fade_alpha) {
        request->m_color.alpha = static_cast<uint8_t>(request->m_color.alpha * m_fade_pos);
    }

    if (create_request) {
        // add request
        pRenderer->Add(request);
    }
}

void Particle::Set_Gravity(float x, float y)
{
    m_gravity_x = x;
    m_gravity_y = y;
}

/* *** *** *** *** *** *** *** ParticleEmitter *** *** *** *** *** *** *** *** *** *** */

ParticleEmitter::ParticleEmitter(SpriteManager* sprite_manager)
    : Animation(sprite_manager, "particle_emitter")
{
    ParticleEmitter::Init();
}

ParticleEmitter::ParticleEmitter(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : Animation(sprite_manager, "particle_emitter")
{
    ParticleEmitter::Init();

    // Particle image filename
    Set_Image_Filename(utf8_to_path(attributes["particle_image"]));


    // position z
    Set_Pos_Z(attributes.fetch<float>("pos_z", m_pos_z),
              attributes.fetch<float>("pos_z_rand", m_pos_z_rand));

    // emitter based on camera pos
    Set_Based_On_Camera_Pos(attributes.fetch<bool>("emitter_based_on_camera_pos", m_emitter_based_on_camera_pos));

    // particle based on emitter pos
    Set_Particle_Based_On_Emitter_Pos(attributes.fetch<float>("particle_based_on_emitter_pos", m_particle_based_on_emitter_pos));

    // emitter rect
    Set_Emitter_Rect(static_cast<float>(attributes.fetch<int>("posx", static_cast<int>(m_pos_x))),
                     static_cast<float>(attributes.fetch<int>("posy", static_cast<int>(m_pos_y))),
                     static_cast<float>(attributes.fetch<int>("sizex", static_cast<int>(m_start_rect.m_w))),
                     static_cast<float>(attributes.fetch<int>("sizey", static_cast<int>(m_start_rect.m_h))));

    // emitter time to live
    Set_Emitter_Time_to_Live(attributes.fetch<float>("emitter_time_to_live", m_emitter_time_to_live));

    // emitter interval
    Set_Emitter_Iteration_Interval(attributes.fetch<float>("emitter_interval", m_emitter_iteration_interval));

    // quota/count
    const int quota = SaveLevelObject::Read_Int(attributes, "quota").value_or(m_emitter_quota);
    Set_Quota(std::max(0, quota));

    // time for particle to live
    Set_Time_to_Live(attributes.fetch<float>("time_to_live", m_time_to_live),
                     attributes.fetch<float>("time_to_live_rand", m_time_to_live_rand));

    // velocity
    Set_Speed(attributes.fetch<float>("vel", m_vel),
              attributes.fetch<float>("vel_rand", m_vel_rand));

    // start rotation
    Set_Rotation(attributes.fetch<float>("rot_x", Get_Start_Rotation_X()),
                 attributes.fetch<float>("rot_y", Get_Start_Rotation_Y()),
                 attributes.fetch<float>("rot_z", m_start_rotation),
                 true);

    Set_Start_Rot_Z_Uses_Direction(attributes.fetch<bool>("start_rot_z_uses_direction", m_start_rot_z_uses_direction));

    // constant rotation x
    Set_Const_Rotation_X(attributes.fetch<float>("const_rot_x", m_const_rot_x),
                         attributes.fetch<float>("const_rot_x_rand", m_const_rot_x_rand));

    // constant rotation y
    Set_Const_Rotation_Y(attributes.fetch<float>("const_rot_y", m_const_rot_y),
                         attributes.fetch<float>("const_rot_y_rand", m_const_rot_y_rand));

    // constant rotation z
    Set_Const_Rotation_Z(attributes.fetch<float>("const_rot_z", m_const_rot_z),
                         attributes.fetch<float>("const_rot_z_rand", m_const_rot_z_rand));

    // angle
    Set_Direction_Range(attributes.fetch<float>("angle_start", m_angle_start),
                        attributes.fetch<float>("angle_range", m_angle_range));

    // scale
    Set_Scale(attributes.fetch<float>("size_scale", m_size_scale),
              attributes.fetch<float>("size_scale_rand", m_size_scale_rand));

    // horizontal gravity
    Set_Horizontal_Gravity(attributes.fetch<float>("gravity_x", m_gravity_x),
                           attributes.fetch<float>("gravity_x_rand", m_gravity_x_rand));

    // vertical gravity
    Set_Vertical_Gravity(attributes.fetch<float>("gravity_y", m_gravity_y),
                         attributes.fetch<float>("gravity_y_rand", m_gravity_y_rand));

    // clip rect
    Set_Clip_Rect(static_cast<float>(attributes.fetch<int>("clip_x", static_cast<int>(m_clip_rect.m_x))),
                  static_cast<float>(attributes.fetch<int>("clip_y", static_cast<int>(m_clip_rect.m_y))),
                  static_cast<float>(attributes.fetch<int>("clip_w", static_cast<int>(m_clip_rect.m_w))),
                  static_cast<float>(attributes.fetch<int>("clip_h", static_cast<int>(m_clip_rect.m_h))));

    // clip mode
    if (const auto mode = SaveLevelObject::Read_Int(attributes, "clip_mode");
        mode && *mode >= PCM_MOVE && *mode <= PCM_DELETE)
        Set_Clip_Mode(static_cast<ParticleClipMode>(*mode));
}

ParticleEmitter::~ParticleEmitter() = default;

void ParticleEmitter::Init(void)
{
    m_editor_pos_z = 0.111f;
    m_sprite_array = ARRAY_ACTIVE;
    m_type = TYPE_PARTICLE_EMITTER;
    m_name = "Particle Emitter";

    m_emitter_based_on_camera_pos = false;
    m_particle_based_on_emitter_pos = 0.0f;
    m_rect.m_w = 0.0f;
    m_rect.m_h = 0.0f;
    m_col_rect.m_w = m_rect.m_w;
    m_col_rect.m_h = m_rect.m_h;
    m_start_rect.m_w = m_rect.m_w;
    m_start_rect.m_h = m_rect.m_h;

    // 0 = 1 emit
    m_emitter_time_to_live = 0.0f;
    m_emitter_iteration_interval = 0.2f;
    m_emitter_quota = 1;

    // velocity
    m_vel = 2.0f;
    m_vel_rand = 2.0f;
    // rotation
    m_start_rot_z_uses_direction = false;
    m_const_rot_x = 0.0f;
    m_const_rot_y = 0.0f;
    m_const_rot_z = 0.0f;
    m_const_rot_x_rand = 0.0f;
    m_const_rot_y_rand = 0.0f;
    m_const_rot_z_rand = 0.0f;
    // angle
    m_angle_start = 0.0f;
    m_angle_range = 360.0f;
    // scale
    m_size_scale = 1.0f;
    m_size_scale_rand = 0.0f;
    // gravity
    m_gravity_x = 0.0f;
    m_gravity_x_rand = 0.0f;
    m_gravity_y = 0.0f;
    m_gravity_y_rand = 0.0f;

    // color
    m_color_rand = Color(static_cast<uint8_t>(0), 0, 0, 0);
    // default 1 second
    m_time_to_live = 1.0f;
    // default fading is alpha
    m_fade_size = false;
    m_fade_alpha = true;
    m_fade_color = false;

    m_blending = BLEND_NONE;

    m_clip_rect = GLRect();
    m_clip_mode = PCM_MOVE;

    // animation data
    m_emit_counter = 0.0f;
    m_emitter_living_time = 0.0f;
}

ParticleEmitter* ParticleEmitter::Create_Copy() const
{
    ParticleEmitter* particle_animation = new ParticleEmitter(m_sprite_manager);
    particle_animation->Set_Based_On_Camera_Pos(m_emitter_based_on_camera_pos);
    particle_animation->Set_Particle_Based_On_Emitter_Pos(m_particle_based_on_emitter_pos);
    particle_animation->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    particle_animation->Set_Pos_Z(m_pos_z, m_pos_z_rand);
    particle_animation->Set_Image_Filename(fs::path(m_image_filename));
    particle_animation->Set_Emitter_Rect(m_rect);
    particle_animation->Set_Emitter_Time_to_Live(m_emitter_time_to_live);
    particle_animation->Set_Emitter_Iteration_Interval(m_emitter_iteration_interval);
    particle_animation->Set_Quota(m_emitter_quota);
    particle_animation->Set_Time_to_Live(m_time_to_live, m_time_to_live_rand);
    particle_animation->Set_Speed(m_vel, m_vel_rand);
    particle_animation->Set_Rotation(Get_Start_Rotation_X(), Get_Start_Rotation_Y(), m_start_rotation, true);
    particle_animation->Set_Start_Rot_Z_Uses_Direction(m_start_rot_z_uses_direction);
    particle_animation->Set_Const_Rotation_X(m_const_rot_x, m_const_rot_x_rand);
    particle_animation->Set_Const_Rotation_Y(m_const_rot_y, m_const_rot_y_rand);
    particle_animation->Set_Const_Rotation_Z(m_const_rot_z, m_const_rot_z_rand);
    particle_animation->Set_Direction_Range(m_angle_start, m_angle_range);
    particle_animation->Set_Scale(m_size_scale, m_size_scale_rand);
    particle_animation->Set_Color(m_color, m_color_rand);
    particle_animation->Set_Horizontal_Gravity(m_gravity_x, m_gravity_x_rand);
    particle_animation->Set_Vertical_Gravity(m_gravity_y, m_gravity_y_rand);
    particle_animation->Set_Spawned(m_spawned);
    particle_animation->Set_Clip_Rect(m_clip_rect);
    particle_animation->Set_Clip_Mode(m_clip_mode);
    return particle_animation;
}

std::string ParticleEmitter::Get_XML_Type_Name()
{
    return "";
}

xmlpp::Element* ParticleEmitter::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Animation::Save_To_XML_Node(p_element);

    // particle image filename
    Add_Property(p_node, "particle_image", path_to_utf8(m_image_filename));
    // position z
    Add_Property(p_node, "pos_z",      m_pos_z);
    Add_Property(p_node, "pos_z_rand", m_pos_z_rand);
    // emitter based on camera pos
    Add_Property(p_node, "emitter_based_on_camera_pos", m_emitter_based_on_camera_pos);
    // particle based on emitter pos
    Add_Property(p_node, "particle_based_on_emitter_pos", m_particle_based_on_emitter_pos);
    // emitter rect (X and Y positions are saved by Sprite::Save_To_XML_Node())
    Add_Property(p_node, "sizex", static_cast<int>(m_start_rect.m_w));
    Add_Property(p_node, "sizey", static_cast<int>(m_start_rect.m_h));
    // emitter interval
    Add_Property(p_node, "emitter_time_to_live", m_emitter_time_to_live);
    Add_Property(p_node, "emitter_interval",     m_emitter_iteration_interval);
    // quota/count
    Add_Property(p_node, "quota", m_emitter_quota);
    // time to live
    Add_Property(p_node, "time_to_live", m_time_to_live);
    Add_Property(p_node, "time_to_live_rand", m_time_to_live_rand);
    // velocity
    Add_Property(p_node, "vel", m_vel);
    Add_Property(p_node, "vel_rand", m_vel_rand);
    // start rotation
    Add_Property(p_node, "rot_x", Get_Start_Rotation_X());
    Add_Property(p_node, "rot_y", Get_Start_Rotation_Y());
    Add_Property(p_node, "rot_z", m_start_rotation);
    Add_Property(p_node, "start_rot_z_uses_direction", m_start_rot_z_uses_direction);
    // constant rotation x
    Add_Property(p_node, "const_rot_x", m_const_rot_x);
    Add_Property(p_node, "const_rot_x_rand", m_const_rot_x_rand);
    // constant rotation y
    Add_Property(p_node, "const_rot_y", m_const_rot_y);
    Add_Property(p_node, "const_rot_y_rand", m_const_rot_y_rand);
    // constant rotation z
    Add_Property(p_node, "const_rot_z", m_const_rot_z);
    Add_Property(p_node, "const_rot_z_rand", m_const_rot_z_rand);
    // angle
    Add_Property(p_node, "angle_start", m_angle_start);
    Add_Property(p_node, "angle_range", m_angle_range);
    // scale
    Add_Property(p_node, "size_scale", m_size_scale);
    Add_Property(p_node, "size_scale_rand", m_size_scale_rand);
    // horizontal gravity
    Add_Property(p_node, "gravity_x", m_gravity_x);
    Add_Property(p_node, "gravity_x_rand", m_gravity_x_rand);
    // vertical gravity
    Add_Property(p_node, "gravity_y", m_gravity_y);
    Add_Property(p_node, "gravity_y_rand", m_gravity_y_rand);
    // clip rect
    Add_Property(p_node, "clip_x", static_cast<int>(m_clip_rect.m_x));
    Add_Property(p_node, "clip_y", static_cast<int>(m_clip_rect.m_y));
    Add_Property(p_node, "clip_w", static_cast<int>(m_clip_rect.m_w));
    Add_Property(p_node, "clip_h", static_cast<int>(m_clip_rect.m_h));
    // clip mode
    Add_Property(p_node, "clip_mode", m_clip_mode);

    return p_node;
}

void ParticleEmitter::Pre_Update(void)
{
    if (!m_image || m_emitter_quota == 0 || Is_Float_Equal(m_time_to_live, 0.0f)) {
        return;
    }

    // remove old particles
    Clear(false);

    // update ahead
    const float old_speedfactor = pFramerate->m_speed_factor;
    pFramerate->m_speed_factor = 1.0f;

    float ttl;

    // todo : estimate this
    if (m_time_to_live < 0.0f) {
        ttl = 2.0f * speedfactor_fps;
    }
    // use time to live as seconds
    else {
        ttl = m_time_to_live * speedfactor_fps;
    }

    for (float i = 0.0f; i < ttl; i++) {
        Update_Particles();
        Update_Position();
    }

    pFramerate->m_speed_factor = old_speedfactor;
}

void ParticleEmitter::ReturnParticle::operator()(Particle* particle) const noexcept
{
    auto& pool = *particle->m_parent->m_particle_pool;
    particle->~Particle();
    pool.free(particle);
}

ParticleEmitter::ParticlePtr ParticleEmitter::Create_Particle()
{
    if (!m_particle_pool) {
        // Emitters updated on the same thread can reuse each other's slots.
        // Release the backing blocks when the last emitter using them is gone.
        static thread_local std::weak_ptr<boost::pool<>> shared_pool;
        m_particle_pool = shared_pool.lock();
        if (!m_particle_pool) {
            m_particle_pool = std::make_shared<boost::pool<>>(sizeof(Particle), 8);
            shared_pool = m_particle_pool;
        }
    }

    void* memory = m_particle_pool->malloc();
    if (!memory)
        throw std::bad_alloc();
    try {
        return ParticlePtr(new (memory) Particle(this));
    }
    catch (...) {
        m_particle_pool->free(memory);
        throw;
    }
}

void ParticleEmitter::Emit(void)
{
    if (!m_image) {
        return;
    }

    for (unsigned int i = 0; i < m_emitter_quota; i++) {
        auto particle = Create_Particle();

        // X Position
        float x = m_pos_x - (m_image->m_w * 0.5f);
        if (m_rect.m_w > 0.0f) {
            x += Presentation_Random_Float(0.0f, m_rect.m_w);
        }
        // Y Position
        float y = m_pos_y - (m_image->m_h * 0.5f);
        if (m_rect.m_h > 0.0f) {
            y += Presentation_Random_Float(0.0f, m_rect.m_h);
        }
        // Set Position
        particle->Set_Pos(x, y, true);

        // Image
        particle->Set_Image(m_image, true);

        // Z position
        particle->m_pos_z = m_pos_z;
        if (m_pos_z_rand > 0.0f) {
            particle->m_pos_z += Presentation_Random_Float(0.0f, m_pos_z_rand);
        }

        // angle range
        float dir_angle = m_angle_start;
        // start angle
        if (m_angle_range > 0.0f) {
            dir_angle += Presentation_Random_Float(0.0f, m_angle_range);
        }

        // Velocity
        float speed = m_vel;
        if (m_vel_rand > 0.0f) {
            speed += Presentation_Random_Float(0.0f, m_vel_rand);
        }
        // Set Velocity
        particle->Set_Velocity_From_Angle(dir_angle, speed, true);

        // Start rotation
        particle->Set_Rotation_X(Get_Start_Rotation_X());
        particle->Set_Rotation_Y(Get_Start_Rotation_Y());
        particle->m_rotation = m_start_rotation;

        // Start direction is added to the z rotation
        if (m_start_rot_z_uses_direction) {
            particle->m_rotation += dir_angle;
        }

        // Constant rotation
        particle->m_const_rot_x = m_const_rot_x;
        particle->m_const_rot_y = m_const_rot_y;
        particle->m_const_rot_z = m_const_rot_z;
        if (m_const_rot_x_rand > 0.0f) {
            particle->m_const_rot_x += Presentation_Random_Float(0.0f, m_const_rot_x_rand);
        }
        if (m_const_rot_y_rand > 0.0f) {
            particle->m_const_rot_y += Presentation_Random_Float(0.0f, m_const_rot_y_rand);
        }
        if (m_const_rot_z_rand > 0.0f) {
            particle->m_const_rot_z += Presentation_Random_Float(0.0f, m_const_rot_z_rand);
        }

        // Scale
        float scale = m_size_scale;
        if (m_size_scale_rand > 0.0f) {
            scale += Presentation_Random_Float(0.0f, m_size_scale_rand);
        }
        particle->Set_Scale(scale, true);

        // Gravity
        float grav_x = m_gravity_x;
        if (m_gravity_x_rand > 0.0f) {
            grav_x += Presentation_Random_Float(0.0f, m_gravity_x_rand);
        }
        float grav_y = m_gravity_y;
        if (m_gravity_y_rand > 0.0f) {
            grav_y += Presentation_Random_Float(0.0f, m_gravity_y_rand);
        }
        // set Gravity
        particle->Set_Gravity(grav_x, grav_y);

        // Color
        particle->Set_Color(m_color);
        if (m_color_rand.red > 0) {
            particle->m_color.red += Presentation_Random(m_color_rand.red);
        }
        if (m_color_rand.green > 0) {
            particle->m_color.green += Presentation_Random(m_color_rand.green);
        }
        if (m_color_rand.blue > 0) {
            particle->m_color.blue += Presentation_Random(m_color_rand.blue);
        }
        if (m_color_rand.alpha > 0) {
            particle->m_color.alpha += Presentation_Random(m_color_rand.alpha);
        }

        // Time to life
        particle->m_time_to_live = m_time_to_live;
        if (m_time_to_live_rand > 0.0f) {
            particle->m_time_to_live += Presentation_Random_Float(0.0f, m_time_to_live_rand);
        }

        m_objects.push_back(std::move(particle));
    }
}

void ParticleEmitter::Clear(bool reset /* = true */)
{
    m_objects.clear();

    // clear animation data
    m_emit_counter = 0.0f;

    if (reset) {
        m_emitter_living_time = 0.0f;
    }
}

void ParticleEmitter::Update(void)
{
    Update_Valid_Update();

    if (!m_valid_update) {
        return;
    }

    Update_Position();

    m_emitter_living_time += pFramerate->m_speed_factor * (static_cast<float>(speedfactor_fps) * 0.001f);

    Update_Particles();
}

void ParticleEmitter::Update_Particles(void)
{
    const auto expired = std::remove_if(m_objects.begin(), m_objects.end(), [](const ParticlePtr& particle) {
        particle->Update();
        return !particle->m_active;
    });
    m_objects.erase(expired, m_objects.end());

    // if able to emit or endless emitter
    if (m_emitter_living_time < m_emitter_time_to_live || Is_Float_Equal(m_emitter_time_to_live, -1.0f)) {
        // emit
        while (m_emit_counter > m_emitter_iteration_interval) {
            Emit();
            m_emit_counter -= m_emitter_iteration_interval;
        }

        m_emit_counter += pFramerate->m_speed_factor * (static_cast<float>(speedfactor_fps) * 0.001f);
    }
    // no particles are active
    else if (m_objects.empty()) {
        Set_Active(false);
    }
}

void ParticleEmitter::Update_Position(void)
{
    if (m_emitter_based_on_camera_pos && !editor_enabled) {
        Set_Pos(m_start_pos_x + pActive_Camera->m_x, m_start_pos_y + (pActive_Camera->m_y + game_res_h));
    }

    // if clip rect is set
    if (m_clip_rect.m_w > 0.0f && m_clip_rect.m_h > 0.0f) {
        GLRect clip_rect_final;

        clip_rect_final.m_x = m_start_pos_x + m_clip_rect.m_x;
        clip_rect_final.m_y = m_start_pos_y + m_clip_rect.m_y;

        if (!editor_enabled) {
            if (m_emitter_based_on_camera_pos) {
                clip_rect_final.m_x += pActive_Camera->m_x;
                clip_rect_final.m_y += pActive_Camera->m_y + game_res_h;
            }

            if (m_particle_based_on_emitter_pos > 0.0f) {
                clip_rect_final.m_x -= m_pos_x * m_particle_based_on_emitter_pos;
                clip_rect_final.m_y -= m_pos_y * m_particle_based_on_emitter_pos;
            }
        }

        clip_rect_final.m_w = m_clip_rect.m_w;
        clip_rect_final.m_h = m_clip_rect.m_h;

        Keep_Particles_In_Rect(clip_rect_final, m_clip_mode);
    }
}

void ParticleEmitter::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    std::unique_ptr<ParticleBatchRequest> batch;
    for (const auto& particle : m_objects) {
        if (!particle->m_image)
            continue;
        SurfaceRequest surface;
        particle->Draw(&surface);
        if (batch && batch->Add(surface))
            continue;

        if (batch)
            pRenderer->Add(batch.release());

        if (ParticleBatchRequest::Can_Draw(surface)) {
            pVideo->Render_Finish();
            if (auto texture = particle->m_image->Get_Particle_Texture()) {
                auto candidate = std::make_unique<ParticleBatchRequest>(surface, std::move(texture));
                if (candidate->Add(surface)) {
                    batch = std::move(candidate);
                    continue;
                }
            }
        }
        pRenderer->Add(new SurfaceRequest(surface));
    }
    if (batch)
        pRenderer->Add(batch.release());

    if (!editor_enabled || m_spawned) {
        return;
    }

    // Give point emitters a visible marker without changing where particles spawn.
    const float x = m_start_pos_x - pActive_Camera->m_x;
    const float y = m_start_pos_y - pActive_Camera->m_y;
    const GLRect emitter_rect(x, y, std::max(m_col_rect.m_w, 10.0f), std::max(m_col_rect.m_h, 10.0f));

    auto* outline = new RectRequest();
    pVideo->Draw_Rect(&emitter_rect, m_editor_pos_z, &black, outline);
    outline->m_filled = false;
    outline->m_line_width = 4.0f;
    pRenderer->Add(outline);

    auto* marker = new RectRequest();
    pVideo->Draw_Rect(&emitter_rect, m_editor_pos_z + m_pos_z_delta, &white, marker);
    marker->m_filled = false;
    marker->m_line_width = 2.0f;
    pRenderer->Add(marker);

    if (pMouseCursor->m_active_object == this && m_clip_rect.m_w > 0.0f && m_clip_rect.m_h > 0.0f) {
        const GLRect clip_rect(x + m_clip_rect.m_x, y + m_clip_rect.m_y, m_clip_rect.m_w, m_clip_rect.m_h);
        auto* clip_outline = new RectRequest();
        pVideo->Draw_Rect(&clip_rect, m_editor_pos_z - m_pos_z_delta, &lightgrey, clip_outline);
        clip_outline->m_filled = false;
        clip_outline->m_line_width = 2.0f;
        pRenderer->Add(clip_outline);
    }
}

void ParticleEmitter::Keep_Particles_In_Rect(const GLRect& clip_rect, ParticleClipMode mode /* = PCM_MOVE */)
{
    // temporary obj rect
    GLRect obj_rect;

    // find particles that are not visible and move them to the opposite screen side
    for (const auto& obj : m_objects) {
        // set rectangle
        if (obj->m_scale_x != 1.0f) {
            obj_rect.m_x = obj->m_pos_x - ((obj->m_image->m_w * 0.5f) * (obj->m_scale_x - 1.0f));
            obj_rect.m_w = obj->m_rect.m_w * obj->m_scale_x;
        }
        else {
            obj_rect.m_x = obj->m_pos_x;
            obj_rect.m_w = obj->m_rect.m_w;
        }

        if (obj->m_scale_y != 1.0f) {
            obj_rect.m_y = obj->m_pos_y - ((obj->m_image->m_h * 0.5f) * (obj->m_scale_y - 1.0f));
            obj_rect.m_h = obj->m_rect.m_h * obj->m_scale_y;
        }
        else {
            obj_rect.m_y = obj->m_pos_y;
            obj_rect.m_h = obj->m_rect.m_h;
        }

        // out in left
        if (obj_rect.m_x + obj_rect.m_w < clip_rect.m_x) {
            // move to right
            if (mode == PCM_MOVE) {
                obj->Move(clip_rect.m_w + obj_rect.m_w - 1.0f, 0, true);
            }
            else if (mode == PCM_REVERSE) {
                if (obj->m_velx < 0.0f) {
                    obj->Set_Velocity(-obj->m_velx, obj->m_vely);
                }
            }
            else if (mode == PCM_DELETE) {
                obj->Set_Active(false);
            }
        }
        // out in right
        else if (obj_rect.m_x > clip_rect.m_x + clip_rect.m_w) {
            // move to left
            if (mode == PCM_MOVE) {
                obj->Move(-clip_rect.m_w - obj_rect.m_w + 1.0f, 0, true);
            }
            else if (mode == PCM_REVERSE) {
                if (obj->m_velx > 0.0f) {
                    obj->Set_Velocity(-obj->m_velx, obj->m_vely);
                }
            }
            else if (mode == PCM_DELETE) {
                obj->Set_Active(false);
            }
        }
        // out on top
        else if (obj_rect.m_y + obj_rect.m_h < clip_rect.m_y) {
            // move to bottom
            if (mode == PCM_MOVE) {
                obj->Move(0, clip_rect.m_h + obj_rect.m_h - 1.0f, true);
            }
            else if (mode == PCM_REVERSE) {
                if (obj->m_vely < 0.0f) {
                    obj->Set_Velocity(obj->m_velx, -obj->m_vely);
                }
            }
            else if (mode == PCM_DELETE) {
                obj->Set_Active(false);
            }
        }
        // out on bottom
        else if (obj_rect.m_y > clip_rect.m_y + clip_rect.m_h) {
            // move to top
            if (mode == PCM_MOVE) {
                obj->Move(0, -clip_rect.m_h - obj_rect.m_h + 1.0f, true);
            }
            else if (mode == PCM_REVERSE) {
                if (obj->m_vely > 0.0f) {
                    obj->Set_Velocity(obj->m_velx, -obj->m_vely);
                }
            }
            else if (mode == PCM_DELETE) {
                obj->Set_Active(false);
            }
        }
    }
}

bool ParticleEmitter::Is_Update_Valid()
{
    // if not active
    if (!m_active) {
        return false;
    }

    // One-shot effects still need to expire when the camera moves away.
    const bool transient = m_spawned && m_emitter_time_to_live == 0.0f && !editor_enabled;
    if (!transient && (!m_emitter_based_on_camera_pos || editor_enabled) && !Is_In_Range()) {
        return false;
    }

    // if editor enabled
    if (editor_enabled) {
        // if active mouse object
        if (pMouseCursor->m_active_object == this) {
            return true;
        }

        return false;
    }

    return true;
}

bool ParticleEmitter::Is_Draw_Valid(void)
{
    // if not visible
    if (!m_active) {
        return false;
    }

    // if not in camera range
    if (!Is_In_Range()) {
        return false;
    }

    return true;
}

void ParticleEmitter::Set_Image(GLSurface* img)
{
    if (!img) {
        return;
    }

    m_image = img;
}

void ParticleEmitter::Set_Image_Filename(const fs::path& filename)
{
    // remember the filename for saving
    m_image_filename = filename;
    if (filename.is_absolute())
        m_image_filename = fs::relative(filename, pResource_Manager->Get_Game_Pixmaps_Directory());

    // set new image
    Set_Image(pVideo->Get_Surface(m_image_filename, false));
}

void ParticleEmitter::Set_Spawned(bool enable /* = false */)
{
    Animation::Set_Spawned(enable);

    if (!m_spawned) {
        // invalid width
        if (m_rect.m_w < 5.0f) {
            m_rect.m_w = 5.0f;
        }
        // invalid height
        if (m_rect.m_h < 5.0f) {
            m_rect.m_h = 5.0f;
        }
    }
}

void ParticleEmitter::Set_Based_On_Camera_Pos(bool enable)
{
    m_emitter_based_on_camera_pos = enable;
}

void ParticleEmitter::Set_Particle_Based_On_Emitter_Pos(float val)
{
    m_particle_based_on_emitter_pos = val;
}

void ParticleEmitter::Set_Emitter_Rect(float x, float y, float w /* = 0 */, float h /* = 0 */)
{
    // hack: don't set x/y to 0 or the next Set_Pos call will overwrite the start position
    if (Is_Float_Equal(x, 0.0f) && Is_Float_Equal(y, 0.0f)) {
        y = -1.0f;
    }

    Set_Pos(x, y, true);
    m_rect.m_w = w;
    m_rect.m_h = h;

    if (!m_spawned) {
        // invalid width
        if (m_rect.m_w < 5.0f) {
            m_rect.m_w = 5.0f;
        }
        // invalid height
        if (m_rect.m_h < 5.0f) {
            m_rect.m_h = 5.0f;
        }
    }

    m_col_rect.m_w = m_rect.m_w;
    m_col_rect.m_h = m_rect.m_h;
    m_start_rect.m_w = m_rect.m_w;
    m_start_rect.m_h = m_rect.m_h;
}

void ParticleEmitter::Set_Emitter_Rect(const GLRect& rect)
{
    Set_Emitter_Rect(rect.m_x, rect.m_y, rect.m_w, rect.m_h);
}

void ParticleEmitter::Set_Emitter_Time_to_Live(float time)
{
    m_emitter_time_to_live = time;

    // reset time
    m_emitter_living_time = 0.0f;

    if (!m_active) {
        Set_Active(true);
    }
}

void ParticleEmitter::Set_Emitter_Iteration_Interval(float time)
{
    // Clearing the editor field or loading an invalid interval must not
    // accelerate the emitter to its minimum interval.
    if (!std::isfinite(time) || time <= 0.0f) {
        m_emitter_iteration_interval = 1.0f;
        return;
    }
    m_emitter_iteration_interval = std::max(time, 0.001f);
}

void ParticleEmitter::Set_Quota(unsigned int size)
{
    m_emitter_quota = Clamp<unsigned int>(size, 1, 1000);
}

void ParticleEmitter::Set_Speed(float vel_base, float vel_random /* = 2 */)
{
    m_vel = vel_base;
    m_vel_rand = vel_random;
}

void ParticleEmitter::Set_Start_Rot_Z_Uses_Direction(bool enable)
{
    m_start_rot_z_uses_direction = enable;
}

void ParticleEmitter::Set_Const_Rotation_X(float rot, float rot_random /* = 0 */)
{
    m_const_rot_x = rot;
    m_const_rot_x_rand = rot_random;
}

void ParticleEmitter::Set_Const_Rotation_Y(float rot, float rot_random /* = 0 */)
{
    m_const_rot_y = rot;
    m_const_rot_y_rand = rot_random;
}

void ParticleEmitter::Set_Const_Rotation_Z(float rot, float rot_random /* = 0 */)
{
    m_const_rot_z = rot;
    m_const_rot_z_rand = rot_random;
}

void ParticleEmitter::Set_Direction_Range(float start, float range /* = 0 */)
{
    m_angle_start = start;
    m_angle_range = range;
}

void ParticleEmitter::Set_Scale(float nscale, float scale_random /* = 0 */)
{
    m_size_scale = nscale;
    m_size_scale_rand = scale_random;
}

void ParticleEmitter::Set_Horizontal_Gravity(float start, float random /* = 0 */)
{
    m_gravity_x = start;
    m_gravity_x_rand = random;
}

void ParticleEmitter::Set_Vertical_Gravity(float start, float random /* = 0 */)
{
    m_gravity_y = start;
    m_gravity_y_rand = random;
}

void ParticleEmitter::Set_Color(const Color& col, const Color& col_rand /* = Color( static_cast<uint8_t>(0) ) */)
{
    m_color = col;
    m_color_rand = col_rand;

#ifdef _DEBUG
    if (m_color.red + col_rand.red > 255) {
        cerr << "ParticleEmitter::Set_Color random color red (" << static_cast<int>(col_rand.red) << ") is too high for " << path_to_utf8(m_image_filename) << endl;
    }
    if (m_color.green + col_rand.green > 255) {
        cerr << "ParticleEmitter::Set_Color random color green (" << static_cast<int>(col_rand.green) << ") is too high for " << path_to_utf8(m_image_filename) << endl;
    }
    if (m_color.blue + col_rand.blue > 255) {
        cerr << "ParticleEmitter::Set_Color random color blue (" << static_cast<int>(col_rand.blue) << ") is too high for " << path_to_utf8(m_image_filename) << endl;
    }
    if (m_color.alpha + col_rand.alpha > 255) {
        cerr << "ParticleEmitter::Set_Color random color alpha (" << static_cast<int>(col_rand.alpha) << ") is too high for " << path_to_utf8(m_image_filename) << endl;
    }
#endif
}

void ParticleEmitter::Set_Fading_Size(bool enable)
{
    m_fade_size = enable;
}

void ParticleEmitter::Set_Fading_Alpha(bool enable)
{
    m_fade_alpha = enable;
}

void ParticleEmitter::Set_Fading_Color(bool enable)
{
    m_fade_color = enable;
}

void ParticleEmitter::Set_Blending(BlendingMode mode)
{
    m_blending = mode;
}

void ParticleEmitter::Set_Clip_Rect(float x, float y, float w, float h)
{
    Set_Clip_Rect(GLRect(x, y, w, h));
}

void ParticleEmitter::Set_Clip_Rect(const GLRect& rect)
{
    m_clip_rect = rect;

    // invalid width
    if (m_clip_rect.m_w < 0.0f) {
        m_clip_rect.m_w = 0.0f;
    }
    // invalid height
    if (m_clip_rect.m_h < 0.0f) {
        m_clip_rect.m_h = 0.0f;
    }
}

void ParticleEmitter::Set_Clip_Mode(ParticleClipMode mode)
{
    m_clip_mode = mode;
}

void ParticleEmitter::Editor_Activate(void)
{
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // Find active editor
    Editor* p_editor = NULL;

    if (pLevel_Editor->m_enabled)
        p_editor = pLevel_Editor;
    else if (pWorld_Editor->m_enabled)
        p_editor = pWorld_Editor;
    else
        throw(std::runtime_error("Unknown editing environment"));

    // position z
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_pos_z_base"));
    p_editor->Add_Config_Widget(UTF8_("Position z"), UTF8_("Initial depth position. Use values from 0.00011 to 0.12."), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_pos_z, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Pos_Z_Base_Text_Changed, this));

    // position z rand
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_pos_z_rand"));
    p_editor->Add_Config_Widget(UTF8_("Random"), UTF8_("Additional random value"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_pos_z_rand, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Pos_Z_Rand_Text_Changed, this));

    // image filename
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_image_filename"));
    p_editor->Add_Config_Widget(UTF8_("Filename"), UTF8_("Image filename"), editbox);

    editbox->setText(path_to_utf8(m_image_filename).c_str());
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Filename_Text_Changed, this));

    // emitter position based on camera pos
    CEGUI::ToggleButton* checkbox = static_cast<CEGUI::ToggleButton*>(wmgr.createWindow("TSCLook256/Checkbox", "emitter_based_on_camera_pos"));
    p_editor->Add_Config_Widget(UTF8_("Based on camera pos."), UTF8_("The emitter position is based on the camera position"), checkbox);

    checkbox->setSelected(m_emitter_based_on_camera_pos);
    checkbox->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Emitter_Based_On_Camera_Pos_Changed, this));

    // particle position based on emitter pos
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_particle_based_on_emitter_pos"));
    p_editor->Add_Config_Widget(UTF8_("Particles Based on Emitter pos."), UTF8_("The particle position is based on the emitter position"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_particle_based_on_emitter_pos, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Particle_Based_On_Emitter_Pos_Text_Changed, this));

    // emitter width
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_width"));
    p_editor->Add_Config_Widget(UTF8_("Emitter width"), UTF8_("Emitter width in which the particles spawn"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_rect.m_w, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Emitter_Width_Text_Changed, this));

    // emitter height
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_height"));
    p_editor->Add_Config_Widget(UTF8_("Height"), UTF8_("Emitter height in which the particles spawn"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_rect.m_h, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Emitter_Height_Text_Changed, this));

    // emitter time to live
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_time_to_live"));
    p_editor->Add_Config_Widget(UTF8_("Emitter TTL"), UTF8_("Emitter time to live. Set -1 for infinite."), editbox);

    // editbox->setValidationString("[+-]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_emitter_time_to_live, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Emitter_Time_To_Live_Text_Changed, this));

    // emitter interval
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_interval"));
    p_editor->Add_Config_Widget(UTF8_("Emitter interval"), UTF8_("Time between spawning particles. Amount is the quota."), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_emitter_iteration_interval, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Emitter_Interval_Text_Changed, this));

    // quota
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_quota"));
    p_editor->Add_Config_Widget(UTF8_("Quota"), UTF8_("The amount of particles to spawn for an interval"), editbox);

    // editbox->setValidationString("^[+]?\\d*$");
    editbox->setText(int_to_string(m_emitter_quota));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Quota_Text_Changed, this));

    // time to live
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_ttl_base"));
    p_editor->Add_Config_Widget(UTF8_("TTL"), UTF8_("Particle time to live(TTL)"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_time_to_live, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_TTL_Base_Text_Changed, this));

    // time to live rand
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_ttl_rand"));
    p_editor->Add_Config_Widget(UTF8_("Random"), UTF8_("Additional random value"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_time_to_live_rand, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_TTL_Rand_Text_Changed, this));

    // velocity
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_vel_base"));
    p_editor->Add_Config_Widget(UTF8_("Velocity"), UTF8_("Initial particle velocity or speed"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_vel, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Velocity_Base_Text_Changed, this));

    // velocity rand
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_vel_rand"));
    p_editor->Add_Config_Widget(UTF8_("Random"), UTF8_("Additional random value"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_vel_rand, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Velocity_Rand_Text_Changed, this));

    // start rotation x
    /*editbox = static_cast<CEGUI::Editbox *>(wmgr.createWindow( "TSCLook256/Editbox", "emitter_rotation_x_base" ));
    p_editor->Add_Config_Widget( UTF8_("Rotation x"), UTF8_("Initial rotation x"), editbox);

    // editbox->setValidationString( "[+]?[0-9]*\\.?[0-9]*" );
    editbox->setText( float_to_string( start_rotx, 6, 0 ) );
    editbox->subscribeEvent( CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber( &ParticleEmitter::Editor_Rotation_X_Base_Text_Changed, this ) );
    */
    // start rotation y
    /*editbox = static_cast<CEGUI::Editbox *>(wmgr.createWindow( "TSCLook256/Editbox", "emitter_rotation_y_base" ));
    p_editor->Add_Config_Widget( UTF8_("Rotation y"), UTF8_("Initial rotation y"), editbox);

    // editbox->setValidationString( "[+]?[0-9]*\\.?[0-9]*" );
    editbox->setText( float_to_string( start_roty, 6, 0 ) );
    editbox->subscribeEvent( Editbox::EventTextChanged, CEGUI::Event::Subscriber( &ParticleEmitter::Editor_Rotation_Y_Base_Text_Changed, this ) );
    */

    // start rotation z
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_rotation_z_base"));
    p_editor->Add_Config_Widget(UTF8_("Rotation z"), UTF8_("Initial rotation z"), editbox);

    // editbox->setValidationString("[+-]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_start_rotation, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Rotation_Z_Base_Text_Changed, this));

    // start direction is added to the z rotation
    checkbox = static_cast<CEGUI::ToggleButton*>(wmgr.createWindow("TSCLook256/Checkbox", "emitter_start_rot_z_uses_direction"));
    p_editor->Add_Config_Widget(UTF8_("Add direction"), UTF8_("Start direction is added to the z rotation"), checkbox);

    checkbox->setSelected(m_start_rot_z_uses_direction);
    checkbox->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Start_Rot_Z_Uses_Direction_Changed, this));

    // constant rotation x
    /*editbox = static_cast<CEGUI::Editbox *>(wmgr.createWindow( "TSCLook256/Editbox", "emitter_const_rotation_x_base" ));
    p_editor->Add_Config_Widget( UTF8_("Const. rotation x"), UTF8_("Initial constant rotation x"), editbox);

    // editbox->setValidationString( "[+]?[0-9]*\\.?[0-9]*" );
    editbox->setText( float_to_string( m_const_rot_x, 6, 0 ) );
    editbox->subscribeEvent( CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber( &ParticleEmitter::Editor_Const_Rotation_X_Base_Text_Changed, this ) );
    */
    // constant rotation x rand
    /*editbox = static_cast<CEGUI::Editbox *>(wmgr.createWindow( "TSCLook256/Editbox", "emitter_const_rotation_x_rand" ));
    p_editor->Add_Config_Widget( UTF8_("Random"), UTF8_("Additional random value"), editbox);

    // editbox->setValidationString( "[+]?[0-9]*\\.?[0-9]*" );
    editbox->setText( float_to_string( m_const_rot_x_rand, 6, 0 ) );
    editbox->subscribeEvent( CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber( &ParticleEmitter::Editor_Const_Rotation_X_Rand_Text_Changed, this ) );
    */
    // constant rotation y
    /*editbox = static_cast<CEGUI::Editbox *>(wmgr.createWindow( "TSCLook256/Editbox", "emitter_const_rotation_y_base" ));
    p_editor->Add_Config_Widget( UTF8_("Const. rotation y"), UTF8_("Initial constant rotation y"), editbox);

    // editbox->setValidationString( "[+]?[0-9]*\\.?[0-9]*" );
    editbox->setText( float_to_string( m_const_rot_y, 6, 0 ) );
    editbox->subscribeEvent( CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber( &ParticleEmitter::Editor_Const_Rotation_Y_Base_Text_Changed, this ) );
    */
    // constant rotation y rand
    /*editbox = static_cast<CEGUI::Editbox *>(wmgr.createWindow( "TSCLook256/Editbox", "emitter_const_rotation_y_rand" ));
    p_editor->Add_Config_Widget( UTF8_("Random"), UTF8_("Additional random value"), editbox);

    // editbox->setValidationString( "[+]?[0-9]*\\.?[0-9]*" );
    editbox->setText( float_to_string( m_const_rot_y_rand, 6, 0 ) );
    editbox->subscribeEvent( CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber( &ParticleEmitter::Editor_Const_Rotation_Y_Rand_Text_Changed, this ) );
    */
    // constant rotation z
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_const_rotation_z_base"));
    p_editor->Add_Config_Widget(UTF8_("Const. rotation z"), UTF8_("Initial constant rotation z"), editbox);

    // editbox->setValidationString("[+-]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_const_rot_z, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Const_Rotation_Z_Base_Text_Changed, this));

    // constant rotation z rand
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_const_rotation_z_rand"));
    p_editor->Add_Config_Widget(UTF8_("Random"), UTF8_("Additional random value"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_const_rot_z_rand, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Const_Rotation_Z_Rand_Text_Changed, this));

    // direction
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_direction_base"));
    p_editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Initial direction/angle"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_angle_start, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Direction_Base_Text_Changed, this));

    // direction rand
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_direction_rand"));
    p_editor->Add_Config_Widget(UTF8_("Random"), UTF8_("Additional random value"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_angle_range, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Direction_Rand_Text_Changed, this));

    // scale
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_scale_base"));
    p_editor->Add_Config_Widget(UTF8_("Scale"), UTF8_("Initial size scale"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_size_scale, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Scale_Base_Text_Changed, this));

    // scale rand
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_scale_rand"));
    p_editor->Add_Config_Widget(UTF8_("Random"), UTF8_("Additional random value"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_size_scale_rand, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Scale_Rand_Text_Changed, this));

    // horizontal gravity
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_hor_gravity_base"));
    p_editor->Add_Config_Widget(UTF8_("Hor gravity"), UTF8_("Initial horizontal gravity"), editbox);

    // editbox->setValidationString("[+-]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_gravity_x, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Horizontal_Gravity_Base_Text_Changed, this));

    // horizontal gravity rand
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_hor_gravity_rand"));
    p_editor->Add_Config_Widget(UTF8_("Random"), UTF8_("Additional random value"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_gravity_x_rand, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Horizontal_Gravity_Rand_Text_Changed, this));

    // vertical gravity
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_ver_gravity_base"));
    p_editor->Add_Config_Widget(UTF8_("Ver gravity"), UTF8_("Initial vertical gravity"), editbox);

    // editbox->setValidationString("[+-]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_gravity_y, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Vertical_Gravity_Base_Text_Changed, this));

    // vertical gravity rand
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_ver_gravity_rand"));
    p_editor->Add_Config_Widget(UTF8_("Random"), UTF8_("Additional random value"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_gravity_y_rand, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Vertical_Gravity_Rand_Text_Changed, this));

    // clip rect x
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_clip_rect_x"));
    p_editor->Add_Config_Widget(UTF8_("Clip rect x"), UTF8_("Clipping rectangle position x"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_clip_rect.m_x, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Clip_Rect_X_Text_Changed, this));

    // clip rect w
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_clip_rect_w"));
    p_editor->Add_Config_Widget(UTF8_("Width"), UTF8_("Clipping rectangle width"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_clip_rect.m_w, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Clip_Rect_W_Text_Changed, this));

    // clip rect y
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_clip_rect_y"));
    p_editor->Add_Config_Widget(UTF8_("Clip rect y"), UTF8_("Clipping rectangle position y"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_clip_rect.m_y, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Clip_Rect_Y_Text_Changed, this));

    // clip rect h
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "emitter_clip_rect_h"));
    p_editor->Add_Config_Widget(UTF8_("Height"), UTF8_("Clipping rectangle height"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_clip_rect.m_h, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Clip_Rect_H_Text_Changed, this));

    // clip mode
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "emitter_clip_mode"));

    combobox->addItem(new CEGUI::ListboxTextItem("move"));
    combobox->addItem(new CEGUI::ListboxTextItem("reverse"));
    combobox->addItem(new CEGUI::ListboxTextItem("delete"));
    p_editor->Add_Config_Widget(UTF8_("Clip mode"), UTF8_("Clipping mode if particle is out the rectangle"), combobox);

    if (m_clip_mode == PCM_MOVE) {
        combobox->setText("move");
    }
    else if (m_clip_mode == PCM_REVERSE) {
        combobox->setText("reverse");
    }
    else if (m_clip_mode == PCM_DELETE) {
        combobox->setText("delete");
    }

    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&ParticleEmitter::Editor_Clip_Mode_Select, this));

    // init
    Editor_Init(true);
}

bool ParticleEmitter::Editor_Filename_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Image_Filename(utf8_to_path(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Pos_Z_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Pos_Z(string_to_float(str_text), m_pos_z_rand);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Pos_Z_Rand_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Pos_Z(m_pos_z, string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Emitter_Based_On_Camera_Pos_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    bool enabled = static_cast<CEGUI::ToggleButton*>(windowEventArgs.window)->isSelected();

    Set_Based_On_Camera_Pos(enabled);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Particle_Based_On_Emitter_Pos_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Particle_Based_On_Emitter_Pos(string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Emitter_Width_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Emitter_Rect(m_start_pos_x, m_start_pos_y, string_to_float(str_text), m_start_rect.m_h);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Emitter_Height_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Emitter_Rect(m_start_pos_x, m_start_pos_y, m_start_rect.m_w, string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Emitter_Time_To_Live_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Emitter_Time_to_Live(string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Emitter_Interval_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Emitter_Iteration_Interval(string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Quota_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Quota(string_to_int(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_TTL_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Time_to_Live(string_to_float(str_text), m_time_to_live_rand);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_TTL_Rand_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Time_to_Live(m_time_to_live, string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Velocity_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Speed(string_to_float(str_text), m_vel_rand);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Velocity_Rand_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Speed(m_vel, string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Rotation_X_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Rotation_X(string_to_float(str_text), true);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Rotation_Y_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Rotation_Y(string_to_float(str_text), true);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Start_Rot_Z_Uses_Direction_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    bool enabled = static_cast<CEGUI::ToggleButton*>(windowEventArgs.window)->isSelected();

    Set_Start_Rot_Z_Uses_Direction(enabled);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Rotation_Z_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Rotation_Z(string_to_float(str_text), true);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Const_Rotation_X_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Const_Rotation_X(string_to_float(str_text), m_const_rot_z_rand);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Const_Rotation_X_Rand_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Const_Rotation_X(m_const_rot_z, string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Const_Rotation_Y_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Const_Rotation_Y(string_to_float(str_text), m_const_rot_z_rand);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Const_Rotation_Y_Rand_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Const_Rotation_Y(m_const_rot_z, string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Const_Rotation_Z_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Const_Rotation_Z(string_to_float(str_text), m_const_rot_z_rand);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Const_Rotation_Z_Rand_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Const_Rotation_Z(m_const_rot_z, string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Direction_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Direction_Range(string_to_float(str_text), m_angle_range);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Direction_Rand_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Direction_Range(m_angle_start, string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Scale_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Scale(string_to_float(str_text), m_size_scale_rand);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Scale_Rand_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Scale(m_size_scale, string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Horizontal_Gravity_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Horizontal_Gravity(string_to_float(str_text), m_gravity_x_rand);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Horizontal_Gravity_Rand_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Horizontal_Gravity(m_gravity_x, string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Vertical_Gravity_Base_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Vertical_Gravity(string_to_float(str_text), m_gravity_y_rand);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Vertical_Gravity_Rand_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Vertical_Gravity(m_gravity_y, string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Clip_Rect_X_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Clip_Rect(string_to_float(str_text), m_clip_rect.m_y, m_clip_rect.m_w, m_clip_rect.m_h);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Clip_Rect_Y_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Clip_Rect(m_clip_rect.m_x, string_to_float(str_text), m_clip_rect.m_w, m_clip_rect.m_h);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Clip_Rect_W_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Clip_Rect(m_clip_rect.m_x, m_clip_rect.m_y, string_to_float(str_text), m_clip_rect.m_h);
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Clip_Rect_H_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Clip_Rect(m_clip_rect.m_x, m_clip_rect.m_y, m_clip_rect.m_w, string_to_float(str_text));
    Pre_Update();

    return true;
}

bool ParticleEmitter::Editor_Clip_Mode_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();
    std::string str_text = item->getText().c_str();

    if (str_text.compare("move") == 0) {
        Set_Clip_Mode(PCM_MOVE);
    }
    else if (str_text.compare("reverse") == 0) {
        Set_Clip_Mode(PCM_REVERSE);
    }
    else if (str_text.compare("delete") == 0) {
        Set_Clip_Mode(PCM_DELETE);
    }

    Pre_Update();

    return true;
}

/* *** *** *** *** *** AnimationManager *** *** *** *** *** *** *** *** *** *** *** *** */

AnimationManager::AnimationManager(void)
    : ObjectManager<Animation>()
{

}

AnimationManager::~AnimationManager(void)
{
    AnimationManager::Delete_All();
}

void AnimationManager::Update(void)
{
    for (AnimationList::iterator itr = objects.begin(); itr != objects.end();) {
        // get object pointer
        Animation* obj = (*itr);

        // update
        obj->Update();

        // delete if finished
        if (!obj->m_active) {
            itr = objects.erase(itr);
            delete obj;
        }
        // increment
        else {
            ++itr;
        }
    }
}

void AnimationManager::Draw(void)
{
    for (AnimationList::iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        (*itr)->Draw();
    }
}

void AnimationManager::Add(Animation* animation)
{
    if (!animation) {
        return;
    }

    /* todo : particle animations should not set emitter TTL to 0
     * many spawned particle emitters only emit one particle with an emitter which is very slow
    */
    ObjectManager<Animation>::Add(animation);
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
void ParticleEmitter::Upgrade_Emitter_Geometry(XmlAttributes& attributes, int engine_version)
{
    // Legacy aliases take precedence when a level supplies both spellings.
    for (const auto* legacy_name : {"pos_x", "pos_y", "size_x", "size_y"}) {
        const auto legacy = attributes.find(legacy_name);
        if (legacy == attributes.end())
            continue;

        std::string name = legacy_name;
        name.erase(name.find('_'), 1);
        attributes[name] = legacy->second;
        attributes.erase(legacy_name);
    }

    // V1.9 and lower used a different vertical origin.
    attributes.Upgrade_Level_Y_Property(engine_version);
}

void ParticleEmitter::Upgrade_Global_Effect(XmlAttributes& attributes, int engine_version)
{
    // if V.0.99.4 and lower : change lifetime mod to time to live
    if (engine_version < 21 && !attributes.exists("time_to_live")) {
        attributes["time_to_live"] = float_to_string(attributes.fetch<float>("lifetime_mod", 20.0f) * 0.3f);
        attributes.erase("lifetime_mod");
    }

    // if V.0.99.7 and lower : change creation speed to emitter iteration interval
    if (engine_version < 22 && !attributes.exists("emitter_iteration_interval")) {
        attributes["emitter_iteration_interval"] = float_to_string((1.0f / attributes.fetch<float>("creation_speed", 0.3f)) * 0.032f);
        attributes.erase("creation_speed");
    }

    Upgrade_Artwork_Paths(attributes, engine_version, true);

    // change disabled type to quota 0
    if (attributes.exists("type") && attributes["type"] == "0") {
        attributes["quota"] = "0";
        attributes.erase("type");
    }

    // rename attributes
    attributes["posx"]         = int_to_string(attributes.fetch<int>("rect_x", 0));
    attributes["posy"]         = int_to_string(attributes.fetch<int>("rect_y", 0) - 600);
    attributes["sizex"]        = int_to_string(attributes.fetch<int>("rect_w", game_res_w));
    attributes["sizey"]        = int_to_string(attributes.fetch<int>("rect_h", 0));
    attributes["pos_z"]         = float_to_string(attributes.fetch<float>("z", 0.12f));
    attributes["pos_z_rand"]    = float_to_string(attributes.fetch<float>("z_rand", 0.0f));
    attributes["emitter_time_to_live"] = "-1.0";
    if (!attributes.exists("time_to_live"))
        attributes["time_to_live"] = "0.7";
    attributes["emitter_interval"]  = float_to_string(attributes.fetch<float>("emitter_iteration_interval", 0.3f));
    attributes["size_scale"]        = float_to_string(attributes.fetch<float>("scale", 0.2f));
    attributes["size_scale_rand"]   = float_to_string(attributes.fetch<float>("scale_rand", 0.2f));
    attributes["vel"]               = float_to_string(attributes.fetch<float>("speed", 0.2f));
    attributes["vel_rand"]          = float_to_string(attributes.fetch<float>("speed_rand", 8.0f));
    attributes["angle_start"]       = float_to_string(attributes.fetch<float>("dir_range_start", 0.0f));
    attributes["angle_range"]       = float_to_string(attributes.fetch<float>("dir_range_size", 90.0f));
    attributes["const_rot_z"]       = float_to_string(attributes.fetch<float>("const_rotz", -5.0f));
    attributes["const_rot_z_rand"]  = float_to_string(attributes.fetch<float>("const_rotz_rand", 10.0f));

    // Global effects follow the camera and clip above the authored rectangle.
    attributes["emitter_based_on_camera_pos"] = "1";
    attributes["clip_x"] = "0";
    attributes["clip_y"] = "0";
    attributes["clip_w"] = int_to_string(game_res_w);
    attributes["clip_h"] = int_to_string(game_res_h - attributes.fetch<int>("rect_y", 0));

    for (const auto* key : {"rect_x", "rect_y", "rect_w", "rect_h", "pos_x", "pos_y", "size_x", "size_y",
                            "z", "z_rand", "emitter_iteration_interval", "creation_speed", "lifetime_mod",
                            "scale", "scale_rand", "speed", "speed_rand", "dir_range_start", "dir_range_size",
                            "const_rotz", "const_rotz_rand", "file", "image"}) {
        attributes.erase(key);
    }
}

void ParticleEmitter::Upgrade_Artwork_Paths(XmlAttributes& attributes, int engine_version, bool global_effect)
{
    for (const auto* key : {"file", "image", "particle_image"})
        attributes.Normalize_Relative_Asset_Path(key);

    const auto rename_image = [&attributes] {
        if (attributes.exists("image") && !attributes.exists("particle_image")) {
            attributes["particle_image"] = attributes["image"];
            attributes.erase("image");
        }
    };

    if (global_effect)
        rename_image();

    // V1.9 and lower used the fire_1 animation paths.
    if (engine_version < 37) {
        const auto key = global_effect ? "particle_image" : "file";
        for (int i = 1; i <= 4; ++i) {
            const auto frame = int_to_string(i);
            attributes.relocate_image("animation/fire_1/" + frame + ".png",
                                      "animation/particles/fire_" + frame + ".png", key);
        }
    }

    if (!global_effect) {
        // Older emitters used file instead of image.
        if (engine_version < 38 && attributes.exists("file")) {
            attributes["image"] = attributes["file"];
            attributes.erase("file");
        }
        rename_image();
    }
}

namespace {

std::vector<Sprite*> Create_Particle_Emitters_From_XML(XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    ParticleEmitter::Upgrade_Emitter_Geometry(attributes, engine_version);
    ParticleEmitter::Upgrade_Artwork_Paths(attributes, engine_version, false);

    ParticleEmitter* p_emitter = new ParticleEmitter(attributes, p_sprite_manager);
    // set to not spawned
    p_emitter->Set_Spawned(false);

    result.push_back(p_emitter);

    return result;
}

const bool registered_particle_emitter = Register_Level_Object("particle_emitter", "", Create_Particle_Emitters_From_XML);

// if V.1.9 and lower : convert global effect to an advanced particle emitter
std::vector<Sprite*> Create_Global_Effects_From_XML(XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    ParticleEmitter::Upgrade_Global_Effect(attributes, engine_version);

    ParticleEmitter* p_emitter = new ParticleEmitter(attributes, p_sprite_manager);
    p_emitter->Set_Spawned(false);

    result.push_back(p_emitter);
    return result;
}

const bool registered_global_effect = Register_Level_Object("global_effect", "", Create_Global_Effects_From_XML);

} // namespace
} // namespace TSC
