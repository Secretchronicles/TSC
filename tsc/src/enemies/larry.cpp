/***************************************************************************
 * larry.cpp - Run or pay the price.
 *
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

#include "../objects/explosive.hpp"
#include "flyon.hpp"
#include "rokko.hpp"
#include "gee.hpp"
#include "spika.hpp"
#include "static.hpp"
#include "bosses/army_boss.hpp"
#include "../objects/enemystopper.hpp"
#include "../level/object_factory.hpp"
#include "larry.hpp"
#include "../video/renderer.hpp"
#include <cmath>
#include "../core/xml_attributes.hpp"
#include "../core/game_core.hpp"
#include "../gui/hud.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/i18n.hpp"
#include "../level/level_player.hpp"
#include "../level/level.hpp"
#include "../video/animation.hpp"
#include "../objects/box.hpp"
#include "../objects/crate.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "../scripting/events/downgrade_event.hpp"
#include "../user/savegame/save_level.hpp"

using namespace TSC;

Larry::Larry(SpriteManager* p_sprite_manager)
    : Enemy(p_sprite_manager)
{
    Init();
}

Larry::Larry(XmlAttributes& attributes, SpriteManager* p_sprite_manager)
    : Enemy(p_sprite_manager)
{
    Init();

    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
    Set_Direction(Get_Direction_Id(attributes.fetch("direction", Get_Direction_Name(m_start_direction))));
}

Larry::~Larry()
{
    //
}

void Larry::Init()
{
    m_type = TYPE_LARRY;
    m_name = "Larry";
    m_pos_z = 0.09f;
    m_gravity_max = 29.0f;

    m_kill_points = 250;
    m_fire_resistant = false;
    m_ice_resistance = 1.0f;
    m_can_be_hit_from_shell = true;
    m_explosion_counter = 0.0f;
    m_kill_sound = "ambient/thunder_1.ogg";

    Add_Image_Set("walk", "enemy/larry/grey/walk.imgset");
    Add_Image_Set("walk_turn", "enemy/larry/grey/walk_turn.imgset", 0, &m_walk_turn_start, &m_walk_turn_end);
    Add_Image_Set("run", "enemy/larry/grey/run.imgset");
    Add_Image_Set("run_turn", "enemy/larry/grey/run_turn.imgset", 0, &m_run_turn_start, &m_run_turn_end);
    Add_Image_Set("action", "enemy/larry/grey/action.imgset", 0, &m_action_start, &m_action_end);

    Set_Moving_State(STA_WALK);
    Set_Direction(DIR_RIGHT);
}

Larry* Larry::Create_Copy() const
{
    Larry* p_larry = new Larry(m_sprite_manager);
    p_larry->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    p_larry->Set_Direction(m_start_direction);
    return p_larry;
}

std::string Larry::Get_XML_Type_Name()
{
    return "larry";
}

xmlpp::Element* Larry::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Enemy::Save_To_XML_Node(p_element);

    Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));

    return p_node;
}

void Larry::Load_From_Savegame(SaveLevelObject* save)
{
    Enemy::Load_From_Savegame(save);
    if (m_dead || m_state != STA_RUN)
        return;

    // MovingSprite restores the state value without selecting its animation.
    m_state = STA_STAY;
    Set_Moving_State(STA_RUN);
    const auto fuse = save->exists("larry_fuse") ? save->Get_Value("larry_fuse") : save->Get_Value("boss_fuse");
    const float counter = string_to_float(fuse);
    m_explosion_counter = std::isfinite(counter) ? std::max(0.0f, counter) : 0.0f;

    const auto phase = save->Get_Value("larry_fuse_phase");
    m_show_explosion_warning = phase == "warning";
    if (phase == "arming" || m_show_explosion_warning)
        Set_Image_Set("action");
    else if (phase == "turning")
        Set_Image_Set("run_turn");

    const float limit = save->exists("larry_fuse_speed_limit")
        ? string_to_float(save->Get_Value("larry_fuse_speed_limit"))
        : (phase == "arming" || phase == "turning" ? 0.0f : 3.0f);
    m_velx_max = std::isfinite(limit) ? std::max(0.0f, limit) : 3.0f;
    if (save->exists("larry_fuse_anim_ms"))
        m_anim_counter = string_to_uint(save->Get_Value("larry_fuse_anim_ms"));
    Update_Rotation_Hor();
}

bool Larry::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    if (!Enemy::Save_To_Savegame_XML_Node(element))
        return false;
    if (m_dead || m_state != STA_RUN)
        return true;

    Add_Property(element, "larry_fuse", m_explosion_counter);
    Add_Property(element, "larry_fuse_speed_limit", m_velx_max);
    Add_Property(element, "larry_fuse_anim_ms", m_anim_counter);
    if (m_show_explosion_warning)
        Add_Property(element, "larry_fuse_phase", std::string("warning"));
    else if (m_curr_img >= m_action_start && m_curr_img <= m_action_end)
        Add_Property(element, "larry_fuse_phase", std::string("arming"));
    else if (m_curr_img >= m_run_turn_start && m_curr_img <= m_run_turn_end)
        Add_Property(element, "larry_fuse_phase", std::string("turning"));
    return true;
}

void Larry::DownGrade(bool force /* = false */)
{
    if (m_state == STA_RUN || force) {
        if (!force) { // no downgrade event on falling death
            Scripting::DowngradeEvent evt(2, 2);
            evt.Fire(*this);
        }

        Set_Dead(true);
        m_massive_type = MASS_PASSIVE;
        m_velx = 0.0f;
        m_vely = 0.0f;

        pAudio->Play_Sound(m_kill_sound);
        Explosion_Animation();
    }
    else if (m_state == STA_WALK) {
        Scripting::DowngradeEvent evt(1, 2);
        evt.Fire(*this);
        Fuse();
    }
}

void Larry::Update()
{
    Enemy::Update();
    if (!Can_Update_In_Range())
        return;

    Update_Animation();
    Update_Velocity();

    if (m_state == STA_RUN) {
        m_explosion_counter += pFramerate->m_speed_factor;

        constexpr float explosion_time = 200.0f;
        if (m_explosion_counter > explosion_time) {
            On_Fuse_Expired();
            return;
        }

        if (m_explosion_counter >= explosion_time - speedfactor_fps * 0.5f) {
            if (!m_show_explosion_warning || m_curr_img < m_action_start || m_curr_img > m_action_end)
                Set_Image_Set("action");
            m_show_explosion_warning = true;
            return;
        }
    }

    // If currently turning ’round
    if ((m_curr_img >= m_walk_turn_start && m_curr_img <= m_walk_turn_end) ||
        (m_curr_img >= m_run_turn_start && m_curr_img <= m_run_turn_end)) {
        m_anim_counter += pFramerate->m_elapsed_ticks;

        if ((m_state == STA_WALK && m_anim_counter >= 600) || /* normal walk */
                (m_state == STA_RUN && m_anim_counter >= 100)) { /* fusing */

            if (m_state == STA_WALK) {
                Set_Image_Set("walk");
                m_velx_max = 1.5f;
            } else if (m_state == STA_RUN) {
                Set_Image_Set("run");
                m_velx_max = 3.0f;
            }
            else {
                throw (TSCError("Invalid larry walking state!"));
            }

            Update_Rotation_Hor();
        }
    }
    else if (m_curr_img >= m_action_start && m_curr_img <= m_action_end) { // if currently activating
        m_anim_counter += pFramerate->m_elapsed_ticks;

        // back to normal animation
        if (m_anim_counter >= 600) {
            Set_Image_Set("run");
            m_velx_max = 3.0f;

            Update_Rotation_Hor();
        }
    }
}

void Larry::Draw(SurfaceRequest* request)
{
    Enemy::Draw(request);
    if (!m_valid_draw || request || editor_enabled || m_dead || m_state != STA_RUN)
        return;

    const float flicker = 0.5f + 0.5f * std::sin(m_explosion_counter * 1.8f);
    const Color glow(static_cast<uint8_t>(255), 181, 56, static_cast<uint8_t>(70 + flicker * 130));
    auto* spark = new CircleRequest();
    pVideo->Draw_Circle(m_pos_x + m_rect.m_w * 0.5f, m_pos_y + m_rect.m_h * 0.17f,
        2.0f + flicker * (m_show_explosion_warning ? 4.0f : 2.0f), m_pos_z + 0.000002f, &glow, spark);
    spark->m_no_camera = m_no_camera;
    pRenderer->Add(spark);
}

void Larry::Update_Normal_Dying()
{
    // Hide larry behind the explosion clouds
    if (m_dying_counter > 12.0f) {
        m_valid_draw = false;
    }
    // After a little more time, kill everything in range and completely
    // remove larry from the game.
    if (m_dying_counter > 24.0f) {
        Set_Active(false);
        Kill_Objects_in_Explosion_Range();
    }
}

void Larry::Set_Direction(const ObjectDirection dir, bool initial /* = true */)
{
    if (m_start_direction == dir)
        return;

    Enemy::Set_Direction(dir, initial);
    Update_Rotation_Hor(true);
}

CollisionValidType Larry::Validate_Collision(Sprite* p_sprite)
{
    CollisionValidType basic_valid = Validate_Collision_Ghost(p_sprite);
    if (basic_valid != COL_VTYPE_NOT_POSSIBLE)
        return basic_valid;

    if (p_sprite->m_massive_type == MASS_MASSIVE) {
        if (dynamic_cast<const Flyon*>(p_sprite) || dynamic_cast<const Rokko*>(p_sprite) ||
            dynamic_cast<const Gee*>(p_sprite) || dynamic_cast<const Spika*>(p_sprite) ||
            dynamic_cast<const StaticEnemy*>(p_sprite) || dynamic_cast<const ArmyBoss*>(p_sprite)) {
            return COL_VTYPE_NOT_VALID;
        }
        return COL_VTYPE_BLOCKING;
    }
    else if (p_sprite->m_massive_type == MASS_HALFMASSIVE) {
        if (m_vely >= 0.0f && Is_On_Top(p_sprite))
            return COL_VTYPE_BLOCKING;
    }
    else if (p_sprite->m_massive_type == MASS_PASSIVE && dynamic_cast<const EnemyStopper*>(p_sprite)) {
        return COL_VTYPE_BLOCKING;
    }

    return COL_VTYPE_NOT_VALID;
}

void Larry::Handle_Collision_Massive(ObjectCollision* p_collision)
{
    Enemy::Handle_Collision_Massive(p_collision);

    //Send_Collision(p_collision);

    // get colliding object
    Sprite* p_collidor = m_sprite_manager->Get_Pointer(p_collision->m_number);

    if (const auto* p_ball = dynamic_cast<const Ball*>(p_collidor)) {
        // Immediately explode if hit by a fireball
        if (p_ball->m_ball_type == FIREBALL_DEFAULT)
            DownGrade(true);
    }
    else if (auto* crate = dynamic_cast<Crate*>(p_collidor); crate && p_collision->m_direction == DIR_TOP) {
        // Immediately explode if a crate falls onto it
        DownGrade(true);
        crate->Reset_On_Ground();
    }

    if (p_collision->m_direction == DIR_RIGHT || p_collision->m_direction == DIR_LEFT)
        Turn_Around(p_collision->m_direction);
}

void Larry::Handle_Collision_Player(ObjectCollision* p_collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(p_collision->m_obj);
    if (!player || p_collision->m_direction == DIR_UNDEFINED)
        return;
    if (player->m_invincible) {
        DownGrade(true);
        return;
    }

    if (p_collision->m_direction == DIR_TOP) {
        if (m_state == STA_WALK) { //Only add points for the first jump that lights the fuse
            gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y - 5.0f, "", static_cast<uint8_t>(255), true);
            player->Add_Kill_Multiplier();
        }
        DownGrade();
        player->Action_Jump(true);
    }
    else
        player->DownGrade_Player();

    if (p_collision->m_direction == DIR_LEFT || p_collision->m_direction == DIR_RIGHT)
        Turn_Around();
}

void Larry::Handle_Collision_Enemy(ObjectCollision* p_collision)
{
    if (p_collision->m_direction == DIR_LEFT || p_collision->m_direction == DIR_RIGHT)
        Turn_Around();
}

void Larry::Handle_Ball_Hit(const Ball& ball, const ObjectCollision* p_collision)
{
    if (ball.m_ball_type != FIREBALL_DEFAULT)
        return;

    // Do NOT set larry to inactive here! This must be done in Update_Normal_Dying()
    // in order to ensure he disappears in the smoke of the explosion and not beforehand.
    Ball_Destroy_Animation(ball);
    DownGrade(true);
    gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y - 5.0f, "", static_cast<uint8_t>(255), true);
    if (auto* player = ball.Get_Player_Origin())
        player->Add_Kill_Multiplier();
}

void Larry::Turn_Around(ObjectDirection col_dir /* = DIR_UNDEFINED */)
{
    Enemy::Turn_Around(col_dir);

    if (m_state == STA_WALK)
        Set_Image_Set("walk_turn");
    else
        Set_Image_Set("run_turn");

    // Stop walking while turning (reset to normal in Update())
    m_velx = 0.0f;
    m_velx_max = 0.0f;
    Update_Rotation_Hor();
}

void Larry::Set_Moving_State(MovingSpriteState new_state)
{
    if (new_state == m_state)
        return;

    m_state = new_state;
    m_show_explosion_warning = false;

    if (m_state == STA_WALK) {
        Set_Image_Set("walk", true);

        m_velx_gain = 0.3f;
        m_velx_max = 1.5f;
    }
    else if (m_state == STA_RUN) {
        Set_Image_Set("run");
    }

    Reset_Animation();
    Update_Rotation_Hor(); // In case of change in turning animation
}

void Larry::Fuse()
{
    Set_Moving_State(STA_RUN);

    // Stop walking for a moment (reset to normal in Update())
    Set_Image_Set("action");
    m_velx = 0.0f;
    m_velx_max = 0.0f;
    Update_Rotation_Hor();
}

void Larry::Kill_Objects_in_Explosion_Range()
{
    Explosive::Apply_Blast(*this, 200.0f);
}

void Larry::On_Fuse_Expired()
{
    DownGrade(true);
}

void Larry::Explosion_Animation()
{
    auto emit_smoke = [&](const char* image, unsigned int quota, float z_offset,
                          float speed, float lifetime, float scale) {
        auto emitter = std::make_unique<ParticleEmitter>(m_sprite_manager);
        emitter->Set_Emitter_Rect(m_col_rect);
        emitter->Set_Quota(quota);
        emitter->Set_Pos_Z(Sprite::m_pos_z_front_passive_start + z_offset);
        emitter->Set_Image(pVideo->Get_Surface(image));
        emitter->Set_Time_to_Live(lifetime, 0.3f);
        emitter->Set_Scale(scale);
        emitter->Set_Speed(speed, 2.0f);
        emitter->Emit();
        if (m_sprite_manager)
            m_sprite_manager->Add_Animation(std::move(emitter));
    };

    emit_smoke("animation/particles/smoke.png", 12, 0.01f, 9.0f, 0.9f, 1.5f);
    emit_smoke("animation/particles/smoke_grey_big.png", 6, 0.01f, 6.0f, 1.3f, 1.5f);
    emit_smoke("animation/particles/cloud.png", 4, 0.02f, 3.0f, 1.7f, 1.0f);

    const std::string variant = (m_type == TYPE_DOOM_LARRY || m_type == TYPE_MEGA_LARRY) ? "red" : "grey";
    const bool mirrored = Is_Mirrored_Horizontally();
    const float angles[] = {225.0f, 315.0f, 135.0f, 45.0f};
    for (unsigned int piece = 0; piece < 4; ++piece) {
        const unsigned int position = mirrored ? piece ^ 1U : piece;
        auto shard = std::make_unique<ParticleEmitter>(m_sprite_manager);
        shard->Set_Emitter_Rect(m_pos_x + (position % 2 + 0.5f) * m_rect.m_w * 0.5f,
            m_pos_y + m_rect.m_h * (position < 2 ? 0.46f : 0.82f), 0.0f, 0.0f);
        shard->Set_Quota(1);
        shard->Set_Image(pVideo->Get_Surface("enemy/larry/" + variant + "/burst_" + int_to_string(piece) + ".png"));
        shard->Set_Pos_Z(Sprite::m_pos_z_front_passive_start + 0.025f);
        shard->Set_Direction_Range(angles[position]);
        shard->Set_Speed(7.0f, 0.0f);
        shard->Set_Vertical_Gravity(1.0f);
        shard->Set_Mirrored_Horizontally(mirrored, true);
        shard->Set_Const_Rotation_Z(position % 2 == 0 ? -7.0f : 7.0f);
        shard->Set_Time_to_Live(0.7f);
        shard->Set_Fading_Alpha(true);
        shard->Emit();
        if (m_sprite_manager)
            m_sprite_manager->Add_Animation(std::move(shard));
    }
}

void Larry::Editor_Activate()
{
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // direction
    CEGUI::Combobox* p_combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_larry_direction"));

    p_combobox->addItem(new CEGUI::ListboxTextItem("left"));
    p_combobox->addItem(new CEGUI::ListboxTextItem("right"));
    p_combobox->setText(Get_Direction_Name(m_start_direction));
    p_combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Larry::On_Editor_Direction_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Starting direction."), p_combobox);

    Editor_Init();
}

bool Larry::On_Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& args = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* p_item = static_cast<CEGUI::Combobox*>(args.window)->getSelectedItem();

    Set_Direction(Get_Direction_Id(p_item->getText().c_str()));

    return true;
}

namespace TSC {
namespace {

const bool registered_larry = Register_Level_Object<Larry>("enemy", "larry");

} // namespace
} // namespace TSC
