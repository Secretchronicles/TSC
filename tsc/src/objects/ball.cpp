/***************************************************************************
 * ball.cpp  -  ball class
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

#include <cmath>

#include "../core/math/random.hpp"
#include "explosive.hpp"
#include "../level/object_factory.hpp"
#include "../objects/ball.hpp"
#include "temperature_block.hpp"
#include "../core/game_core.hpp"
#include "../enemies/enemy.hpp"
#include "../objects/jewel.hpp"
#include "../enemies/gee.hpp"
#include "../enemies/spika.hpp"
#include "../level/level_player.hpp"
#include "../video/animation.hpp"
#include "../video/img_manager.hpp"
#include "../level/level.hpp"
#include "../gui/hud.hpp"
#include "../core/sprite_manager.hpp"
#include "../user/savegame/save.hpp"
#include "../core/global_basic.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** Ball *** *** *** *** *** *** *** *** *** *** *** */

Ball::Ball(SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "ball")
{
    Ball::Init();
}

Ball::Ball(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "ball")
{
    Ball::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    const int direction = SaveLevelObject::Read_Int(attributes, "direction").value_or(DIR_LEFT);
    m_direction = direction >= DIR_UNDEFINED && direction <= DIR_LAST
        ? static_cast<ObjectDirection>(direction) : DIR_LEFT;

    const int array = SaveLevelObject::Read_Int(attributes, "origin_array").value_or(ARRAY_UNDEFINED);
    const int type = SaveLevelObject::Read_Int(attributes, "origin_type").value_or(TYPE_UNDEFINED);
    Set_Origin(array >= ARRAY_UNDEFINED && array <= ARRAY_LAVA ? static_cast<ArrayType>(array) : ARRAY_UNDEFINED,
               type >= TYPE_UNDEFINED && type <= TYPE_MOUSECURSOR ? static_cast<SpriteType>(type) : TYPE_UNDEFINED);

    // Older Shooterplant shots did not record their gravity override.
    const float default_gravity = m_origin_type == TYPE_SHOOTERPLANT ? 0.0f : m_gravity_max;
    const float gravity = attributes.fetch<float>("gravity_max", default_gravity);
    m_gravity_max = std::isfinite(gravity) ? gravity : default_gravity;

    const auto effect = SaveLevelObject::Read_Int(attributes, "ball_type");
    if (effect && *effect >= FIREBALL_DEFAULT && *effect <= ICEBALL_EXPLOSION)
        Set_Ball_Type(static_cast<BallEffect>(*effect));
    else {
        Clear_Images();
        cerr << "Warning : Invalid ball type in level data" << endl;
        MovingSprite::Destroy();
    }
}


// Deleting a staged or unloaded projectile must not play impact effects.
Ball::~Ball(void) = default;

void Ball::Init(void)
{
    m_sprite_array = ARRAY_ACTIVE;
    m_type = TYPE_BALL;
    m_pos_z = 0.095f;
    m_gravity_max = 20.0f;

    Set_Spawned(true);
    m_camera_range = 2000;

    m_massive_type = MASS_MASSIVE;

    m_glim_mod = 0.1f;
    m_glim_counter = 0.0f;
    m_fire_counter = 0.0f;

    Set_Origin(ARRAY_UNDEFINED, TYPE_UNDEFINED);
    Set_Ball_Type(FIREBALL_DEFAULT);
}

Ball* Ball::Create_Copy() const
{
    Ball* ball = new Ball(m_sprite_manager);
    ball->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    ball->Set_Origin(m_origin_array, m_origin_type);
    ball->m_player_owner = m_player_owner;
    ball->m_gravity_max = m_gravity_max;
    ball->Set_Ball_Type(m_ball_type);
    return ball;
}

std::string Ball::Get_XML_Type_Name()
{
    return "";
}

xmlpp::Element* Ball::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = MovingSprite::Save_To_XML_Node(p_element);

    // direction
    Add_Property(p_node, "direction", m_direction);
    // origin array and type
    Add_Property(p_node, "origin_array", m_origin_array);
    Add_Property(p_node, "origin_type", m_origin_type);
    // type
    Add_Property(p_node, "ball_type", m_ball_type);
    Add_Property(p_node, "gravity_max", m_gravity_max);

    return p_node;
}

void Ball::Load_From_Savegame(SaveLevelObject* save_object)
{
    MovingSprite::Load_From_Savegame(save_object);
    if (m_origin_type == TYPE_PLAYER)
        m_player_owner = LevelPlayer::Load_Projectile_Owner(*save_object, "ball_shooter");
    if (const auto rotation = save_object->Read_Float("ball_rotation"))
        Set_Rotation_Z(*rotation);
}

bool Ball::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    MovingSprite::Save_To_Savegame_XML_Node(element);
    if (m_origin_type == TYPE_PLAYER)
        LevelPlayer::Save_Projectile_Owner(element, "ball_shooter", m_sprite_manager, m_player_owner);
    SaveLevelObject::Write_Float(element, "ball_rotation", m_rotation);
    return true;
}

void Ball::Set_Ball_Type(BallEffect type)
{
    const char* image_set;
    BallEffect ball_type;
    if (type == FIREBALL_DEFAULT || type == FIREBALL_EXPLOSION) {
        image_set = "animation/fireball/ball.imgset";
        ball_type = FIREBALL_DEFAULT;
    }
    else if (type == ICEBALL_DEFAULT || type == ICEBALL_EXPLOSION) {
        image_set = "animation/iceball/ball.imgset";
        ball_type = ICEBALL_DEFAULT;
    }
    else {
        Clear_Images();
        cerr << "Warning : Ball unknown type " << type << endl;
        MovingSprite::Destroy();
        return;
    }

    if (m_named_ranges.count("main") && m_ball_type == ball_type) {
        // The constructor already loaded this set for fire shots. Restart it
        // without rereading the file, including the first frame's random draw.
        for (auto& frame : m_images) {
            frame.m_time = frame.m_info.m_time_min ? frame.m_info.m_time_min : m_anim_time_default;
        }
        m_curr_img = -1;
    }
    else {
        Clear_Images();
        Add_Image_Set("main", image_set);
    }
    Set_Image_Set("main");
    m_ball_type = ball_type;
}

void Ball::Set_Origin(ArrayType origin_array, SpriteType origin_type)
{
    m_origin_array = origin_array;
    m_origin_type = origin_type;
    m_player_owner.reset();
}

void Ball::Set_Player_Origin(const std::shared_ptr<const PlayerOwner>& owner)
{
    Set_Origin(ARRAY_PLAYER, TYPE_PLAYER);
    m_player_owner = owner;
}

bool Ball::Belongs_To_Player(const std::shared_ptr<const PlayerOwner>& owner, bool include_unowned) const
{
    return m_origin_type == TYPE_PLAYER &&
        (m_player_owner ? m_player_owner->lock() == owner : include_unowned);
}

LevelPlayer* Ball::Get_Player_Origin() const
{
    if (m_origin_type != TYPE_PLAYER)
        return nullptr;
    return LevelPlayer::Find_Projectile_Player(m_sprite_manager, m_player_owner);
}

bool Ball::Has_Lost_Player_Owner() const
{
    return m_player_owner && m_player_owner->expired();
}

void Ball::Destroy_Ball(bool with_sound /* = false */)
{
    if (m_auto_destroy)
        return;

    if (with_sound && m_ball_type == FIREBALL_DEFAULT)
        pAudio->Play_Sound("item/fireball_explode.wav");

    Destroy();
}

void Ball::Destroy(void)
{
    if (m_auto_destroy) {
        return;
    }

    if (m_sprite_manager && m_ball_type == FIREBALL_DEFAULT) {
        m_sprite_manager->Add_Animation(std::make_unique<AnimationFireball>(
            m_sprite_manager, m_pos_x + m_col_rect.m_w / 2, m_pos_y + m_col_rect.m_h / 2));
    }
    else if (m_sprite_manager && m_ball_type == ICEBALL_DEFAULT) {
        // create animation
        auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
        Generate_Particles(anim.get());
        anim->Set_Quota(15);
        anim->Emit();
        m_sprite_manager->Add_Animation(std::move(anim));
    }

    MovingSprite::Destroy();
}

void Ball::Update(void)
{
    if (m_auto_destroy)
        return;

    if (Has_Lost_Player_Owner()) {
        // The player can disappear during scene cleanup. Do not start a hit animation.
        MovingSprite::Destroy();
        return;
    }
    if (!m_valid_update) {
        return;
    }

    // if this is out of range
    if (!Is_In_Range()) {
        Destroy();
        return;
    }

    Update_Animation();

    // right
    if (m_velx > 0.0f) {
        m_rotation += pFramerate->m_speed_factor * 40;
    }
    // left
    else {
        m_rotation -= pFramerate->m_speed_factor * 40;
    }

    Apply_Gravity(1.0f);

    // glim animation
    m_glim_counter += pFramerate->m_speed_factor * m_glim_mod;

    // glim animation
    if (m_glim_mod > 0.0f) {
        if (m_glim_mod < 0.05f) {
            m_glim_mod += pFramerate->m_speed_factor * 0.1f;
        }

        if (m_glim_counter > 1.0f) {
            m_glim_counter = 1.0f;
            m_glim_mod = -0.01f;
        }
    }
    else {
        if (m_glim_mod > -0.05f) {
            m_glim_mod -= pFramerate->m_speed_factor * 0.1f;
        }

        if (m_glim_counter < 0.0f) {
            m_glim_counter = 0.0f;
            m_glim_mod = 0.01f;
        }
    }

    // generate fire particle animation
    m_fire_counter += pFramerate->m_speed_factor;
    while (m_fire_counter > 1) {
        Generate_Particles();
        m_fire_counter -= 1;
    }
}

void Ball::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // don't draw if leveleditor mode
    if (editor_level_enabled) {
        return;
    }

    if (m_ball_type == FIREBALL_DEFAULT) {
        Set_Color_Combine(m_glim_counter, m_glim_counter / 1.6f, m_glim_counter / 3, GL_ADD);
    }
    else if (m_ball_type == ICEBALL_DEFAULT) {
        Set_Color_Combine(m_glim_counter / 6.0f, m_glim_counter / 6.0f, m_glim_counter / 6.0f, GL_ADD);
    }

    MovingSprite::Draw(request);
}

void Ball::Generate_Particles(ParticleEmitter* anim /* = NULL */) const
{
    std::unique_ptr<ParticleEmitter> trail;
    if (!anim) {
        if (!m_sprite_manager)
            return;
        // Create an emitter for the trail when the caller did not provide one.
        trail = std::make_unique<ParticleEmitter>(m_sprite_manager);
        anim = trail.get();
    }

    anim->Set_Emitter_Rect(m_col_rect);
    anim->Set_Pos_Z(m_pos_z + 0.0001f);
    if (m_ball_type == FIREBALL_DEFAULT) {
        static constexpr std::array<std::size_t, 3> trail_frames = {0, 1, 3};
        anim->Set_Image(pImage_Manager->Fireball_Frame(trail_frames[Presentation_Random(trail_frames.size())]));

        anim->Set_Time_to_Live(0.2f);
        anim->Set_Color(Color(static_cast<uint8_t>(150 + (m_glim_counter * 100)), 50, 50), Color(static_cast<uint8_t>(0), 200, 200, 0));
    }
    // ice
    else {
        anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
        anim->Set_Time_to_Live(0.5f);
        anim->Set_Color(Color(static_cast<uint8_t>(90), 90, 255));
    }

    anim->Set_Blending(BLEND_ADD);
    anim->Set_Speed(0.35f, 0.3f);
    anim->Set_Scale(0.4f, 0.2f);

    if (trail) {
        trail->Emit();
        m_sprite_manager->Add_Animation(std::move(trail));
    }
}

CollisionValidType Ball::Validate_Collision(Sprite* obj)
{
    if (Has_Lost_Player_Owner())
        return COL_VTYPE_NOT_VALID;

    if (auto* explosive = dynamic_cast<Explosive*>(obj); explosive && explosive->m_active && m_ball_type == FIREBALL_DEFAULT)
        return COL_VTYPE_INTERNAL;

    // basic validation checking
    CollisionValidType basic_valid = Validate_Collision_Ghost(obj);

    // found valid collision
    if (basic_valid != COL_VTYPE_NOT_POSSIBLE) {
        return basic_valid;
    }

    if (dynamic_cast<LevelPlayer*>(obj)) {
        return m_origin_type == TYPE_PLAYER ? COL_VTYPE_NOT_VALID : COL_VTYPE_INTERNAL;
    }
    if (dynamic_cast<Ball*>(obj)) {
        return COL_VTYPE_NOT_VALID;
    }

    if (obj->m_massive_type == MASS_MASSIVE) {
        if (obj->m_sprite_array == ARRAY_ENEMY && m_origin_array == ARRAY_ENEMY) {
            return COL_VTYPE_NOT_VALID;
        }

        return COL_VTYPE_BLOCKING;
    }
    else if (obj->m_massive_type == MASS_HALFMASSIVE) {
        // if moving downwards and the object is on bottom
        if (m_vely >= 0.0f && Is_On_Top(obj)) {
            return COL_VTYPE_BLOCKING;
        }
    }

    return COL_VTYPE_NOT_VALID;
}

void Ball::Handle_Collision(ObjectCollision* collision)
{
    // Ignore destroyed projectiles and shots whose player has disappeared.
    if (m_auto_destroy || Has_Lost_Player_Owner()) {
        return;
    }

    MovingSprite::Handle_Collision(collision);
}

void Ball::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (!player)
        return;

    // velocity hit
    if (collision->m_direction == DIR_LEFT) {
        if (player->m_velx > 0.0f) {
            player->m_velx *= 0.3f;
        }
    }
    else if (collision->m_direction == DIR_RIGHT) {
        if (player->m_velx < 0.0f) {
            player->m_velx *= 0.3f;
        }
    }
    else if (collision->m_direction == DIR_UP) {
        if (player->m_vely > 0.0f) {
            player->m_vely *= 0.2f;
        }
    }
    else if (collision->m_direction == DIR_DOWN) {
        if (player->m_vely < 0.0f) {
            player->m_vely *= 0.4f;
        }
    }

    pAudio->Play_Sound("item/fireball_repelled.wav");
    Destroy();
}

void Ball::Handle_Collision_Enemy(ObjectCollision* collision)
{
    auto* enemy = dynamic_cast<Enemy*>(collision->m_obj);
    if (!enemy)
        return;

    // if enemy is not vulnerable
    if ((m_ball_type == FIREBALL_DEFAULT && enemy->m_fire_resistant) || (m_ball_type == ICEBALL_DEFAULT && enemy->m_ice_resistance >= 1)) {
        pAudio->Play_Sound("item/fireball_repelled.wav");
    }
    // make enemy handle the ball
    else {
        enemy->Handle_Ball_Hit(*this, collision);
    }

    Destroy();
}

void Ball::Handle_Collision_Massive(ObjectCollision* collision)
{
    if (auto* explosive = dynamic_cast<Explosive*>(collision->m_obj);
        explosive && explosive->m_active && m_ball_type == FIREBALL_DEFAULT) {
        explosive->Ignite();
        Destroy_Ball(true);
        return;
    }

    if (auto* block = dynamic_cast<TemperatureBlock*>(collision->m_obj)) {
        if (block->React_To_Projectile(m_ball_type == FIREBALL_DEFAULT)) {
            Destroy_Ball(true);
            return;
        }
    }

    if (collision->m_direction == DIR_DOWN) {
        // if directly hitting the ground
        if (m_velx < 0.1f && m_velx > -0.1f) {
            Destroy_Ball(true);
            return;
        }

        if (m_ball_type == FIREBALL_DEFAULT) {
            m_vely = -10.0f;

            // create animation
            auto anim = std::make_unique<AnimationFireball>(
                m_sprite_manager, m_pos_x + m_col_rect.m_w / 2, m_pos_y + m_col_rect.m_h / 2);
            anim->Set_Fading_Speed(3.0f);
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(anim));
        }
        else if (m_ball_type == ICEBALL_DEFAULT) {
            m_vely = -5.0f;

            // create animation
            auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
            anim->Set_Pos(m_pos_x + m_col_rect.m_w / 2, m_pos_y + m_col_rect.m_h / 2, true);
            anim->Set_Image(pVideo->Get_Surface("animation/particles/cloud.png"));
            anim->Set_Direction_Range(0, 180);
            anim->Set_Quota(3);
            anim->Set_Time_to_Live(0.8f);
            anim->Set_Pos_Z(m_pos_z + 0.0001f);
            anim->Set_Color(Color(static_cast<uint8_t>(50), 50, 250));
            anim->Set_Blending(BLEND_ADD);
            anim->Set_Speed(0.5f, 0.4f);
            anim->Set_Scale(0.3f, 0.4f);
            anim->Emit();
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(anim));
        }
    }
    // other directions
    else {
        Destroy_Ball(true);
    }
}

void Ball::Handle_Collision_Lava(ObjectCollision* collision)
{
    // Fireballs jump when colliding with lava, ice balls melt.
    if (m_ball_type == FIREBALL_DEFAULT)
        m_vely = -25.0f;
    else
        Destroy_Ball(true);
}

void Ball::Handle_out_of_Level(ObjectDirection dir)
{
    // ignore top
    if (dir == DIR_TOP) {
        return;
    }

    Destroy_Ball(true);
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

const bool registered_ball = Register_Level_Object<Ball>("ball");

} // namespace
} // namespace TSC
