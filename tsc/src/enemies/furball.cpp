/***************************************************************************
 * furball.cpp  -  little moving around enemy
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

#include "../level/object_factory.hpp"
#include "../enemies/furball.hpp"
#include "../user/savegame/save_level.hpp"
#include <algorithm>
#include <cmath>
#include "../core/game_core.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/level_player.hpp"
#include "../gui/hud.hpp"
#include "../core/i18n.hpp"
#include "../video/animation.hpp"
#include "../level/level_manager.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "../scripting/events/downgrade_event.hpp"
#include "../core/global_basic.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** Furball *** *** *** *** *** *** *** *** *** *** *** */

// A legacy Ruby color change swaps the behavior without replacing the scripted object.
class FurballVariant {
public:
    FurballVariant(const char* artwork, int points, float ice_resistance,
                   float walk_speed, float walk_gain, float run_speed, float run_gain)
        : artwork(artwork), points(points), ice_resistance(ice_resistance),
          walk_speed(walk_speed), walk_gain(walk_gain), run_speed(run_speed), run_gain(run_gain)
    {
    }

    virtual ~FurballVariant() = default;
    virtual bool Is_Boss() const { return false; }
    virtual void Stomp(Furball& furball) const;
    virtual void Start_Stomp_Death(Furball& furball) const;
    virtual void Update_Stomp_Death(Furball& furball) const;
    virtual void Update_Speed(Furball& furball) const;

    const char* const artwork;
    const int points;
    const float ice_resistance;

private:
    const float walk_speed;
    const float walk_gain;
    const float run_speed;
    const float run_gain;
};

class FurballBossVariant final : public FurballVariant {
public:
    FurballBossVariant() : FurballVariant("boss", 2500, 1.0f, 4.0f, 0.6f, 6.0f, 0.8f) {}
    bool Is_Boss() const override { return true; }
    void Stomp(Furball& furball) const override;
    void Start_Stomp_Death(Furball& furball) const override;
    void Update_Stomp_Death(Furball& furball) const override;
    void Update_Speed(Furball& furball) const override;
};

namespace {

const FurballVariant land_furball("brown", 10, 0.0f, 2.7f, 0.2f, 4.0f, 0.3f);
const FurballVariant ice_furball("blue", 50, 0.9f, 4.5f, 0.3f, 6.7f, 0.5f);
const FurballBossVariant boss_furball;

} // namespace

Furball::Furball(SpriteManager* sprite_manager)
    : Furball(sprite_manager, COL_BROWN)
{
}

Furball::Furball(SpriteManager* sprite_manager, DefaultColor color)
    : Enemy(sprite_manager)
{
    Init(color);
}

std::unique_ptr<Furball> Furball::Create_Authored(SpriteManager* manager, DefaultColor color)
{
    // Legacy level coordinates were set against the brown image before recoloring.
    switch (color) {
    case COL_BLUE: return std::unique_ptr<Furball>(new IceFurball(manager, COL_BROWN));
    case COL_BLACK: return std::unique_ptr<Furball>(new FurballBoss(manager, COL_BROWN));
    default: return std::make_unique<LandFurball>(manager);
    }
}

Furball* Furball::Create_From_XML(XmlAttributes& attributes, SpriteManager* sprite_manager)
{
    const auto color = static_cast<DefaultColor>(Get_Color_Id(attributes.fetch("color", Get_Color_Name(COL_BROWN))));
    auto furball = Create_Authored(sprite_manager, color);
    // Position and direction are shared by all authored variants.
    furball->Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);
    furball->Set_Color(color);
    furball->Set_Direction(Get_Direction_Id(attributes.fetch("direction", Get_Direction_Name(furball->m_start_direction))));

    if (furball->Is_Boss()) {
        // Max downgrade count.
        furball->Set_Max_Downgrade_Count(attributes.fetch<int>("max_downgrade_count", furball->m_max_downgrade_count));

        // Level ends if killed.
        furball->Set_Level_Ends_If_Killed(attributes.fetch<bool>("level_ends_if_killed", furball->m_level_ends_if_killed));
    }
    return furball.release();
}

Furball::~Furball(void)
{
    //
}

void Furball::Init(DefaultColor color)
{
    m_type = TYPE_FURBALL;
    m_name = "Furball";
    m_pos_z = 0.09f;
    m_gravity_max = 19.0f;

    m_counter_hit = 0.0f;
    m_counter_running = 0.0f;
    m_running_particle_counter = 0.0f;
    m_downgrade_count = 0;
    m_max_downgrade_count = 5;
    m_level_ends_if_killed = true;

    m_color_type = COL_DEFAULT;
    Set_Color(color);
    m_state = STA_FALL;
    Set_Moving_State(STA_WALK);
    Set_Direction(DIR_RIGHT);
}

Furball* Furball::Create_Copy() const
{
    auto furball = Create_Authored(m_sprite_manager, m_color_type);
    furball->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    furball->Set_Color(m_color_type);
    furball->Set_Direction(m_start_direction);
    if (Is_Boss()) {
        furball->Set_Max_Downgrade_Count(m_max_downgrade_count);
        furball->Set_Level_Ends_If_Killed(m_level_ends_if_killed);
    }
    return furball.release();
}

std::string Furball::Get_XML_Type_Name()
{
    return "furball";
}

xmlpp::Element* Furball::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Enemy::Save_To_XML_Node(p_element);

    Add_Property(p_node, "color", Get_Color_Name(m_color_type));
    Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));

    if (Is_Boss()) {
        Add_Property(p_node, "max_downgrade_count", m_max_downgrade_count);
        Add_Property(p_node, "level_ends_if_killed", m_level_ends_if_killed);
    }

    return p_node;
}

void Furball::Load_From_Savegame(SaveLevelObject* save_object)
{
    auto& properties = save_object->m_properties;
    const auto color_name = save_object->Get_Value("furball_runtime_color");
    if (!color_name.empty()) {
        const auto color = Get_Color_Id(color_name);
        if (color == COL_BROWN || color == COL_BLUE || color == COL_BLACK) {
            const GLPoint saved_position(m_pos_x, m_pos_y);
            Set_Color(color);
            Set_Pos(saved_position.m_x, saved_position.m_y);
        }
    }

    Enemy::Load_From_Savegame(save_object);
    if (Is_Boss()) {
        Set_Max_Downgrade_Count(properties.fetch<int>("furball_boss_max_hits", m_max_downgrade_count));
        Set_Level_Ends_If_Killed(properties.fetch<bool>("furball_boss_ends_level", m_level_ends_if_killed));
    }

    if (save_object->exists("stomp_hits_left"))
        Set_Stomp_Hits(string_to_int(save_object->Get_Value("stomp_hits_left")));

    if (Is_Boss() && !m_dead && save_object->exists("furball_boss_hits")) {
        m_downgrade_count = std::clamp(properties.fetch<int>("furball_boss_hits", 0),
                                       0, std::max(0, m_max_downgrade_count - 1));
        const auto timer = [&properties](const char* key, float limit) {
            const float value = properties.fetch<float>(key, 0.0f);
            return std::isfinite(value) ? std::clamp(value, 0.0f, limit) : 0.0f;
        };
        m_counter_hit = timer("furball_boss_hit_elapsed", 60.0f);
        m_counter_running = timer("furball_boss_charge_elapsed", 120.0f);

        const GLPoint saved_position(m_pos_x, m_pos_y);
        if (m_state == STA_STAY) {
            Set_Image_Set("hit");
            Set_Animation(false);
        }
        else if (m_state == STA_RUN) {
            Set_Image_Set("walk");
            Set_Animation_Speed(1.142);
        }
        Set_Pos(saved_position.m_x, saved_position.m_y);
        const float rotation = properties.fetch<float>("furball_boss_rotation", 0.0f);
        if (std::isfinite(rotation))
            Set_Rotation_Z(rotation);
        Update_Velocity_Max();
    }

    Update_Rotation_Hor();
}

bool Furball::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    Enemy::Save_To_Savegame_XML_Node(element);
    Add_Property(element, "furball_runtime_color", Get_Color_Name(m_color_type));
    if (Is_Boss()) {
        Add_Property(element, "furball_boss_max_hits", m_max_downgrade_count);
        Add_Property(element, "furball_boss_ends_level", m_level_ends_if_killed);
    }
    if (m_stomp_hits_left > 1)
        Add_Property(element, "stomp_hits_left", m_stomp_hits_left);
    if (Is_Boss() && !m_dead) {
        Add_Property(element, "furball_boss_hits", m_downgrade_count);
        Add_Property(element, "furball_boss_hit_elapsed", m_counter_hit);
        Add_Property(element, "furball_boss_charge_elapsed", m_counter_running);
        Add_Property(element, "furball_boss_rotation", m_rotation);
    }
    return true;
}

void Furball::Set_Stomp_Hits(int hits)
{
    m_stomp_hits_left = std::clamp(hits, 1, 100);
}

void Furball::Set_Max_Downgrade_Count(int max_downgrade_counts)
{
    m_max_downgrade_count = max_downgrade_counts;

    if (m_max_downgrade_count < 0) {
        m_max_downgrade_count = 0;
    }
}

void Furball::Set_Level_Ends_If_Killed(bool level_ends_if_killed)
{
    m_level_ends_if_killed = level_ends_if_killed;
}

void Furball::Set_Direction(const ObjectDirection dir)
{
    // already set
    if (m_start_direction == dir) {
        return;
    }

    Enemy::Set_Direction(dir, true);

    Update_Rotation_Hor(true);
}

void Furball::Set_Color(const DefaultColor& col)
{
    // already set
    if (m_color_type == col) {
        return;
    }

    if (col != COL_BROWN && col != COL_BLUE && col != COL_BLACK) {
        cerr << "Error : Unknown Furball Color " << col << endl;
        return;
    }

    Clear_Images();
    m_color_type = col;
    switch (col) {
    case COL_BLUE: m_variant = &ice_furball; break;
    case COL_BLACK: m_variant = &boss_furball; break;
    default: m_variant = &land_furball; break;
    }

    m_type = Is_Boss() ? TYPE_FURBALL_BOSS : TYPE_FURBALL;
    const std::string filename_dir = m_variant->artwork;
    m_kill_points = m_variant->points;
    m_fire_resistant = Is_Boss();
    m_ice_resistance = m_variant->ice_resistance;
    m_can_be_hit_from_shell = !Is_Boss();

    Update_Velocity_Max();

    Add_Image_Set("walk", "enemy/furball/" + filename_dir + "/walk.imgset");
    Add_Image_Set("turn", "enemy/furball/" + filename_dir + "/turn.imgset", 0, &m_turn_start, &m_turn_end);
    Add_Image_Set("dead", "enemy/furball/" + filename_dir + "/dead.imgset");
    if (Is_Boss()) {
        Add_Image_Set("hit", "enemy/furball/" + filename_dir + "/hit.imgset");
    }

    Set_Image_Set("walk", true);
}

bool Furball::Is_Boss() const
{
    return m_variant->Is_Boss();
}

bool Furball::Set_Gravity_Direction(ObjectDirection direction)
{
    if (!Enemy::Set_Gravity_Direction(direction))
        return false;
    Set_Tile_Rotation(Gravity_Rotation());
    return true;
}

void Furball::Turn_Around(ObjectDirection col_dir /* = DIR_UNDEFINED */)
{
    if (Get_Gravity_Direction() != DIR_DOWN) {
        const auto local = To_Gravity_Local_Direction(col_dir);
        if (local != DIR_UNDEFINED && local != m_direction)
            return;
        m_direction = Get_Opposite_Direction(m_direction);
        if (local == DIR_UNDEFINED)
            Update_Rotation_Hor();
        else
            Set_Image_Set("turn");
        return;
    }

    Enemy::Turn_Around(col_dir);

    if (col_dir == DIR_LEFT || col_dir == DIR_RIGHT) {
        if (m_state == STA_WALK || m_state == STA_RUN) {
            m_velx *= 0.5f;
        }

        // set turn around image
        Set_Image_Set("turn");
    }
    // only update rotation if no turn around image
    else {
        Update_Rotation_Hor();
    }
}

void FurballVariant::Stomp(Furball& furball) const
{
    if (furball.m_stomp_hits_left > 1) {
        --furball.m_stomp_hits_left;
        furball.Generate_Hit_Animation();
    }
    else {
        furball.Set_Dead(true);
    }
}

void FurballBossVariant::Stomp(Furball& furball) const
{
    // Do not take another hit while recovering or charging.
    if (furball.m_state == STA_STAY || furball.m_state == STA_RUN)
        return;

    // Increment the count before issuing the downgrade event.
    ++furball.m_downgrade_count;
    Scripting::DowngradeEvent event(furball.m_downgrade_count, furball.m_max_downgrade_count);
    event.Fire(furball);

    if (furball.m_downgrade_count == furball.m_max_downgrade_count) {
        furball.Set_Dead(true);
    }
    else {
        furball.Generate_Hit_Animation();
        // A script may have changed the color during the downgrade event.
        if (furball.Is_Boss())
            furball.Set_Image_Set("hit");
        furball.Set_Moving_State(STA_STAY);
    }
}

void FurballVariant::Start_Stomp_Death(Furball& furball) const
{
    furball.Set_Scale_Directions(true, false, true, true);
}

void FurballBossVariant::Start_Stomp_Death(Furball& furball) const
{
    // Scaling the collision rectangle is part of the boss death animation.
    furball.Set_Scale_Affects_Rect(true);
    if (furball.m_level_ends_if_killed) {
        pAudio->Fadeout_Music(500);
        pAudio->Play_Music("game/courseclear_A.ogg", false, false);
    }
}

void Furball::DownGrade(bool force /* = false */)
{
    if (force)
        Set_Dead(true);
    else
        m_variant->Stomp(*this);

    if (!m_dead)
        return;

    m_massive_type = MASS_PASSIVE;
    m_counter = 0.0f;
    m_velx = 0.0f;
    m_vely = 0.0f;
    // Dead image.
    Set_Image_Set("dead");

    // A stomp and every boss death use the variant's death animation.
    if (!force || Is_Boss()) {
        Generate_Hit_Animation();
        m_variant->Start_Stomp_Death(*this);
    }
    else {
        // Falling death.
        Set_Rotation_Z(180);
        Set_Scale_Directions(true, true, true, true);
    }
}

void FurballVariant::Update_Stomp_Death(Furball& furball) const
{
    furball.Enemy::Update_Normal_Dying();
}

void FurballBossVariant::Update_Stomp_Death(Furball& furball) const
{
    if (furball.m_scale_x > 0.1f) {
        float speed_x = pFramerate->m_speed_factor * 10.0f;

        if (furball.m_direction == DIR_LEFT) {
            speed_x *= -1;
        }

        furball.Add_Rotation_Z(speed_x);
        furball.Add_Scale(-pFramerate->m_speed_factor * 0.025f);

        // star animation
        if (furball.m_dying_counter >= 1.0f) {
            furball.Generate_Smoke(static_cast<unsigned int>(furball.m_dying_counter), 0.3f);
            furball.m_dying_counter -= static_cast<int>(furball.m_dying_counter);
        }

        // finished scale out animation
        if (furball.m_scale_x <= 0.1f) {
            // sound
            pAudio->Play_Sound(furball.m_kill_sound);

            // star explosion animation
            furball.Generate_Smoke(30);

            // set empty image
            furball.MovingSprite::Set_Image(NULL, false, false);
            // reset counter
            furball.m_dying_counter = 0;
        }
    }
    // after scale animation
    else {
        // wait some time
        if (furball.m_dying_counter > 20.0f) {
            if (furball.m_level_ends_if_killed) {
                // exit level
                pLevel_Manager->Finish_Level();
            }

            // reset scaling
            furball.Set_Scale_Affects_Rect(false);
        }
    }
}

void Furball::Update_Normal_Dying()
{
    m_variant->Update_Stomp_Death(*this);
}

void Furball::Set_Moving_State(MovingSpriteState new_state)
{
    if (new_state == m_state) {
        return;
    }

    if (new_state == STA_STAY) {
        Set_Animation(false);
    }
    else if (new_state == STA_WALK) {
        m_counter_running = 0.0f;

        Set_Image_Set("walk");
        if (m_color_type == COL_BLUE) {
            Set_Animation_Speed(1.142);
        }
        else {
            Set_Animation_Speed(1.0);
        }
    }
    else if (new_state == STA_RUN) {
        m_counter_hit = 0.0f;

        Set_Image_Set("walk");
        Set_Animation_Speed(1.142);
    }

    m_state = new_state;

    Update_Velocity_Max();
    // if in the first part of the turn around animation
    Update_Rotation_Hor();
}

void Furball::Update(void)
{
    Enemy::Update();

    if (!Can_Update_In_Range()) {
        return;
    }

    Update_Animation();

    if (m_state == STA_STAY) {
        m_counter_hit += pFramerate->m_speed_factor;

        // angry
        if (static_cast<int>(m_counter_hit) % 2 == 1) {
            // slowly fade to the color
            MovingSprite::Set_Color(Color(static_cast<uint8_t>(255), 250 - static_cast<uint8_t>(m_counter_hit * 1.5f), 250 - static_cast<uint8_t>(m_counter_hit * 4)));
        }
        // default
        else {
            MovingSprite::Set_Color(white);
        }

        // rotate slowly
        Set_Rotation_Z(-m_counter_hit * 0.125f);

        // slow down
        if (!Is_Float_Equal(m_velx, 0.0f)) {
            Add_Velocity_X(-m_velx * 0.25f);

            if (m_velx < 0.3f && m_velx > -0.3f) {
                m_velx = 0.0f;
            }
        }

        // finished hit animation
        if (m_counter_hit > 60.0f) {
            // run
            Set_Moving_State(STA_RUN);

            // jump a bit up
            m_vely = -5.0f;

            //pAudio->Play_Sound( "enemy/boss/furball/run.wav" );
        }
    }
    else if (m_state == STA_RUN) {
        m_counter_running += pFramerate->m_speed_factor;

        // rotate slowly back
        Set_Rotation_Z(-7.5f + m_counter_running * 0.0625f);

        // finished hit animation
        if (m_counter_running > 120.0f) {
            // walk
            Set_Moving_State(STA_WALK);
        }

        // running particles
        m_running_particle_counter += pFramerate->m_speed_factor * 1.5f;



        // create particles
        if (m_running_particle_counter >= 1.0f) {
            auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
            anim->Set_Emitter_Rect(m_col_rect.m_x, m_col_rect.m_y + m_col_rect.m_h - 2.0f, m_col_rect.m_w);
            anim->Set_Quota(static_cast<int>(m_running_particle_counter));
            anim->Set_Pos_Z(m_pos_z - m_pos_z_delta);
            anim->Set_Image(pVideo->Get_Surface("animation/particles/smoke_black.png"));
            anim->Set_Time_to_Live(0.6f);
            anim->Set_Scale(0.2f);

            float vel;

            if (m_velx > 0.0f) {
                vel = m_velx;
            }
            else {
                vel = -m_velx;
            }

            anim->Set_Speed(vel * 0.08f, 0.1f + vel * 0.1f);

            if (m_direction == DIR_RIGHT) {
                anim->Set_Direction_Range(180.0f, 90.0f);
            }
            else {
                anim->Set_Direction_Range(270.0f, 90.0f);
            }

            anim->Emit();
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(anim));

            m_running_particle_counter -= static_cast<int>(m_running_particle_counter);
        }
    }

    if (m_state != STA_STAY) {
        // if turn around image
        if (m_curr_img >= m_turn_start && m_curr_img <= m_turn_end) {
            m_anim_counter += pFramerate->m_elapsed_ticks;

            // back to normal animation
            if (m_anim_counter >= 200) {
                Set_Image_Set("walk");
                Update_Rotation_Hor();
            }
            // rotate the turn image
            else if (m_anim_counter >= 100) {
                Update_Rotation_Hor();
            }
        }
        else if (Get_Gravity_Direction() == DIR_DOWN) {
            Update_Velocity();
        }
        else {
            const auto gravity = Get_Gravity_Direction();
            float& tangent_velocity = gravity == DIR_UP ? m_velx : m_vely;
            const float tangent_sign = gravity == DIR_LEFT ? 1.0f : -1.0f;
            const float desired_velocity = (m_direction == DIR_LEFT ? -1.0f : 1.0f) * tangent_sign * m_velx_max;
            const float step = m_velx_gain * pFramerate->m_speed_factor;
            tangent_velocity += std::clamp(desired_velocity - tangent_velocity, -step, step);
            if (m_velx_max > 0.0f)
                Set_Animation_Speed(std::abs(tangent_velocity) / m_velx_max);
        }
    }
}

void Furball::Generate_Smoke(unsigned int amount /* = 1 */, float particle_scale /* = 0.4f */) const
{
    // animation
    auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
    anim->Set_Pos(m_pos_x + (m_col_rect.m_w * 0.5f), m_pos_y + (m_col_rect.m_h * 0.5f), true);
    anim->Set_Image(pVideo->Get_Surface("animation/particles/smoke_grey_big.png"));
    anim->Set_Quota(amount);
    anim->Set_Pos_Z(m_pos_z + m_pos_z_delta);
    anim->Set_Const_Rotation_Z(-6.0f, 12.0f);
    anim->Set_Time_to_Live(1.5f);
    anim->Set_Speed(0.4f, 0.9f);
    anim->Set_Scale(particle_scale, 0.2f);
    anim->Set_Color(black, Color(static_cast<uint8_t>(87), 60, 40, 0));
    anim->Emit();
    if (m_sprite_manager)
        m_sprite_manager->Add_Animation(std::move(anim));
}

void FurballVariant::Update_Speed(Furball& furball) const
{
    switch (furball.m_state) {
    case STA_STAY:
        furball.m_velx_max = 0.0f;
        furball.m_velx_gain = 0.0f;
        break;
    case STA_WALK:
        furball.m_velx_max = walk_speed;
        furball.m_velx_gain = walk_gain;
        break;
    case STA_RUN:
        furball.m_velx_max = run_speed;
        furball.m_velx_gain = run_gain;
        break;
    default: break;
    }
}

void FurballBossVariant::Update_Speed(Furball& furball) const
{
    FurballVariant::Update_Speed(furball);
    if (furball.m_state == STA_WALK) {
        furball.m_velx_max += furball.m_downgrade_count;
        furball.m_velx_gain += furball.m_downgrade_count * 0.15f;
    }
    else if (furball.m_state == STA_RUN) {
        furball.m_velx_max += furball.m_downgrade_count * 1.4f;
        furball.m_velx_gain += furball.m_downgrade_count * 0.25f;
    }
}

void Furball::Update_Velocity_Max(void)
{
    m_variant->Update_Speed(*this);
}

CollisionValidType Furball::Validate_Collision(Sprite* obj)
{
    // basic validation checking
    CollisionValidType basic_valid = Validate_Collision_Ghost(obj);

    // found valid collision
    if (basic_valid != COL_VTYPE_NOT_POSSIBLE) {
        return basic_valid;
    }

    if (obj->m_massive_type == MASS_MASSIVE) {
        switch (obj->m_type) {
        case TYPE_PLAYER: {
            if (Is_Boss()) {
                // player is invincible
                if (const auto* player = dynamic_cast<const LevelPlayer*>(obj);
                    player && player->m_invincible > 0.0f) {
                    return COL_VTYPE_NOT_VALID;
                }

                return COL_VTYPE_BLOCKING;
            }

            break;
        }
        case TYPE_STATIC_ENEMY: {
            if (Is_Boss()) {
                return COL_VTYPE_NOT_VALID;
            }

            break;
        }
        case TYPE_SPIKEBALL: {
            if (Is_Boss()) {
                return COL_VTYPE_NOT_VALID;
            }

            break;
        }
        case TYPE_BALL: {
            // ignore balls
            if (Is_Boss()) {
                return COL_VTYPE_NOT_VALID;
            }

            break;
        }
        case TYPE_FLYON: {
            return COL_VTYPE_NOT_VALID;
        }
        case TYPE_ROKKO: {
            return COL_VTYPE_NOT_VALID;
        }
        case TYPE_GEE: {
            return COL_VTYPE_NOT_VALID;
        }
        default: {
            break;
        }
        }

        return COL_VTYPE_BLOCKING;
    }
    else if (obj->m_massive_type == MASS_HALFMASSIVE) {
        // if moving downwards and the object is on bottom
        if (m_vely >= 0.0f && Is_On_Top(obj)) {
            return COL_VTYPE_BLOCKING;
        }
    }
    else if (obj->m_massive_type == MASS_PASSIVE) {
        switch (obj->m_type) {
        case TYPE_ENEMY_STOPPER: {
            return COL_VTYPE_BLOCKING;
        }
        default: {
            break;
        }
        }
    }

    return COL_VTYPE_NOT_VALID;
}

void Furball::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    // Ignore contacts without a player or collision direction.
    if (!player || collision->m_direction == DIR_UNDEFINED) {
        return;
    }

    if (collision->m_direction == DIR_TOP && player->m_state != STA_FLY) {
        if (Is_Boss()) {
            if (m_state == STA_STAY || m_state == STA_RUN) {
                pAudio->Play_Sound("enemy/boss/furball/hit_failed.wav");
            }
            else {
                pAudio->Play_Sound("enemy/boss/furball/hit.wav");
            }
        }
        else {
            pAudio->Play_Sound(m_kill_sound);
        }

        DownGrade();
        player->Action_Jump(true);

        if (m_dead) {
            gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y - 5.0f, "", static_cast<uint8_t>(255), true);
            player->Add_Kill_Multiplier();
        }
    }
    else {
        // Enemy::Handle_Collision already resolves lethal lemon contacts.
        // Ordinary invulnerability only prevents player damage.
        player->DownGrade_Player(player == pLevel_Player);

        if (collision->m_direction == DIR_RIGHT || collision->m_direction == DIR_LEFT) {
            Turn_Around(collision->m_direction);
        }
    }
}

void Furball::Handle_Collision_Enemy(ObjectCollision* collision)
{
    const auto local = To_Gravity_Local_Direction(collision->m_direction);
    if (local == DIR_RIGHT || local == DIR_LEFT) {
        Turn_Around(collision->m_direction);
    }

    Send_Collision(collision);
}

void Furball::Handle_Collision_Massive(ObjectCollision* collision)
{
    if (m_state == STA_OBJ_LINKED) {
        return;
    }

    Send_Collision(collision);

    // get colliding object
    Sprite* col_object = m_sprite_manager->Get_Pointer(collision->m_number);

    if (col_object->m_type == TYPE_BALL) {
        return;
    }
    else if (col_object->m_type == TYPE_CRATE && collision->m_direction == DIR_TOP) {
        // Ouch. Crate from above
        DownGrade(true);
        static_cast<MovingSprite*>(col_object)->Reset_On_Ground();
    }

    if (Get_Gravity_Direction() != DIR_DOWN) {
        const auto local = To_Gravity_Local_Direction(collision->m_direction);
        if (local == DIR_LEFT || local == DIR_RIGHT) {
            (Get_Gravity_Direction() == DIR_UP ? m_velx : m_vely) = 0.0f;
            Turn_Around(collision->m_direction);
        }
        else if (local == DIR_UP || local == DIR_DOWN) {
            (Get_Gravity_Direction() == DIR_UP ? m_vely : m_velx) = 0.0f;
        }
        return;
    }

    if (collision->m_direction == DIR_TOP) {
        if (m_vely < 0.0f) {
            m_vely = 0.0f;
        }
    }
    else if (collision->m_direction == DIR_BOTTOM) {
        if (m_vely > 0.0f) {
            m_vely = 0.0f;
        }
    }
    else if (collision->m_direction == DIR_RIGHT || collision->m_direction == DIR_LEFT) {
        Turn_Around(collision->m_direction);
    }
}

void Furball::Handle_Collision_Box(ObjectDirection cdirection, GLRect* r2, LevelPlayer* player)
{
    pAudio->Play_Sound(m_kill_sound);
    gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y - 5.0f, "", static_cast<uint8_t>(255), true );
    if (player)
        player->Add_Kill_Multiplier();
    DownGrade(true);
}

void Furball::Editor_Activate(void)
{
    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // direction
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_furball_direction"));
    combobox->addItem(new CEGUI::ListboxTextItem("left"));
    combobox->addItem(new CEGUI::ListboxTextItem("right"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Starting direction."), combobox);

    combobox->setText(Get_Direction_Name(m_start_direction));
    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Furball::Editor_Direction_Select, this));

    if (Is_Boss()) {
        // max downgrades
        CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_furball_max_downgrade_count"));
        pLevel_Editor->Add_Config_Widget(UTF8_("Downgrades"), UTF8_("Downgrades until death"), editbox);

        // editbox->setValidationString("^[+]?\\d*$");
        editbox->setText(int_to_string(m_max_downgrade_count));
        editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Furball::Editor_Max_Downgrade_Count_Text_Changed, this));

        // level ends if killed
        combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_furball_level_ends_if_killed"));
        combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Enabled")));
        combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Disabled")));
        pLevel_Editor->Add_Config_Widget(UTF8_("End Level"), UTF8_("End the level if it is killed."), combobox);

        if (m_level_ends_if_killed) {
            combobox->setText(UTF8_("Enabled"));
        }
        else {
            combobox->setText(UTF8_("Disabled"));
        }
        combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Furball::Editor_Level_Ends_If_Killed, this));
    }

    // init
    Editor_Init();
}

bool Furball::Editor_Level_Ends_If_Killed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    if (item->getText().compare(UTF8_("Enabled")) == 0) {
        m_level_ends_if_killed = true;
    }
    else {
        m_level_ends_if_killed = false;
    }

    return true;
}

bool Furball::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    Set_Direction(Get_Direction_Id(item->getText().c_str()));

    return true;
}

bool Furball::Editor_Max_Downgrade_Count_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Max_Downgrade_Count(string_to_int(str_text));

    return true;
}

std::string Furball::Create_Name(void) const
{
    std::string name = m_name; // dup
    name += " ";

    if (m_color_type == COL_BLACK) {
        name += _("Boss");
    }
    else {
        name += _(Get_Color_Name(m_color_type).c_str());
    }

    name += " ";
    name += _(Get_Direction_Name(m_start_direction).c_str());

    return name;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

const bool registered_furball = Register_Level_Object("enemy", "furball",
    [](XmlAttributes& attributes, int, SpriteManager* manager) -> std::vector<Sprite*> {
        return {Furball::Create_From_XML(attributes, manager)};
    });

} // namespace
} // namespace TSC
