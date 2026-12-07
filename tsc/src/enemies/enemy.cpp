/***************************************************************************
 * enemy.cpp  -  base class for all enemies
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

#include "../enemies/enemy.hpp"
#include <cmath>
#include "../core/camera.hpp"
#include "../video/animation.hpp"
#include "../user/savegame/savegame.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../level/level_player.hpp"
#include "../level/level_manager.hpp"
#include "../scripting/events/die_event.hpp"
#include "../gui/hud.hpp"
#include "../core/sprite_manager.hpp"
#include "../objects/jewel.hpp"

namespace TSC {

/* *** *** *** *** *** *** Enemy *** *** *** *** *** *** *** *** *** *** *** */

Enemy::Enemy(SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "enemy")
{
    m_sprite_array = ARRAY_ENEMY;
    m_type = TYPE_ENEMY;
    m_blowable = true;

    m_camera_range = 1500;

    m_massive_type = MASS_MASSIVE;
    m_state = STA_FALL;
    m_can_be_ground = true;
    m_dead = false;
    m_counter = 0.0f;
    m_dying_counter = 0.0f;
    m_color = COL_DEFAULT;

    m_kill_sound = "enemy/furball/die.ogg";
    m_kill_points = 10;

    m_velx_max = 0.0f;
    m_velx_gain = 0.0f;

    m_fire_resistant = false;
    m_can_be_hit_from_shell = true;
}

Enemy::~Enemy(void)
{

}

bool Enemy::Set_Custom_Scale(float scale)
{
    if (!std::isfinite(scale) || scale < 0.25f || scale > 4.0f || m_dead)
        return false;

    // Normalize any old visual-only scale before resizing collision bounds.
    if (!m_scale_affects_rect)
        Set_Scale(1.0f);
    Set_Scale_Affects_Rect(true);
    Set_Scale(scale, true);
    Update_Position_Rect();
    m_custom_scale = scale;
    return true;
}

void Enemy::Load_From_Savegame(SaveLevelObject* save_object)
{
    MovingSprite::Load_From_Savegame(save_object);
    if (save_object->exists("custom_scale"))
        Set_Custom_Scale(string_to_float(save_object->Get_Value("custom_scale")));


    // dead
    if (save_object->exists("dead")) {
        Set_Dead(string_to_int(save_object->Get_Value("dead")) > 0);
    }
}

bool Enemy::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    MovingSprite::Save_To_Savegame_XML_Node(p_element);
    if (m_custom_scale != 1.0f)
        Add_Property(p_element, "custom_scale", m_custom_scale);


    // dead ( only save if needed )
    if (m_dead) {
        Add_Property(p_element, "dead", int_to_string(m_dead));
    }

    return true;
}

void Enemy::Set_Dead(bool enable /* = true */)
{
    m_dead = enable;
    m_can_be_ground = false; // Once dead can’t stand on it anymore

    if (m_dead) {
        // Issue the die event
        Scripting::DieEvent evt;
        evt.Fire(pActive_Level->m_mruby, this);
    }

    Update_Valid_Update();
}

void Enemy::Update(void)
{
    MovingSprite::Update();

    // dying animation
    if (m_dead && m_active) {
        Update_Dying();
    }
}

void Enemy::Update_Dying()
{
    // Increase dying animation counter
    m_dying_counter += pFramerate->m_speed_factor;

    // By convention, enemies’ DownGrade(true) implementation
    // turns them upside down.
    // FIXME: Use a proper boolean for this.
    if (Is_Float_Equal(m_rotation, 180.0f))
        Update_Instant_Dying();
    else
        Update_Normal_Dying();
}

void Enemy::Update_Normal_Dying()
{
    float speed = pFramerate->m_speed_factor * 0.05f;

    Add_Scale_X(-speed * 0.5f);
    Add_Scale_Y(-speed);

    if (m_scale_y < 0.01f) {
        Set_Scale(1.0f);
        Set_Active(false);
    }
}

void Enemy::Update_Instant_Dying()
{
    // a little bit upwards first
    if (m_dying_counter < 5.0f)
        Move(0.0f, -5.0f);
    // if not below the ground : fall
    else if (m_col_rect.m_y < pActive_Camera->m_limit_rect.m_y)
        Move(0.0f, 20.0f);
    // if below disable
    else {
        m_rotation = 0.0f;
        Set_Active(false);
    }
}

void Enemy::Update_Late(void)
{
    // another object controls me
    if (m_state == STA_OBJ_LINKED) {
        // todo: have a parent pointer and use that instead of always the player
        Move(pLevel_Player->m_velx, pLevel_Player->m_vely);

        // handle collisions manually
        m_massive_type = MASS_MASSIVE;
        ObjectCollisionType* col_list = Collision_Check(&m_col_rect);
        Add_Collisions(col_list, true);
        delete col_list;
        Handle_Collisions();
        m_massive_type = MASS_PASSIVE;
    }
}

void Enemy::Update_Velocity(void)
{
    // note: this is currently only useful for walker enemy types
    if (m_direction == DIR_RIGHT) {
        if (m_velx < m_velx_max) {
            Add_Velocity_X_Max(m_velx_gain, m_velx_max);
            Set_Animation_Speed(m_velx / m_velx_max);
        }
        else if (m_velx > m_velx_max) {
            Add_Velocity_X_Min(-m_velx_gain, m_velx_max);
            Set_Animation_Speed(m_velx / m_velx_max);
        }
    }
    else if (m_direction == DIR_LEFT) {
        if (m_velx > -m_velx_max) {
            Add_Velocity_X_Min(-m_velx_gain, -m_velx_max);
            Set_Animation_Speed(m_velx / -m_velx_max);
        }
        else if (m_velx < -m_velx_max) {
            Add_Velocity_X_Max(m_velx_gain, -m_velx_max);
            Set_Animation_Speed(m_velx / -m_velx_max);
        }
    }
}

void Enemy::Generate_Hit_Animation(ParticleEmitter* anim /* = NULL */) const
{
    bool create_anim = false;

    if (!anim) {
        create_anim = true;
        // create animation
        anim = new ParticleEmitter(m_sprite_manager);
    }

    anim->Set_Emitter_Rect(m_col_rect.m_x, m_pos_y + (m_col_rect.m_h / 3), m_col_rect.m_w);
    anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
    anim->Set_Quota(4);
    anim->Set_Pos_Z(m_pos_z - m_pos_z_delta);
    anim->Set_Time_to_Live(0.3f);
    Color col_rand = Color(static_cast<uint8_t>(rand() % 5), rand() % 5, rand() % 100, 0);
    // not bright enough
    /*if( col_rand.red + col_rand.green + col_rand.blue < 250 )
    {
        // boost a random color
        unsigned int rand_color = ( rand() % 3 );

        // yellow
        if( rand_color == 0 )
        {
            col_rand.red = 175;
            col_rand.green = 175;
        }
        // green
        else if( rand_color == 1 )
        {
            col_rand.green = 175;
        }
        // blue
        else
        {
            col_rand.blue = 175;
        }
    }*/
    anim->Set_Color(Color(static_cast<uint8_t>(250), 250, 150, 255), col_rand);
    anim->Set_Speed(0.5f, 2.6f);
    anim->Set_Scale(0.2f, 0.6f);
    anim->Set_Direction_Range(220, 100);
    anim->Set_Fading_Alpha(true);
    //anim->Set_Fading_Size( 1 );
    anim->Set_Blending(BLEND_ADD);

    if (create_anim) {
        anim->Emit();
        pActive_Animation_Manager->Add(anim);
    }
}

void Enemy::Handle_Collision(ObjectCollision* collision)
{
    if (m_dead) {
        return;
    }

    if (collision->m_array == ARRAY_PLAYER && pLevel_Player && collision->m_obj == pLevel_Player &&
        pLevel_Player->Try_Lemon_Hit(*this, Get_Opposite_Direction(collision->m_direction)))
        return;

    MovingSprite::Handle_Collision(collision);
}

void Enemy::Handle_Collision_Lava(ObjectCollision* p_collision)
{
    if (p_collision->m_direction == DIR_UNDEFINED)
        return;

    // Delegate to Lava::Handle_Collision_Enemy()
    Send_Collision(p_collision);
}

void Enemy::Handle_Collision_Massive(ObjectCollision* p_collision)
{
    if (p_collision->m_obj->m_type == TYPE_CRATE)
        Send_Collision(p_collision);
    else
        MovingSprite::Handle_Collision_Massive(p_collision);
}

void Enemy::Handle_out_of_Level(ObjectDirection dir)
{
    // abyss
    if (dir == DIR_BOTTOM) {
        DownGrade(true);
    }

    if (dir == DIR_LEFT) {
        Set_Pos_X(pActive_Camera->m_limit_rect.m_x - m_col_pos.m_x);
    }
    else if (dir == DIR_RIGHT) {
        Set_Pos_X(pActive_Camera->m_limit_rect.m_x + pActive_Camera->m_limit_rect.m_w - m_col_pos.m_x - m_col_rect.m_w - 0.01f);
    }

    if (dir == DIR_LEFT || dir == DIR_RIGHT) {
        Turn_Around(dir);
    }
}

// Note that, depending on the ball type, this hook is only called
// if the enemy is vulnerable to the given type of ball (m_fire_reistant
// and m_ice_resistance).
void Enemy::Handle_Ball_Hit(const Ball& ball, const ObjectCollision* p_collision)
{
    Ball_Destroy_Animation(ball);

    // play enemy kill sound
    pAudio->Play_Sound(m_kill_sound);

    if (ball.m_ball_type == FIREBALL_DEFAULT) {
        // get points
        gp_hud->Add_Points(m_kill_points, ball.m_pos_x, ball.m_pos_y, "", static_cast<uint8_t>(255), true);

        // Generate jewel
        Ball_Generate_Jewel(p_collision);

        Set_Active(false);
        DownGrade(true);
        pLevel_Player->Add_Kill_Multiplier();
    }
    else if (ball.m_ball_type == ICEBALL_DEFAULT) {
        Freeze();
    }
}

xmlpp::Element* Enemy::Save_To_XML_Node(xmlpp::Element* p_element)
{
    return MovingSprite::Save_To_XML_Node(p_element);
}

std::string Enemy::Create_Name() const
{
    std::stringstream ss;
    ss << m_name
       << " " << _(Get_Direction_Name(m_start_direction).c_str());

    return ss.str();
}

bool Enemy::Is_Update_Valid()
{
    if (m_dead || m_freeze_counter)
        return false;

    return true;
}

void Enemy::Ball_Destroy_Animation(const Ball& ball)
{
    // animation
    ParticleEmitter* anim = new ParticleEmitter(m_sprite_manager);
    anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
    anim->Set_Time_to_Live(0.2f, 0.4f);
    anim->Set_Fading_Alpha(true);
    anim->Set_Fading_Size(true);
    anim->Set_Speed(0.5f, 2.2f);
    anim->Set_Blending(BLEND_DRIVE);

    // enemy rect particle animation
    for (unsigned int w = 0; w < m_col_rect.m_w; w += 15) {
        for (unsigned int h = 0; h < m_col_rect.m_h; h += 15) {
            anim->Set_Pos(m_pos_x + w, m_pos_y + h);

            Color anim_color, anim_color_rand;
            if (ball.m_ball_type == FIREBALL_DEFAULT) {
                anim_color = Color(static_cast<uint8_t>(250), 170, 150);
                anim_color_rand = Color(static_cast<uint8_t>(rand() % 5), rand() % 85, rand() % 25, 0);
            }
            else {
                anim_color = Color(static_cast<uint8_t>(150), 150, 240);
                anim_color_rand = Color(static_cast<uint8_t>(rand() % 80), rand() % 80, rand() % 10, 0);
            }
            anim->Set_Color(anim_color, anim_color_rand);
            anim->Emit();
        }
    }

    pActive_Animation_Manager->Add(anim);
}

void Enemy::Ball_Generate_Jewel(const ObjectCollision* p_collision)
{
    // create jewel
    MovingSprite* jewel = new FallingJewel(m_sprite_manager, p_collision->m_direction);
    jewel->Set_Spawned(true);
    // set optimal position
    jewel->Set_Pos(m_rect.m_x + ((m_rect.m_w / 2) - (jewel->m_rect.m_w / 2)), m_rect.m_y + ((m_rect.m_h / 2) - (jewel->m_rect.m_h / 2)), true);
    // add jewel
    m_sprite_manager->Add(jewel);
}

void Enemy::Set_Massive_Type(MassiveType type)
{
    // Ignore to prevent "m" toggling in editor
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
