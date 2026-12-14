/***************************************************************************
 * army_boss.cpp  -  army boss enemy class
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

#include "../../level/object_factory.hpp"
#include "../../enemies/bosses/army_boss.hpp"
#include "../../core/game_core.hpp"
#include "../../objects/box.hpp"
#include "../../objects/bonusbox.hpp"
#include "../../objects/ball.hpp"
#include "../../objects/enemystopper.hpp"
#include "../army.hpp"
#include "../flyon.hpp"
#include "../gee.hpp"
#include "../rokko.hpp"
#include "../spikeball.hpp"
#include "../static.hpp"
#include "../../objects/spinbox.hpp"
#include "../../video/animation.hpp"
#include "../../level/level_player.hpp"
#include "../../level/level.hpp"
#include "../../gui/hud.hpp"
#include "../../video/gl_surface.hpp"
#include "../../core/sprite_manager.hpp"
#include "../../core/i18n.hpp"
#include "../../core/xml_attributes.hpp"
#include "../../core/global_basic.hpp"
#include "../../core/sprite_manager.hpp"
#include "../../level/level.hpp"
#include "../../level/level_settings.hpp"
#include "../../core/editor/editor.hpp"
#include "../../level/level_editor.hpp"
#include "../../scripting/events/downgrade_event.hpp"
#include "../../user/savegame/save_level.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** ArmyBoss *** *** *** *** *** *** *** *** *** *** *** */

ArmyBoss::ArmyBoss(SpriteManager* sprite_manager)
    : Enemy(sprite_manager)
{
    ArmyBoss::Init();
}

ArmyBoss::ArmyBoss(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : Enemy(sprite_manager)
{
    ArmyBoss::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    // direction
    Set_Direction(Get_Direction_Id(attributes.fetch("direction", Get_Direction_Name(m_start_direction))), true);

    // color
    Set_Color(static_cast<DefaultColor>(Get_Color_Id(attributes.fetch("color", Get_Color_Name(m_color_type)))));

    // max hits
    Set_Max_Hits(attributes.fetch<int>("max_hit_count", m_max_hits));

    // max downgrade count
    Set_Max_Downgrade_Counts(attributes.fetch<int>("max_downgrade_count", m_max_downgrade_count));

    // shell time
    Set_Shell_Time(attributes.fetch<float>("shell_time", m_shell_time));

    // level ends if killed
    Set_Level_Ends_If_Killed(attributes.fetch<bool>("level_ends_if_killed", m_level_ends_if_killed));
}


ArmyBoss::~ArmyBoss(void)
{
    //
}

void ArmyBoss::Init(void)
{
    m_type = TYPE_ARMY_BOSS;
    m_name = _("Army Boss");
    m_pos_z = 0.092f;
    m_gravity_max = 19.0f;

    m_player_counter = 0.0f;
    m_fire_resistant = true;
    m_ice_resistance = 1.0f;
    m_kill_sound = "stomp_4.ogg";

    m_hits = 0;
    m_downgrade_count = 0;

    m_max_hits = 3;
    m_max_downgrade_count = 3;
    m_shell_time = 2.5f;

    m_run_time_counter = 0.0f;
    m_level_ends_if_killed = true;
    m_can_be_hit_from_shell = false;

    m_color_type = COL_DEFAULT;
    Set_Color(COL_RED); // Load images before calling set moving state

    m_boss_state = ARMYBOSS_DEAD;
    Set_Boss_Moving_State(ARMYBOSS_WALK);

    Set_Direction(DIR_RIGHT, true);
}

ArmyBoss* ArmyBoss::Create_Copy() const
{
    ArmyBoss* boss = new ArmyBoss(m_sprite_manager);
    boss->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    boss->Set_Direction(m_start_direction, true);
    boss->Set_Color(m_color_type);
    boss->Set_Max_Hits(m_max_hits);
    boss->Set_Max_Downgrade_Counts(m_max_downgrade_count);
    boss->Set_Shell_Time(m_shell_time);
    boss->Set_Level_Ends_If_Killed(m_level_ends_if_killed);
    return boss;
}

std::string ArmyBoss::Get_XML_Type_Name()
{
    return "armyboss";
}

xmlpp::Element* ArmyBoss::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Enemy::Save_To_XML_Node(p_element);

    Add_Property(p_node, "color", Get_Color_Name(m_color_type));
    Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));
    Add_Property(p_node, "max_hit_count", m_max_hits);
    Add_Property(p_node, "max_downgrade_count", m_max_downgrade_count);
    Add_Property(p_node, "shell_time", float_to_roundtrip_string(m_shell_time));
    Add_Property(p_node, "level_ends_if_killed", m_level_ends_if_killed);

    return p_node;
}

void ArmyBoss::Load_From_Savegame(SaveLevelObject* save_object)
{
    // Restore script-adjustable limits before applying the saved hit counters.
    Set_Max_Hits(save_object->Read_Int("army_boss_max_hits").value_or(m_max_hits));
    Set_Max_Downgrade_Counts(save_object->Read_Int("army_boss_max_downgrades").value_or(m_max_downgrade_count));
    Set_Shell_Time(save_object->Read_Float("army_boss_shell_time").value_or(m_shell_time));
    const auto ends_level = save_object->Read_Int("army_boss_ends_level");
    if (ends_level && (*ends_level == 0 || *ends_level == 1))
        Set_Level_Ends_If_Killed(*ends_level == 1);

    const int state = save_object->Read_Int("army_boss_state").value_or(-1);
    const bool has_phase = state >= ARMYBOSS_WALK && state <= ARMYBOSS_STAND_ANGRY;
    if (has_phase) {
        m_hits = std::clamp(save_object->Read_Int("army_boss_hits").value_or(0), 0, std::max(0, m_max_hits - 1));
        m_downgrade_count = std::clamp(save_object->Read_Int("army_boss_downgrades").value_or(0),
                                       0, std::max(0, m_max_downgrade_count - 1));
        // Select the phase's image before restoring position and velocity.
        Set_Boss_Moving_State(static_cast<ArmyBossState>(state));
        Update_Velocity_Max();
    }

    Enemy::Load_From_Savegame(save_object);
    m_shell_attack = ShellAttack::Rolling;
    m_shell_player.reset();

    if (m_dead) {
        if (m_active && m_scale_x > 0.1f) {
            Set_Image_Set("dead");
            Set_Scale_Affects_Rect(true);
        }
        else {
            MovingSprite::Set_Image(nullptr, false, false);
        }
        return;
    }
    if (!has_phase)
        return;

    const auto timer = [save_object](const char* key) {
        return std::max(0.0f, save_object->Read_Float(key).value_or(0.0f));
    };
    m_counter = timer("army_boss_phase_elapsed");
    m_run_time_counter = timer("army_boss_shell_elapsed");
    m_player_counter = timer("army_boss_kick_cooldown");
    Update_Rotation_Hor();

    if (m_boss_state == ARMYBOSS_SHELL_RUN) {
        m_shell_player = LevelPlayer::Load_Projectile_Owner(*save_object, "shell_kicker");
        const int attack = save_object->Read_Int("army_boss_shell_attack").value_or(0);
        if (attack >= static_cast<int>(ShellAttack::Rolling) && attack <= static_cast<int>(ShellAttack::Diving))
            m_shell_attack = static_cast<ShellAttack>(attack);
        if (m_shell_attack == ShellAttack::Diving)
            Set_Rotation_Z(save_object->Read_Float("army_boss_shell_rotation").value_or(0.0f));
    }
}

bool ArmyBoss::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    Enemy::Save_To_Savegame_XML_Node(element);
    Add_Property(element, "army_boss_max_hits", m_max_hits);
    Add_Property(element, "army_boss_max_downgrades", m_max_downgrade_count);
    SaveLevelObject::Write_Float(element, "army_boss_shell_time", m_shell_time);
    Add_Property(element, "army_boss_ends_level", static_cast<int>(m_level_ends_if_killed));
    if (!m_dead) {
        Add_Property(element, "army_boss_state", static_cast<int>(m_boss_state));
        Add_Property(element, "army_boss_hits", m_hits);
        Add_Property(element, "army_boss_downgrades", m_downgrade_count);
        SaveLevelObject::Write_Float(element, "army_boss_phase_elapsed", m_counter);
        if (m_boss_state == ARMYBOSS_SHELL_RUN) {
            LevelPlayer::Save_Projectile_Owner(element, "shell_kicker", m_sprite_manager, m_shell_player);
            SaveLevelObject::Write_Float(element, "army_boss_shell_elapsed", m_run_time_counter);
            SaveLevelObject::Write_Float(element, "army_boss_kick_cooldown", m_player_counter);
            Add_Property(element, "army_boss_shell_attack", static_cast<int>(m_shell_attack));
            if (m_shell_attack == ShellAttack::Diving)
                SaveLevelObject::Write_Float(element, "army_boss_shell_rotation", m_rotation);
        }
    }
    return true;
}

void ArmyBoss::Set_Max_Hits(int nmax_hits)
{
    m_max_hits = nmax_hits;

    if (m_max_hits < 0) {
        m_max_hits = 0;
    }
}

void ArmyBoss::Set_Max_Downgrade_Counts(int nmax_downgrade_counts)
{
    m_max_downgrade_count = nmax_downgrade_counts;

    if (m_max_downgrade_count < 0) {
        m_max_downgrade_count = 0;
    }
}

void ArmyBoss::Set_Shell_Time(float nmax_downgrade_time)
{
    m_shell_time = nmax_downgrade_time;

    if (m_shell_time < 0.0f) {
        m_shell_time = 0.0f;
    }
}

void ArmyBoss::Set_Direction(const ObjectDirection dir, bool new_start_direction /* = false */)
{
    if (dir != DIR_RIGHT && dir != DIR_LEFT) {
        cerr << "Warning : Unknown Army Boss direction set " << Get_Direction_Name(dir) << endl;
        return;
    }

    Enemy::Set_Direction(dir, new_start_direction);
    Update_Rotation_Hor(new_start_direction);
}

void ArmyBoss::Set_Color(DefaultColor col)
{
    // already set
    if (m_color_type == col) {
        return;
    }

    m_color_type = col;

    Update_Velocity_Max();

    Clear_Images();

    if (m_color_type == COL_RED) {
        // Keep the installed asset paths used by older levels and scripts.
        Add_Image_Set("still", "enemy/bosses/turtle/still.imgset");
        Add_Image_Set("walk", "enemy/bosses/turtle/walk.imgset", 0, &m_walk_start);
        Add_Image_Set("turn", "enemy/bosses/turtle/turn.imgset", 0, &m_turn_start, &m_turn_end);
        Add_Image_Set("dead", "enemy/bosses/turtle/dead.imgset");
        Add_Image_Set("shell_stand", "enemy/bosses/turtle/shell_stand.imgset", 0, &m_shell_stand_start);
        Add_Image_Set("shell_run", "enemy/bosses/turtle/shell_run.imgset");
        Add_Image_Set("shell_active", "enemy/bosses/turtle/shell_active.imgset");

        m_kill_points = 750;
    }
    // unknown color
    else {
        cerr << "Error : Unknown Army Boss color : " << m_color_type << endl;
    }

    Set_Image_Set("still", true);
}

void ArmyBoss::Set_Level_Ends_If_Killed(bool level_ends_if_killed)
{
    m_level_ends_if_killed = level_ends_if_killed;
}

void ArmyBoss::Turn_Around(ObjectDirection col_dir /* = DIR_UNDEFINED */)
{
    Enemy::Turn_Around(col_dir);

    if (m_boss_state == ARMYBOSS_WALK) {
        m_velx *= 0.5f;
        // hack : disable turn image
        // Set_Image_Set("turn");
    }

    Update_Rotation_Hor();
}

void ArmyBoss::DownGrade(bool force /* = false */)
{
    if (!force) {
        // normal walking
        if (m_boss_state == ARMYBOSS_WALK) {
            m_hits++;

            // state change
            if (m_hits >= m_max_hits) {
                m_counter = 0.0f;

                m_hits = 0;
                m_downgrade_count++;

                Scripting::DowngradeEvent evt(m_downgrade_count, m_max_downgrade_count);
                evt.Fire(*this);

                // die
                if (m_downgrade_count == m_max_downgrade_count) {
                    Set_Dead(true);
                }
                // downgrade
                else {
                    Set_Boss_Moving_State(ARMYBOSS_STAND_ANGRY);
                    m_velx *= 0.5f;
                }
            }
        }
        // staying
        else if (m_boss_state == ARMYBOSS_SHELL_STAND) {
            Set_Boss_Moving_State(ARMYBOSS_SHELL_RUN);
        }
    }
    // falling death
    else {
        // die
        Set_Dead(true);

        if (m_boss_state == ARMYBOSS_WALK) {
            if(m_walk_start >= 0 && m_shell_stand_start >= 0)
                Move(0.0f, m_images[m_walk_start].m_image->m_h - m_images[m_shell_stand_start].m_image->m_h, true);
        }
    }

    if (m_dead) {
        if (m_level_ends_if_killed) {
            // fade out music
            pAudio->Fadeout_Music(500);
            // play finish music
            pAudio->Play_Music("game/courseclear_A.ogg", false, false);
        }

        // set shell image
        Set_Image_Set("dead");

        m_massive_type = MASS_PASSIVE;
        m_counter = 0.0f;
        m_velx = 0.0f;
        m_vely = 0.0f;

        // set scaling for death animation
        Set_Scale_Affects_Rect(true);
    }
}

void ArmyBoss::Update_Normal_Dying()
{
    if (m_scale_x > 0.1f) {
        float speed_x = pFramerate->m_speed_factor * 10.0f;

        if (m_direction == DIR_LEFT) {
            speed_x *= -1;
        }

        Add_Rotation_Z(speed_x);
        Add_Scale(-pFramerate->m_speed_factor * 0.025f);

        // star animation
        if (m_dying_counter >= 1.0f) {
            Generate_Stars(static_cast<unsigned int>(m_dying_counter), 0.1f);
            m_dying_counter -= static_cast<int>(m_dying_counter);
        }

        // finished scale out animation
        if (m_scale_x <= 0.1f) {
            // sound
            pAudio->Play_Sound("enemy/army/shell/hit.ogg");

            // star explosion animation
            Generate_Stars(30);

            // set empty image
            MovingSprite::Set_Image(NULL, false, false);
            // reset counter
            m_dying_counter = 0.0f;
        }
    }
    // after scale animation
    else {
        // wait some time
        if (m_dying_counter > 20.0f) {
            Set_Active(false);
            m_boss_state = ARMYBOSS_DEAD;

            if (m_level_ends_if_killed) {
                // exit level
                pLevel_Manager->Finish_Level();
            }

            // reset scaling
            Set_Scale_Affects_Rect(false);
        }
    }
}

void ArmyBoss::Update_Instant_Dying()
{
    Update_Normal_Dying();
}

void ArmyBoss::Set_Boss_Moving_State(ArmyBossState new_state)
{
    if (new_state == m_boss_state) {
        return;
    }

    m_shell_attack = ShellAttack::Rolling;
    m_shell_player.reset();
    Set_Rotation_Z(0.0f);

    if (new_state == ARMYBOSS_WALK) {
        m_state = STA_WALK;
        m_camera_range = 1500;

        float speed = 1.0 + (m_hits + (m_downgrade_count * m_max_hits)) / 15.0;
        if(speed > 15.0) {
            speed = 15.0;
        }
        Set_Animation_Speed(speed);
        Set_Image_Set("walk");
    }
    else if (new_state == ARMYBOSS_STAND_ANGRY) {
        m_state = STA_STAY;

        Set_Animation(false);
    }
    else if (new_state == ARMYBOSS_SHELL_STAND) {
        m_state = STA_STAY;
        m_camera_range = 2000;

        Set_Image_Set("shell_stand");
    }
    else if (new_state == ARMYBOSS_SHELL_RUN) {
        m_counter = 0.0f;
        m_run_time_counter = 0.0f;
        m_state = STA_RUN;
        m_camera_range = 5000;

        float speed = 3.0 + (m_hits + (m_downgrade_count * m_max_hits)) / 8.0;
        if(speed > 15) {
            speed = 15;
        }
        Set_Animation_Speed(speed);
        Set_Image_Set("shell_run");
    }

    m_boss_state = new_state;

    Update_Velocity_Max();
    // if in the first part of the turn around animation
    Update_Rotation_Hor();
}

void ArmyBoss::Update(void)
{
    Enemy::Update();

    if (m_dead || m_freeze_counter > 0.0f || !Can_Update_In_Range()) {
        return;
    }

    Update_Animation();


    // walking
    if (m_boss_state == ARMYBOSS_WALK) {
        m_anim_counter += pFramerate->m_elapsed_ticks;

        // if turn around image
        if (m_curr_img >= m_turn_start && m_curr_img <= m_turn_end) {
            // set normal image back
            if (m_anim_counter >= 200) {
                Set_Image_Set("walk");
                Update_Rotation_Hor();
            }
            // rotate the turn image
            else if (m_anim_counter >= 100) {
                Update_Rotation_Hor();
            }
        }
        else {
            Update_Velocity();
        }
    }
    // standing shell
    else if (m_boss_state == ARMYBOSS_SHELL_STAND) {
        m_counter += pFramerate->m_speed_factor;

        // stop waiting
        if (m_counter > 160.0f) {
            // animation
            if (m_counter < 192.0f) {
                if (static_cast<int>(m_counter) % 5 == 1) {
                    Set_Image_Set("shell_active"); // active
                }
                else {
                    Set_Image_Set("shell_stand"); // front
                }
            }
            // activate
            else {
                m_counter = 0.0f;
                Stand_Up();
            }
        }

        // slow down
        if (!Is_Float_Equal(m_velx, 0.0f)) {
            Add_Velocity_X(-m_velx * 0.2f);

            if (m_velx < 0.3f && m_velx > -0.3f) {
                m_velx = 0.0f;
            }
        }
    }
    // moving shell
    else if (m_boss_state == ARMYBOSS_SHELL_RUN) {
        m_run_time_counter += pFramerate->m_speed_factor;
        // time = seconds since start
        float time = m_run_time_counter / speedfactor_fps;

        if (m_shell_attack == ShellAttack::Diving && m_ground_object) {
            m_shell_attack = ShellAttack::Rolling;
            Set_Rotation_Z(0.0f);
        }

        // At the top of the jump, choose the dive direction once.
        if (m_shell_attack == ShellAttack::Rising && m_vely >= 0.0f) {
            const float unlimited = std::numeric_limits<float>::infinity();
            const auto target = Player_Target(unlimited, unlimited, TargetAnchor::Center,
                                              0.0f, DIR_UNDEFINED, TargetVisibility::Ignore);
            if (target)
                Set_Direction(target->m_x < 0.0f ? DIR_LEFT : DIR_RIGHT);
            const float speed = target ? std::clamp(std::abs(target->m_x) / 8.0f, 4.0f, m_velx_max) : 4.0f;
            m_velx = m_direction == DIR_LEFT ? -speed : speed;
            m_vely = 8.0f;
            m_shell_attack = ShellAttack::Diving;
        }

        if (m_shell_attack == ShellAttack::Rolling && time > m_shell_time) {
            Stand_Up();
        }
        else {
            if (m_shell_attack == ShellAttack::Rolling)
                Update_Velocity();

            if (m_player_counter > 0.0f) {
                m_player_counter -= pFramerate->m_speed_factor;

                if (m_player_counter <= 0.0f) {
                    // Keep the kick cooldown until the shell clears the scene's players.
                    if (Has_Player_In_Region(m_col_rect, true)) {
                        m_player_counter = 5.0f;
                    }
                    else {
                        m_player_counter = 0.0f;
                    }
                }
            }
        }
    }
    else if (m_boss_state == ARMYBOSS_STAND_ANGRY) {
        m_counter += pFramerate->m_speed_factor;

        // angry
        if (static_cast<int>(m_counter) % 2 == 1) {
            // slowly fade to the color
            MovingSprite::Set_Color(Color(static_cast<uint8_t>(255), 250 - static_cast<uint8_t>(m_counter * 1.5f), 250 - static_cast<uint8_t>(m_counter * 4)));
        }
        // default
        else {
            MovingSprite::Set_Color(white);
        }

        // randomize direction
        if ((static_cast<int>(m_counter) / 10) % 2 == 1) {
            if (m_direction == DIR_RIGHT) {
                Set_Direction(DIR_LEFT);
            }
        }
        else {
            if (m_direction == DIR_LEFT) {
                Set_Direction(DIR_RIGHT);
            }
        }

        // slow down
        if (!Is_Float_Equal(m_velx, 0.0f)) {
            Add_Velocity_X(-m_velx * 0.2f);

            if (m_velx < 0.2f && m_velx > -0.2f) {
                m_velx = 0.0f;
            }
        }

        // finished animation
        if (m_counter > 60.0f) {
            m_counter = 0.0f;
            // shell attack sound
            pAudio->Play_Sound("enemy/boss/turtle/shell_attack.ogg");

            Set_Boss_Moving_State(ARMYBOSS_SHELL_RUN);
            if(m_walk_start >= 0 && m_shell_stand_start >= 0)
                Col_Move(0.0f, m_images[m_walk_start].m_image->m_col_h - m_images[m_shell_stand_start].m_image->m_col_h, true, true);

            // Rise vertically before committing to a diagonal attack.
            Reset_On_Ground();
            m_velx = 0.0f;
            m_vely = -15.0f;
            m_shell_attack = ShellAttack::Rising;

            // throw more fireballs with each downgrade
            Throw_Fireballs(6 + (m_downgrade_count * 2));
        }
    }
}

void ArmyBoss::Collide_Move()
{
    const float previous_x = m_pos_x;
    Enemy::Collide_Move();
    if (m_shell_attack == ShellAttack::Diving && !m_dead) {
        // Use the distance actually travelled, so the shell does not spin against a wall.
        Add_Rotation_Z((m_pos_x - previous_x) * 2.0f);
    }
}

void ArmyBoss::Stand_Up(void)
{
    if (m_boss_state != ARMYBOSS_SHELL_STAND && m_boss_state != ARMYBOSS_SHELL_RUN) {
        return;
    }

    // get space needed to stand up
    float move_y = m_image->m_col_h - ((m_walk_start >= 0) ? m_images[m_walk_start].m_image->m_col_h : 0);

    ObjectCollisionType* col_list = Collision_Check_Relative(0.0f, move_y, 0.0f, 0.0f, COLLIDE_ONLY_BLOCKING);

    // failed to stand up because something is blocking
    if (!col_list->empty()) {
        delete col_list;
        return;
    }

    delete col_list;

    pAudio->Play_Sound("enemy/boss/turtle/power_up.ogg");
    Col_Move(0.0f, move_y, true, true);
    Set_Boss_Moving_State(ARMYBOSS_WALK);
}

bool ArmyBoss::Hit_Enemy(Enemy* enemy) const
{
    // invalid
    if (!enemy) {
        return false;
    }

    // don't collide with already dead enemies
    if (enemy->m_dead) {
        return false;
    }

    // hit enemy
    pAudio->Play_Sound(enemy->m_kill_sound);
    const float x = m_pos_x + m_image->m_w / 3;
    const float y = m_pos_y - 5.0f;
    if (const auto* player = LevelPlayer::Find_Projectile_Player(m_sprite_manager, m_shell_player))
        gp_hud->Add_Combo_Points(*player, enemy->m_kill_points, x, y, white);
    else
        gp_hud->Add_Points(enemy->m_kill_points, x, y);
    enemy->DownGrade(true);
    if (auto* player = LevelPlayer::Find_Projectile_Player(m_sprite_manager, m_shell_player))
        player->Add_Kill_Multiplier();

    return true;
}

void ArmyBoss::Throw_Fireballs(unsigned int amount /* = 6 */)
{
    // start angle
    float ball_angle = -180.0f;
    // move 180 degrees
    float step_size = 180.0f / amount;

    for (unsigned int i = 0; i < amount; i++) {
        // add step size to angle
        ball_angle += step_size;

        Ball* ball = new Ball(m_sprite_manager);
        ball->Set_Pos(m_pos_x + m_col_rect.m_w / 2, m_pos_y + m_col_rect.m_h / 2, true);
        ball->Set_Origin(m_sprite_array, m_type);
        ball->Set_Ball_Type(FIREBALL_EXPLOSION);
        ball->Set_Velocity_From_Angle(ball_angle, 15);
        if (ball->m_velx > 0.0f) {
            ball->m_direction = DIR_RIGHT;
        }
        else {
            ball->m_direction = DIR_LEFT;
        }

        ball->Col_Move(ball->m_velx * 2.0f, ball->m_vely * 2.0f, true);
        m_sprite_manager->Add(ball);
    }

    auto anim = std::make_unique<AnimationFireball>(m_sprite_manager, m_pos_x + (m_col_rect.m_w / 2), m_pos_y + (m_col_rect.m_h / 3), 10);
    anim->Set_Fading_Speed(0.15f);
    anim->Set_Pos_Z(m_pos_z + m_pos_z_delta);
    if (m_sprite_manager)
        m_sprite_manager->Add_Animation(std::move(anim));
}

void ArmyBoss::Generate_Stars(unsigned int amount /* = 1 */, float particle_scale /* = 0.4f */) const
{
    // animation
    auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
    anim->Set_Pos(m_pos_x + (m_col_rect.m_w * 0.5f), m_pos_y + (m_col_rect.m_h * 0.5f));
    anim->Set_Image(pVideo->Get_Surface("animation/particles/star.png"));
    anim->Set_Quota(amount);
    anim->Set_Pos_Z(m_pos_z + m_pos_z_delta);
    anim->Set_Const_Rotation_Z(-6.0f, 12.0f);
    anim->Set_Time_to_Live(1.0f);
    anim->Set_Speed(1.0f, 4.0f);
    anim->Set_Scale(particle_scale, 0.3f);
    anim->Set_Color(orange, Color(static_cast<uint8_t>(6), 60, 20, 0));
    anim->Set_Blending(BLEND_ADD);
    anim->Emit();
    if (m_sprite_manager)
        m_sprite_manager->Add_Animation(std::move(anim));
}

void ArmyBoss::Update_Velocity_Max(void)
{
    if (m_color_type == COL_RED) {
        if (m_boss_state == ARMYBOSS_WALK) {
            const int speed_up = m_hits + (m_downgrade_count * m_max_hits);
            m_velx_max = 3.6f + (speed_up * 1.8f);
            m_velx_gain = 0.5f + (speed_up * 0.15f);
        }
        else if (m_boss_state == ARMYBOSS_SHELL_STAND) {
            m_velx_max = 0.0f;
            m_velx_gain = 0.0f;
        }
        else if (m_boss_state == ARMYBOSS_SHELL_RUN) {
            m_velx_max = 14.0f + (m_downgrade_count * 3.0f);
            m_velx_gain = 0.8f + (m_downgrade_count * 0.18f);
        }
        else if (m_boss_state == ARMYBOSS_STAND_ANGRY) {
            m_velx_max = 0.0f;
            m_velx_gain = 0.0f;
        }
    }
}

CollisionValidType ArmyBoss::Validate_Collision(Sprite* obj)
{
    // basic validation checking
    CollisionValidType basic_valid = Validate_Collision_Ghost(obj);

    // found valid collision
    if (basic_valid != COL_VTYPE_NOT_POSSIBLE) {
        return basic_valid;
    }

    if (obj->m_massive_type == MASS_MASSIVE) {
        if (const auto* player = dynamic_cast<const LevelPlayer*>(obj)) {
            // Ignore invincible players according to the player being tested.
            if (player->m_invincible) {
                return COL_VTYPE_NOT_VALID;
            }
            // Ignore contact while the kicked shell clears the player.
            if (m_boss_state == ARMYBOSS_SHELL_RUN && m_player_counter > 0.0f) {
                return COL_VTYPE_NOT_VALID;
            }
            return COL_VTYPE_BLOCKING;
        }

        const bool in_shell = m_boss_state == ARMYBOSS_SHELL_STAND || m_boss_state == ARMYBOSS_SHELL_RUN;
        if (dynamic_cast<Flyon*>(obj)) {
            if (m_boss_state == ARMYBOSS_WALK) {
                return COL_VTYPE_NOT_VALID;
            }
            if (in_shell) {
                return COL_VTYPE_INTERNAL;
            }
        }
        if (dynamic_cast<Gee*>(obj) || dynamic_cast<Spikeball*>(obj)) {
            return in_shell ? COL_VTYPE_INTERNAL : COL_VTYPE_NOT_VALID;
        }
        if (dynamic_cast<Rokko*>(obj) || dynamic_cast<StaticEnemy*>(obj) || dynamic_cast<Ball*>(obj)) {
            return COL_VTYPE_NOT_VALID;
        }

        if (obj->m_sprite_array == ARRAY_ENEMY) {
            // if moving shell don't collide with enemies
            if (m_boss_state == ARMYBOSS_SHELL_RUN) {
                return COL_VTYPE_INTERNAL;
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
    else if (obj->m_massive_type == MASS_PASSIVE && dynamic_cast<EnemyStopper*>(obj)) {
        return m_boss_state == ARMYBOSS_WALK ? COL_VTYPE_BLOCKING : COL_VTYPE_NOT_VALID;
    }

    return COL_VTYPE_NOT_VALID;
}

void ArmyBoss::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (!player || collision->m_direction == DIR_UNDEFINED || (m_boss_state == ARMYBOSS_SHELL_RUN && m_player_counter > 0.0f) || m_state == STA_OBJ_LINKED) {
        return;
    }

    if (collision->m_direction == DIR_TOP && player->m_state != STA_FLY) {
        if (m_boss_state == ARMYBOSS_WALK) {
            gp_hud->Add_Points(250, player->m_pos_x, player->m_pos_y);

            if (m_hits + 1 == m_max_hits) {
                pAudio->Play_Sound("enemy/boss/turtle/big_hit.ogg");
            }
            else {
                pAudio->Play_Sound("enemy/boss/turtle/hit.ogg");
            }
        }
        else if (m_boss_state == ARMYBOSS_SHELL_STAND) {
            gp_hud->Add_Points(100, player->m_pos_x, player->m_pos_y);
            pAudio->Play_Sound("enemy/army/shell/hit.ogg");
        }
        else if (m_boss_state == ARMYBOSS_SHELL_RUN) {
            gp_hud->Add_Points(50, player->m_pos_x, player->m_pos_y);
            pAudio->Play_Sound("enemy/army/shell/hit.ogg");
        }

        // animation
        auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
        anim->Set_Pos(m_pos_x + (m_col_rect.m_w / 2), m_pos_y + (m_col_rect.m_h / 2));
        Generate_Hit_Animation(anim.get());

        anim->Set_Speed(4, 0.8f);
        anim->Set_Scale(0.9f);
        anim->Emit();
        if (m_sprite_manager)
            m_sprite_manager->Add_Animation(std::move(anim));

        DownGrade();

        // if now running
        if (m_boss_state == ARMYBOSS_SHELL_RUN) {
            m_shell_player = player->m_projectile_owner;
            // if player is on the left side
            if ((player->m_col_rect.m_w / 2) + player->m_pos_x < (m_col_rect.m_w / 2) + m_pos_x) {
                Set_Direction(DIR_RIGHT);
                m_velx = m_velx_max;
            }
            // right side
            else {
                Set_Direction(DIR_LEFT);
                m_velx = -m_velx_max;
            }
        }

        player->Action_Jump(true);
    }
    else {
        if (m_boss_state == ARMYBOSS_WALK) {
            player->DownGrade_Player();
            Turn_Around(collision->m_direction);
        }
        else if (m_boss_state == ARMYBOSS_SHELL_STAND) {
            pAudio->Play_Sound("enemy/army/shell/hit.ogg");
            DownGrade();
            m_shell_player = player->m_projectile_owner;

            auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
            anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
            anim->Set_Quota(4);
            anim->Set_Pos_Z(m_pos_z + 0.0001f);
            anim->Set_Time_to_Live(0.3f);
            anim->Set_Speed(4, 0.5f);
            anim->Set_Scale(0.8f);
            anim->Set_Fading_Size(true);
            anim->Set_Color(Color(static_cast<uint8_t>(254), 200, 100));

            if (collision->m_direction == DIR_RIGHT) {
                anim->Set_Pos(m_pos_x + m_col_pos.m_x + m_col_rect.m_w, m_pos_y + (m_col_rect.m_h / 2));
                anim->Set_Direction_Range(90.0f, 180.0f);
                Set_Direction(DIR_LEFT);
            }
            else if (collision->m_direction == DIR_LEFT) {
                anim->Set_Pos(m_pos_x, m_pos_y + (m_col_rect.m_h / 2));
                anim->Set_Direction_Range(270.0f, 180.0f);
                Set_Direction(DIR_RIGHT);
            }
            else {
                anim->Set_Pos(m_pos_x + (m_col_rect.m_w / 2), m_pos_y + m_col_pos.m_y + m_col_rect.m_h);
                anim->Set_Direction_Range(180.0f, 180.0f);

                // if player is on the left side
                if ((player->m_col_rect.m_w / 2) + player->m_pos_x < (m_col_rect.m_w / 2) + m_pos_x) {
                    Set_Direction(DIR_RIGHT);
                    m_velx = m_velx_max;
                }
                // right side
                else {
                    Set_Direction(DIR_LEFT);
                    m_velx = -m_velx_max;
                }

                // small upwards kick
                if (collision->m_direction == DIR_BOTTOM) {
                    m_vely = -5.0f + (player->m_vely * 0.3f);
                }
            }

            anim->Emit();
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(anim));
            m_player_counter = speedfactor_fps * 0.13f;
        }
        else if (m_boss_state == ARMYBOSS_SHELL_RUN) {
            // bottom kicks upwards
            if (collision->m_direction == DIR_BOTTOM) {
                m_shell_player = player->m_projectile_owner;
                // small upwards kick
                m_vely = -5.0f + (player->m_vely * 0.3f);
            }
            // other directions downgrade
            else {
                player->DownGrade_Player();

                if (collision->m_direction == DIR_RIGHT || collision->m_direction == DIR_LEFT) {
                    Turn_Around(collision->m_direction);
                }
            }
        }
    }
}

void ArmyBoss::Handle_Collision_Enemy(ObjectCollision* collision)
{
    auto* enemy = dynamic_cast<Enemy*>(collision->m_obj);
    if (!enemy)
        return;

    if (m_boss_state == ARMYBOSS_SHELL_STAND) {
        // if able to collide
        if (m_vely < -5.0f) {
            Hit_Enemy(enemy);
        }
    }
    else if (m_boss_state == ARMYBOSS_SHELL_RUN) {
        Hit_Enemy(enemy);
    }
    else if (m_boss_state == ARMYBOSS_WALK) {
        // armadillo shell
        if (dynamic_cast<Army*>(enemy) && enemy->m_state == STA_RUN) {
            Hit_Enemy(enemy);
        }
        else {
            if (collision->m_direction == DIR_RIGHT || collision->m_direction == DIR_LEFT) {
                Turn_Around(collision->m_direction);
            }

            Send_Collision(collision);
        }
    }
}

void ArmyBoss::Handle_Collision_Massive(ObjectCollision* collision)
{
    if (m_boss_state == ARMYBOSS_WALK) {
        Send_Collision(collision);
    }
    else if (m_boss_state == ARMYBOSS_SHELL_RUN) {
        if (collision->m_direction == DIR_RIGHT || collision->m_direction == DIR_LEFT) {
            Sprite* col_object = m_sprite_manager->Get_Pointer(collision->m_number);

            // animation
            std::unique_ptr<ParticleEmitter> anim;
            if (collision->m_direction == DIR_RIGHT) {
                anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
                anim->Set_Pos(col_object->m_pos_x + col_object->m_col_pos.m_x + 4, m_pos_y + (m_col_rect.m_h / 1.35f), true);
                anim->Set_Direction_Range(140.0f, 100.0f);
            }
            else {
                anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
                anim->Set_Pos(col_object->m_pos_x + col_object->m_col_pos.m_x + col_object->m_col_rect.m_w - 4, m_pos_y + (m_col_rect.m_h / 1.35f), true);
                anim->Set_Direction_Range(320.0f, 100.0f);
            }

            anim->Set_Image(pVideo->Get_Surface("animation/particles/smoke.png"));
            anim->Set_Quota(5);
            anim->Set_Pos_Z(col_object->m_pos_z - 0.0001f, 0.0002f);
            anim->Set_Time_to_Live(0.3f);
            anim->Set_Speed(1.0f, 1.0f);
            anim->Set_Scale(0.5f, 0.4f);
            anim->Emit();
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(anim));
        }

        // active object collision
        if (collision->m_array == ARRAY_ACTIVE) {
            Send_Collision(collision);
        }
    }
    else if (m_boss_state == ARMYBOSS_SHELL_STAND) {
        // if able to collide
        if (m_vely < -5.0f) {
            // active object box collision
            if (collision->m_array == ARRAY_ACTIVE) {
                // get colliding object
                Sprite* col_object = m_sprite_manager->Get_Pointer(collision->m_number);

                // Only usable bonus and spin boxes react to a stationary shell.
                BaseBox* box = dynamic_cast<BonusBox*>(col_object);
                if (!box) {
                    box = dynamic_cast<SpinBox*>(col_object);
                }
                if (box && box->m_useable_count != 0) {
                    gp_hud->Add_Points(50, m_pos_x + m_image->m_w / 3, m_pos_y - 5.0f);
                    Send_Collision(collision);
                    DownGrade(true);
                }
            }
        }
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

void ArmyBoss::Editor_Activate(void)
{
    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // direction
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_army_boss_direction"));

    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("left"), DIR_LEFT));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("right"), DIR_RIGHT));

    combobox->setText(UTF8_(Get_Direction_Name(m_start_direction).c_str()));
    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&ArmyBoss::Editor_Direction_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Starting direction."), combobox);

    // max hits
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_army_boss_max_hits"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Hits"), UTF8_("Hits until a downgrade"), editbox);

    // editbox->setValidationString("^[+]?\\d*$");
    editbox->setText(int_to_string(m_max_hits));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ArmyBoss::Editor_Max_Hits_Text_Changed, this));

    // max downgrades
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_army_boss_max_downgrade_count"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Downgrades"), UTF8_("Downgrades until death"), editbox);

    // editbox->setValidationString("^[+]?\\d*$");
    editbox->setText(int_to_string(m_max_downgrade_count));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ArmyBoss::Editor_Max_Downgrade_Counts_Text_Changed, this));

    // max shell time
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_army_boss_max_shell_time"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Shell Time"), UTF8_("Time running as shell to rise again"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_roundtrip_string(m_shell_time));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&ArmyBoss::Editor_Shell_Time_Text_Changed, this));

    // level ends if killed
    combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_army_boss_level_ends_if_killed"));

    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Enabled")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Disabled")));

    if (m_level_ends_if_killed) {
        combobox->setText(UTF8_("Enabled"));
    }
    else {
        combobox->setText(UTF8_("Disabled"));
    }
    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&ArmyBoss::Editor_Level_Ends_If_Killed, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("End Level"), UTF8_("End the level if it is killed."), combobox);

    // init
    Editor_Init();
}

bool ArmyBoss::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    Set_Direction(static_cast<ObjectDirection>(item->getID()), true);

    return true;
}

bool ArmyBoss::Editor_Max_Hits_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Max_Hits(string_to_int(str_text));

    return true;
}

bool ArmyBoss::Editor_Max_Downgrade_Counts_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Max_Downgrade_Counts(string_to_int(str_text));

    return true;
}

bool ArmyBoss::Editor_Shell_Time_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Shell_Time(string_to_float(str_text));

    return true;
}

bool ArmyBoss::Editor_Level_Ends_If_Killed(const CEGUI::EventArgs& event)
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

std::string ArmyBoss::Create_Name(void) const
{
    std::string name = m_name; // dup
    name += " " + Get_Direction_Name(m_start_direction);
    return name;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

int ArmyBoss::Get_Downgrade_Count()
{
    return m_downgrade_count;
}

int ArmyBoss::Get_Max_Downgrade_Count()
{
    return m_max_downgrade_count;
}

float ArmyBoss::Get_Shell_Time()
{
    return m_shell_time;
}

bool ArmyBoss::Get_Level_Ends_If_Killed()
{
    return m_level_ends_if_killed;
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_army_boss = Register_Level_Object<ArmyBoss>("enemy", "armyboss");
// Older levels use the original XML type name.
const bool registered_legacy_boss = Register_Level_Object<ArmyBoss>("enemy", "turtleboss");

} // namespace
} // namespace TSC
