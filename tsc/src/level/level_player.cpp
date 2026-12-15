/***************************************************************************
 * level_player.cpp  -  level player class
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

#include "../gui/network_window.hpp"
#include "collection_records.hpp"
#include "../core/math/random.hpp"
#include "../core/global_basic.hpp"
#include "../level/level_player.hpp"
#include "../core/main.hpp"
#include "../video/animation.hpp"
#include "../core/game_core.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../user/preferences.hpp"
#include "../user/savegame/save_level.hpp"
#include "../input/replay.hpp"
#include "../input/joystick.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/framerate.hpp"
#include "../audio/audio.hpp"
#include "../enemies/army.hpp"
#include "../enemies/beetle_barrage.hpp"
#include "../enemies/bosses/army_boss.hpp"
#include "../enemies/eato.hpp"
#include "../enemies/flyon.hpp"
#include "../enemies/furball.hpp"
#include "../enemies/gee.hpp"
#include "../enemies/rokko.hpp"
#include "../enemies/spika.hpp"
#include "../enemies/static.hpp"
#include "../enemies/thromp.hpp"
#include "../objects/jewel.hpp"
#include "../objects/powerups/cookie.hpp"
#include "../objects/powerups/fireplant.hpp"
#include "../objects/powerups/powerup.hpp"
#include "../objects/rescue_item.hpp"
#include "../objects/text_box.hpp"
#include "../enemies/wraith.hpp"
#include "../enemies/snappy.hpp"
#include "../overworld/overworld.hpp"
#include "../level/level.hpp"
#include "../gui/menu.hpp"
#include "../objects/level_exit.hpp"
#include "../objects/box.hpp"
#include "../objects/crate.hpp"
#include "../objects/quicksand.hpp"
#include "../objects/water.hpp"
#include "../objects/npc.hpp"
#include "../input/keyboard.hpp"
#include "../core/math/utilities.hpp"
#include "../core/i18n.hpp"
#include "../video/gl_surface.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../video/renderer.hpp"
#include "../scripting/events/jump_event.hpp"
#include "../scripting/events/shoot_event.hpp"
#include "../scripting/events/downgrade_event.hpp"
#include "../scripting/events/die_event.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "../gui/hud.hpp"
#include "../gui/game_console.hpp"

namespace TSC {

// Milliseconds to enable power jump when ducking
const int power_jump_delta = 1000;
static constexpr float scuba_air_multiplier = 3.0f;
static constexpr float player_terminal_velocity = 25.0f;

const float LevelPlayer::m_default_pos_x = 200.0f;
const float LevelPlayer::m_default_pos_y = -300.0f;

/* *** *** *** *** *** *** *** *** LevelPlayer *** *** *** *** *** *** *** *** *** */

LevelPlayer::LevelPlayer(SpriteManager* sprite_manager, std::string tag)
    : MovingSprite(sprite_manager, std::move(tag))
{
    m_sprite_array = ARRAY_PLAYER;
    m_blowable = true;
    m_massive_type = MASS_MASSIVE;
    m_state = STA_FALL;

    m_alex_type = ALEX_SMALL;
    m_alex_type_temp_power = ALEX_DEAD;
    m_name = "Alex";

    m_pos_z = Sprite::m_pos_z_player;
    m_gravity_max = player_terminal_velocity;
    m_images.reserve(20);
    m_ducked_counter = 0;
    m_ducked_animation_counter = 0.0f;
    m_parachute = false;
    m_throwing_counter = 0.0f;

    // invincible data
    m_invincible = 0.0f;
    m_invincible_lemon = 0.0f;
    m_invincible_mod = 0.0f;
    m_invincibility_particle_counter = 0.0f;

    m_walk_count = 0.0f;
    m_running_particle_counter = 0.0f;

    m_omega_mode = false;
    m_veto_die = false;

    m_walk_time = 0.0f;
    m_ghost_time = 0.0f;
    m_ghost_time_mod = 0.0f;

    m_kill_multiplier = 1.0f;
    m_last_kill_counter = 0.0f;

    // jump data
    m_up_key_time = 0.0f;
    m_force_jump = false;
    m_next_jump_sound = true;
    m_next_jump_power = 17.0f;
    m_next_jump_accel = 4.0f;
    m_jump_power = 0.0f;
    m_jump_accel_up = 4.5f;
    m_jump_vel_deaccel = 0.06f;

    // no movement timer
    m_no_velx_counter = 0.0f;

    m_shoot_counter = 0.0f;
    m_active_object = NULL;
    m_duck_direction = DIR_UNDEFINED;

    m_is_warping = false;

    Set_Pos(m_default_pos_x, m_default_pos_y, true);
}

LevelPlayer::~LevelPlayer(void) = default;

LevelPlayer* LevelPlayer::Create_Copy() const
{
    // not copyable
    return NULL;
}

void LevelPlayer::Init(void)
{
    Load_Images();
    // default direction : right
    Set_Direction(DIR_RIGHT, true);
    // default uid 0
    m_uid = 0;
}

void LevelPlayer::Hold(void)
{
    if (!m_ground_object || (m_state != STA_WALK && m_state != STA_RUN)) {
        return;
    }

    Set_Moving_State(STA_STAY);
}

void LevelPlayer::Set_Direction(const ObjectDirection dir, bool new_start_direction /* = false */)
{
    // set start image
    if (new_start_direction) {
        MovingSprite::Set_Image(pVideo->Get_Surface("alex/small/stand_" + Get_Direction_Name(dir) + ".png"), true);

        // set back current image
        m_curr_img = -1;
        Set_Image_Num(Get_Image() + m_direction);
    }

    MovingSprite::Set_Direction(dir, new_start_direction);
}

bool LevelPlayer::Set_On_Ground(Sprite* obj, bool set_on_top /* = true */)
{
    const bool hard_landing = !m_ground_object && m_vely >= 12.0f;
    bool valid = MovingSprite::Set_On_Ground(obj, set_on_top);

    // if valid ground
    if (valid) {
        if (hard_landing)
            Rumble_Controller(16000, 8000, 70);
        // if moving
        if (m_velx) {
            if (m_state != STA_STAY && m_state != STA_RUN) {
                Set_Moving_State(STA_WALK);
            }
        }
        // not moving
        else {
            Set_Moving_State(STA_STAY);
        }

        // if massive ground and ducking key is pressed
        if (m_ground_object->m_massive_type == MASS_MASSIVE && Is_Control_Held(INP_DOWN)) {
            Start_Ducking();
        }
    }

    return valid;
}

void LevelPlayer::DownGrade(bool force /* = false */)
{
    DownGrade_Player(true, force);
}

void LevelPlayer::DownGrade_Player(bool delayed, bool force, bool ignore_invincible, bool out_of_air)
{
    if (m_omega_mode)
        return;
    if (m_invincible && !ignore_invincible)
        return;

    // already dead
    if (m_alex_type == ALEX_DEAD) {
        return;
    }

    // The global downgrade action applies only to the primary player.
    if (delayed && this == pLevel_Player) {
        Game_Action = GA_DOWNGRADE_PLAYER;
        if (out_of_air)
            Game_Action_Data_Middle.add("downgrade_out_of_air", "1");
        if (force) {
            Game_Action_Data_Middle.add("downgrade_force", "1");
            if (ignore_invincible) {
                Game_Action_Data_Middle.add("downgrade_ignore_invincible", "1");
            }
        }

        return;
    }

    if (!force && m_scuba_gear) {
        Rumble_Controller(34000, 22000, 135);
        m_scuba_gear = false;
        m_water_submerged /= scuba_air_multiplier;
        m_quicksand_submerged /= scuba_air_multiplier;
        m_invincible = speedfactor_fps * 2.5f;
        m_invincible_mod = 0.0f;
        pAudio->Play_Sound("player/powerdown.ogg", RID_ALEX_POWERDOWN);
        Scripting::DowngradeEvent evt(1, 2);
        evt.Fire(*this);
        return;
    }

    // if not weakest state or not forced
    if (m_alex_type != ALEX_SMALL && !force) {
        Rumble_Controller(34000, 22000, 135);
        pAudio->Play_Sound("player/powerdown.ogg", RID_ALEX_POWERDOWN);

        // power down
        Set_Type(ALEX_SMALL);

        m_invincible = speedfactor_fps * 2.5f;
        m_invincible_mod = 0.0f;

        Request_Rescue_Item();

        // Issue the Downgrade event
        Scripting::DowngradeEvent evt(1, 2); // downgrades = 1, max. downgrades = 2
        evt.Fire(*this);

        return;
    }
    else {
        /* Fire the Die event, and allow the level scripter to temporarily
         * veto the player's death. To prevent unexpected effects, clear the
         * veto flag before and after the event so that it can only be set
         * inside the event handler. */
        m_veto_die = false;
        Scripting::DieEvent evt;
        evt.Fire(*this);

        if (m_veto_die) {
            m_veto_die = false;
            return;
        }
    }

    Rumble_Controller(46000, 28000, 200);
    m_scuba_gear = false;
    Set_Type(ALEX_DEAD, false, false);
    if (this != pLevel_Player) {
        // A scene-managed actor can die without ending the primary player's run.
        Ball_Clear();
        Release_Item(false, true);
        Set_Image_Num(ALEX_IMG_DEAD);
        Set_Massive_Type(MASS_PASSIVE);
        Set_Active(false);
        return;
    }

    gp_hud->Reset_Elapsed_Time();
    // The score is NOT reset here. Losing a life costs the life and the level's
    // elapsed time; the points are what the whole playthrough has earned so far
    // and they carry across lives, as they do in the games this one is shaped
    // like. Resetting them here meant a single death threw away everything
    // scored since the game began. The score does still go back to zero when a
    // playthrough ends and a new one starts - Hud::Reset(), reached through
    // LevelPlayer::Reset_Save() on the reset_save game action - which is the
    // place that means "start again".
    Ball_Clear();
    gp_hud->Add_Lives(-1);
    pAudio->Halt_Music();

    // lost a live
    if (gp_hud->Get_Lives() >= 0) {
        pAudio->Play_Sound(utf8_to_path("player/dead.ogg"), RID_ALEX_DEATH);
    }
    // game over
    else {
        pAudio->Play_Sound(pResource_Manager->Get_Game_Music("game/lost_1.ogg"), RID_ALEX_DEATH);
    }

    // Use the breath-holding pose throughout the sink, facing the last direction of travel.
    GLSurface* sinking_pose = nullptr;
    if (out_of_air)
        sinking_pose = pVideo->Get_Surface(m_direction == DIR_LEFT ? "alex/small/out_of_air_left.png"
                                                                  : "alex/small/out_of_air_right.png", false);

    // dying animation
    if (sinking_pose)
        Set_Image(sinking_pose);
    else
        Set_Image_Num(ALEX_IMG_DEAD + 1);

    // draw
    Draw_Game();
    // render
    pVideo->Render();

    // wait
    sf::sleep(sf::milliseconds(out_of_air ? 180 : 500));
    pFramerate->Reset();

    if (!sinking_pose)
        Set_Image_Num(ALEX_IMG_DEAD);

    const auto death_view = out_of_air ? pActive_Camera->Get_View_Rect() : pActive_Camera->Get_Rect();
    float i;

    // An airless Alex sinks directly instead of doing the usual upward bounce.
    for (i = 0.0f; !out_of_air && i < 7.0f; i += pFramerate->m_speed_factor) {
        while (std::optional<sf::Event> opt_event = pVideo->PollEvent()) {
            const sf::Event& input_event = *opt_event;
            if (const auto* keyPressed = input_event.getIf<sf::Event::KeyPressed>()) {
                if (keyPressed->code == sf::Keyboard::Key::Escape) {
                    goto animation_end;
                }
                else if (keyPressed->code == pPreferences->m_key_screenshot) {
                    pVideo->Save_Screenshot();
                }
            }
            else if (const auto* joyButtonPressed = input_event.getIf<sf::Event::JoystickButtonPressed>()) {
                if (joyButtonPressed->button == pPreferences->m_joy_button_exit) {
                    goto animation_end;
                }
            }
        }

        // move up
        Move(0.0f, -13.0f);
        // draw
        Draw_Game();
        // render
        pVideo->Render();
        pFramerate->Update();
    }

    // Very small delay after the upward bounce.
    if (!out_of_air)
        sf::sleep(sf::milliseconds(300));

    pFramerate->Reset();
    m_walk_count = 0.0f;

    for (; m_col_rect.m_y < death_view.m_y + death_view.m_h;) {
        while (std::optional<sf::Event> opt_event = pVideo->PollEvent()) {
            const sf::Event& input_event = *opt_event;
            if (const auto* keyPressed = input_event.getIf<sf::Event::KeyPressed>()) {
                if (keyPressed->code == sf::Keyboard::Key::Escape) {
                    goto animation_end;
                }
                else if (keyPressed->code == pPreferences->m_key_screenshot) {
                    pVideo->Save_Screenshot();
                }
            }
            else if (const auto* joyButtonPressed = input_event.getIf<sf::Event::JoystickButtonPressed>()) {
                if (joyButtonPressed->button == pPreferences->m_joy_button_exit) {
                    goto animation_end;
                }
            }
        }

        m_walk_count += pFramerate->m_speed_factor * 0.75f;

        if (m_walk_count > 4.0f) {
            m_walk_count = 0.0f;
        }

        // Sink slowly with a small rocking motion after running out of air.
        Move(0.0f, out_of_air ? 7.0f : 14.0f);
        if (out_of_air)
            Set_Rotation_Z(std::sin(m_walk_count * 1.5707963f) * 12.0f);

        if (!sinking_pose)
            Set_Image_Num(m_walk_count > 2.0f ? ALEX_IMG_DEAD : ALEX_IMG_DEAD + 1);

        // draw
        Draw_Game();
        // render
        pVideo->Render();
        pFramerate->Update();
    }

animation_end:

    if (out_of_air)
        Set_Rotation_Z(0.0f);

    // game over
    if (gp_hud->Get_Lives() < 0) {
        GLSurface* game_over = pVideo->Get_Surface("game/game_over.png");
        Sprite* sprite = new Sprite(m_sprite_manager);
        sprite->Set_Image(game_over);
        sprite->Set_Pos((game_res_w * 0.5f) - (game_over->m_w * 0.5f), (game_res_h * 0.5f) - (game_over->m_h * 0.5f));
        sprite->m_pos_z = 0.8f;
        sprite->Set_Spawned(true);
        sprite->Set_Ignore_Camera(true);
        m_sprite_manager->Add(sprite);

        ParticleEmitter* anim = new ParticleEmitter(m_sprite_manager);
        anim->Set_Emitter_Rect(sprite->m_rect.m_x + pActive_Camera->m_x, sprite->m_rect.m_y + pActive_Camera->m_y, sprite->m_rect.m_w, sprite->m_rect.m_h);
        anim->Set_Emitter_Time_to_Live(24.0f);
        anim->Set_Emitter_Iteration_Interval(0.1f);
        anim->Set_Quota(1);
        anim->Set_Pos_Z(0.79f);
        anim->Set_Image(pVideo->Get_Surface("animation/particles/axis.png"));
        anim->Set_Time_to_Live(10.0f);
        anim->Set_Fading_Alpha(true);
        anim->Set_Speed(2.0f, 0.5f);
        anim->Set_Scale(0.9f);
        anim->Set_Color(Color(static_cast<uint8_t>(250), 140, 90), Color(static_cast<uint8_t>(5), 100, 0, 0));
        anim->Set_Const_Rotation_Z(-2.0f, 4.0f);

        for (i = 10.0f; i > 0.0f; i -= 0.011f * pFramerate->m_speed_factor) {
            while (std::optional<sf::Event> opt_event = pVideo->PollEvent()) {
                const sf::Event& input_event = *opt_event;
                if (const auto* keyPressed = input_event.getIf<sf::Event::KeyPressed>()) {
                    if (keyPressed->code == pPreferences->m_key_screenshot) {
                        pVideo->Save_Screenshot();
                    }
                }
            }

            // TODO: Why is the below not simply handled as events in the above event loop?

            // Escape stops
            if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Escape) || sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Enter) || sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Space) || sf::Keyboard::isKeyPressed(pPreferences->m_key_action)) {
                break;
            }

            // if joystick enabled and exit pressed
            if (pPreferences->m_joy_enabled && sf::Joystick::isButtonPressed(pJoystick->m_current_joystick, pPreferences->m_joy_button_exit)) {
                break;
            }

            // update animation
            anim->Update();

            // draw
            Draw_Game();
            anim->Draw();

            pVideo->Render();
            pFramerate->Update();
        }

        delete anim;
        pAudio->Stop_Sounds();
    }

    // clear
    Clear_Input_Events();
    pFramerate->Reset();

    // game over
    if (gp_hud->Get_Lives() < 0) {
        Game_Action = GA_ENTER_MENU;
        // reset saved data
        Game_Action_Data_Middle.add("reset_save", "1");
        Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_MAIN));
    }
    // custom level
    else if (Game_Mode_Type == MODE_TYPE_LEVEL_CUSTOM) {
        Game_Action = GA_ENTER_MENU;
        Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_START));
        Game_Action_Data_Middle.add("menu_start_current_level", path_to_utf8(pActive_Level->Get_Filename()));
        // reset saved data
        Game_Action_Data_Middle.add("reset_save", "1");
    }
    // back to overworld
    else {
        Set_Type(ALEX_SMALL, false, false);
        Game_Action = GA_ENTER_WORLD;
    }

    // fade out
    Game_Action_Data_Start.add("music_fadeout", "1500");
    Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_BLACK));
    Game_Action_Data_Start.add("screen_fadeout_speed", "3");
    // delay unload level
    Game_Action_Data_Middle.add("unload_levels", "1");
    Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_BLACK));
}

void LevelPlayer::Move_Player(float velocity, float vel_wrongway)
{
    if (m_direction == DIR_LEFT) {
        velocity *= -1;
        vel_wrongway *= -1;
    }

    // get collision list
    ObjectCollisionType* col_list = Collision_Check_Relative(velocity, 0.0f, 0.0f, 0.0f, COLLIDE_ONLY_BLOCKING);
    // if collision with a blocking object
    bool is_col = false;

    // check collisions
    for (ObjectCollisionList::iterator itr = col_list->objects.begin(); itr != col_list->objects.end(); ++itr) {
        ObjectCollision* col_obj = (*itr);

        // massive object is blocking
        if (col_obj->m_obj->m_massive_type == MASS_MASSIVE) {
            is_col = true;
            break;
        }
    }

    delete col_list;

    // don't move if colliding
    if (is_col) {
        if (Is_Float_Equal(m_velx, 0.0f)) {
            Set_Moving_State(STA_STAY);
        }
        // slow down
        else {
            m_velx -= (m_velx * 0.1f) * pFramerate->m_speed_factor;

            if (m_velx > -0.1f && m_velx < 0.1f) {
                m_velx = 0.0f;
            }
        }

        return;
    }

    // move right
    if (m_direction == DIR_RIGHT) {
        if (m_velx > 0.0f) {
            Add_Velocity_X_Max(velocity, 10.0f * Get_Vel_Modifier());
        }
        else {
            // small smoke clouds under foots
            if (m_velx < 0.0f) {
                Generate_Feet_Clouds();
            }

            // slow down
            Add_Velocity_X(vel_wrongway);
        }
    }
    // move left
    else if (m_direction == DIR_LEFT) {
        if (m_velx < 0.0f) {
            Add_Velocity_X_Min(velocity, -10.0f * Get_Vel_Modifier());
        }
        else {
            // small smoke clouds under foots
            if (m_velx > 0.0f) {
                Generate_Feet_Clouds();
            }

            // slow down
            Add_Velocity_X(vel_wrongway);
        }
    }

    // start walking
    if (m_state == STA_STAY) {
        Set_Moving_State(STA_WALK);
    }
}

void LevelPlayer::Generate_Feet_Clouds(ParticleEmitter* anim /* = NULL */)
{
    // check if valid
    if (!m_ground_object || !m_ground_object->m_image || m_ground_object->m_image->m_ground_type == GROUND_NORMAL) {
        return;
    }

    std::unique_ptr<ParticleEmitter> feet_clouds;
    if (!anim) {
        if (!m_sprite_manager)
            return;
        // Create an emitter when the caller has not supplied one.
        feet_clouds = std::make_unique<ParticleEmitter>(m_sprite_manager);
        anim = feet_clouds.get();
    }

    anim->Set_Emitter_Rect(m_col_rect.m_x, m_col_rect.m_y + m_col_rect.m_h - 2.0f, m_col_rect.m_w);
    anim->Set_Pos_Z(m_pos_z - m_pos_z_delta);

    float vel;

    if (m_velx > 0.0f) {
        vel = m_velx;
    }
    else {
        vel = -m_velx;
    }

    // ground type
    switch (m_ground_object->m_image->m_ground_type) {
    case GROUND_EARTH: {
        anim->Set_Image(pVideo->Get_Surface("animation/particles/dirt.png"));
        anim->Set_Time_to_Live(0.3f);
        anim->Set_Scale(0.5f);
        anim->Set_Speed(0.08f + vel * 0.1f, vel * 0.05f);
        break;
    }
    case GROUND_ICE: {
        anim->Set_Image(pVideo->Get_Surface("animation/particles/ice_1.png"));
        anim->Set_Time_to_Live(0.6f);
        anim->Set_Scale(0.3f);
        anim->Set_Speed(0.1f + vel * 0.05f, vel * 0.04f);
        break;
    }
    case GROUND_SAND: {
        anim->Set_Emitter_Iteration_Interval(4.0f);
        anim->Set_Image(pVideo->Get_Surface("animation/particles/cloud.png"));
        anim->Set_Time_to_Live(0.3f);
        anim->Set_Scale(0.2f);
        anim->Set_Color(lightorange);
        anim->Set_Speed(0.2f + vel * 0.15f, vel * 0.15f);
        break;
    }
    case GROUND_STONE: {
        anim->Set_Image(pVideo->Get_Surface("animation/particles/smoke_black.png"));
        anim->Set_Time_to_Live(0.3f);
        anim->Set_Scale(0.3f);
        anim->Set_Speed(vel * 0.08f, 0.1f + vel * 0.1f);
        break;
    }
    case GROUND_PLASTIC: {
        anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
        anim->Set_Time_to_Live(0.2f);
        anim->Set_Scale(0.2f);
        anim->Set_Color(lightgrey);
        anim->Set_Speed(0.05f, vel * 0.05f);
        break;
    }
    default: {
        anim->Set_Image(pVideo->Get_Surface("animation/particles/smoke.png"));
        anim->Set_Time_to_Live(0.3f);
        anim->Set_Speed(0.1f + vel * 0.1f, vel * 0.1f);
        break;
    }
    }

    if (m_direction == DIR_RIGHT) {
        anim->Set_Direction_Range(180.0f, 90.0f);
    }
    else {
        anim->Set_Direction_Range(270.0f, 90.0f);
    }

    if (feet_clouds) {
        feet_clouds->Emit();
        m_sprite_manager->Add_Animation(std::move(feet_clouds));
    }
}

void LevelPlayer::Update_Walking(void)
{
    if (m_ducked_counter || !m_ground_object || (m_state != STA_STAY && m_state != STA_WALK && m_state != STA_RUN)) {
        return;
    }

    // These enemies support Alex only during invincibility or Omega Mode.
    if (m_invincible <= 0 && !m_omega_mode &&
        (dynamic_cast<const Eato*>(m_ground_object) || dynamic_cast<const Spika*>(m_ground_object) ||
         dynamic_cast<const Rokko*>(m_ground_object) || dynamic_cast<const StaticEnemy*>(m_ground_object))) {
        Reset_On_Ground();
    }

    // only if left or right is pressed, and game console is not open
    if ((Is_Control_Held(INP_LEFT) || Is_Control_Held(INP_RIGHT)) && !gp_game_console->IsVisible()) {
        float ground_mod = 1.0f;

        if (m_ground_object && m_ground_object->m_image) {
            // ground type
            switch (m_ground_object->m_image->m_ground_type) {
            case GROUND_ICE: {
                ground_mod = 0.5f;
                break;
            }
            case GROUND_SAND: {
                ground_mod = 0.7f;
                break;
            }
            case GROUND_PLASTIC: {
                ground_mod = 0.85f;
                break;
            }
            default: {
                break;
            }
            }
        }

        Move_Player((0.6f * ground_mod * Get_Vel_Modifier()), (1.2f * ground_mod * Get_Vel_Modifier()));
    }

    // update walking time
    if (m_state == STA_WALK) {
        // update
        if (m_velx > 10.0f || m_velx < -10.0f) {
            m_walk_time += pFramerate->m_speed_factor;

            if (m_walk_time > speedfactor_fps) {
                Set_Moving_State(STA_RUN);
            }
        }
        // reset
        else if (m_walk_time) {
            m_walk_time = 0.0f;
        }
    }
}

void LevelPlayer::Update_Running(void)
{
    if (m_ducked_counter || !m_ground_object || m_state != STA_RUN) {
        return;
    }

    m_running_particle_counter += pFramerate->m_speed_factor * 0.5f;

    // create particles
    while (m_running_particle_counter > 1.0f) {
        float vel;

        if (m_velx > 0.0f) {
            vel = m_velx;
        }
        else {
            vel = -m_velx;
        }

        // start on high velocity
        if (vel > 17.0f) {
            // light particles
            auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
            anim->Set_Emitter_Rect(m_col_rect.m_x + m_col_rect.m_w * 0.25f, m_col_rect.m_y + m_col_rect.m_h * 0.1f, m_col_rect.m_w * 0.5f, m_col_rect.m_h * 0.8f);
            anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
            anim->Set_Pos_Z(m_pos_z + m_pos_z_delta);
            anim->Set_Time_to_Live(0.1f + vel * 0.03f);
            anim->Set_Fading_Alpha(true);
            anim->Set_Fading_Size(true);
            anim->Set_Speed(vel * 0.9f, 0.0f);
            // right
            if (m_velx > 0.0f) {
                anim->Set_Direction_Range(0.0f, 0.0f);
            }
            // left
            else {
                anim->Set_Direction_Range(180.0f, 0.0f);
            }
            anim->Set_Scale(0.15f);

            anim->Set_Blending(BLEND_ADD);
            anim->Emit();
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(anim));
        }

        // smoke clouds under foots
        Generate_Feet_Clouds();

        m_running_particle_counter--;
    }
}

void LevelPlayer::Update_Staying(void)
{
    // only if player is onground
    if (!m_ground_object || m_ducked_counter || m_state == STA_JUMP || m_state == STA_CLIMB) {
        return;
    }

    // if left and right is not pressed
    if (!Is_Control_Held(INP_LEFT) && !Is_Control_Held(INP_RIGHT)) {
        // walking
        if (m_velx) {
            if (m_ground_object->m_image && m_ground_object->m_image->m_ground_type == GROUND_ICE) {
                Auto_Slow_Down(1.1f / 5.0f);
            }
            else {
                Auto_Slow_Down(1.1f);
            }

            // stopped walking
            if (!m_velx) {
                Set_Moving_State(STA_STAY);
            }
        }

        // Animate Alex's steps on a moving Spika in either direction.
        if (const auto* spika = dynamic_cast<const Spika*>(m_ground_object)) {
            m_walk_count += std::abs(spika->m_velx) * pFramerate->m_speed_factor * 0.1f;
        }
        // if not moving anymore
        else if (Is_Float_Equal(m_velx, 0.0f)) {
            m_walk_count = 0.0f;
        }
    }

    // if staying don't move vertical
    if (m_vely > 0.0f) {
        m_vely = 0.0f;
    }
}

void LevelPlayer::Update_Flying(void)
{
    /* only if not onground
     * if jumping update jump is already used
    */
    if (m_ground_object || m_state == STA_CLIMB || m_state == STA_JUMP) {
        return;
    }

    // flying
    if (m_state == STA_FLY) {
        if (m_direction == DIR_LEFT) {
            const float max_vel = -15.0f * Get_Vel_Modifier();

            if (m_velx > max_vel) {
                Add_Velocity_X_Min(-1.1f, max_vel);
            }
        }
        else {
            const float max_vel = 15.0f * Get_Vel_Modifier();

            if (m_velx < max_vel) {
                Add_Velocity_X_Max(1.1f, max_vel);
            }
        }

        // move down
        if (Is_Control_Held(INP_DOWN)) {
            const float max_vel = 5.0f * Get_Vel_Modifier();

            if (m_vely < max_vel) {
                Add_Velocity_Y_Max(0.6f, max_vel);
            }
        }
        // move up
        else if (Is_Control_Held(INP_UP)) {
            const float max_vel = -5.0f * Get_Vel_Modifier();

            if (m_vely > max_vel) {
                Add_Velocity_Y_Min(-0.6f, max_vel);
            }
        }
        // slow down if not pressed
        else {
            Auto_Slow_Down(0.0f, 0.4f);
        }

        // set limited flying rotation
        const float fly_rot = Clamp(m_vely * 2.5f, -70.0f, 70.0f);
        Set_Rotation_Z(fly_rot);
    }
    // falling
    else {
        // move left
        if (Is_Control_Held(INP_LEFT) && !m_ducked_counter) {
            if (!m_parachute) {
                const float max_vel = -10.0f * Get_Vel_Modifier();

                if (m_velx > max_vel) {
                    Add_Velocity_X_Min(-1.2f, max_vel);
                }
            }
            // slow fall/parachute
            else {
                const float max_vel = -5.0f * Get_Vel_Modifier();

                if (m_velx > max_vel) {
                    Add_Velocity_X_Min(-0.6f, max_vel);
                }
            }
        }
        // move right
        else if (Is_Control_Held(INP_RIGHT) && !m_ducked_counter) {
            if (!m_parachute) {
                const float max_vel = 10.0f * Get_Vel_Modifier();

                if (m_velx < max_vel) {
                    Add_Velocity_X_Max(1.2f, max_vel);
                }
            }
            // slow fall/parachute
            else {
                const float max_vel = 5.0f * Get_Vel_Modifier();

                if (m_velx < max_vel) {
                    Add_Velocity_X_Max(0.6f, max_vel);
                }
            }
        }
        // slow down if not pressed
        else {
            Auto_Slow_Down(0.4f);
        }
    }
}

void LevelPlayer::Stop_Flying(bool parachute /* = true */)
{
    if (m_state != STA_FLY) {
        return;
    }

    if (parachute) {
        Parachute(true);
    }

    Set_Moving_State(STA_FALL);
}

void LevelPlayer::Parachute(bool enable)
{
    if (m_parachute == enable) {
        return;
    }

    m_parachute = enable;

    if (m_parachute) {
        m_gravity_max = 10.0f;
    }
    else {
        m_gravity_max = player_terminal_velocity;
    }
}

void LevelPlayer::Reset_Gravity_Tuning()
{
    m_parachute = false;
    m_gravity_max = player_terminal_velocity;
    Set_Gravity_Scale(1.0f);
}

void LevelPlayer::Start_Falling(void)
{
    const float move_y = 1.9f;

    // check if something else is now blocking
    ObjectCollisionType* col_list = Collision_Check_Relative(0.0f, move_y, 0.0f, 0.0f, COLLIDE_ONLY_BLOCKING);

    // check possible new ground objects
    for (ObjectCollisionList::iterator itr = col_list->objects.begin(); itr != col_list->objects.end(); ++itr) {
        ObjectCollision* col_obj = (*itr);

        // blocked by new ground object
        if (col_obj->m_obj != m_ground_object && col_obj->m_obj->m_can_be_ground) {
            Set_On_Ground(col_obj->m_obj);
            delete col_list;
            return;
        }
    }

    delete col_list;

    // fall through ground object
    Move(0.0f, move_y, true);
    Set_Moving_State(STA_FALL);
}

static constexpr float water_air_time = 12.0f * speedfactor_fps;
static constexpr float quicksand_air_time = 4.0f * speedfactor_fps;

void LevelPlayer::Refill_Air()
{
    m_water_submerged = 0.0f;
    m_quicksand_submerged = 0.0f;
}

bool LevelPlayer::Update_Swimming(float horizontal, float vertical)
{
    SpriteList nearby;
    m_sprite_manager->Get_Colliding_Objects(nearby, m_col_rect, false, this);
    const float air_time = water_air_time * (m_scuba_gear ? scuba_air_multiplier : 1.0f);
    const auto head_y = m_col_rect.m_y;
    const auto center_y = head_y + m_col_rect.m_h * 0.5f;
    const auto center_x = m_col_rect.m_x + m_col_rect.m_w * 0.5f;
    const Water* water = nullptr;
    bool head_submerged = false;
    for (const auto* target : nearby) {
        const auto* volume = dynamic_cast<const Water*>(target);
        if (!volume || !volume->m_active)
            continue;
        const auto& bounds = target->m_col_rect;
        if (center_x < bounds.m_x || center_x >= bounds.m_x + bounds.m_w)
            continue;
        if (!water && center_y >= bounds.m_y && center_y < bounds.m_y + bounds.m_h)
            water = volume;
        if (head_y >= bounds.m_y && head_y < bounds.m_y + bounds.m_h)
            head_submerged = true;
    }

    m_swimming = m_active && m_alex_type != ALEX_DEAD && water && !m_is_warping;
    if (!m_swimming || !head_submerged || m_alex_type == ALEX_GHOST || m_omega_mode)
        m_water_submerged = 0.0f;
    else {
        const float previous_air = m_water_submerged;
        m_water_submerged += pFramerate->m_speed_factor;
        if (m_water_submerged >= air_time) {
            if (previous_air < air_time && m_sprite_manager) {
                auto bubbles = std::make_unique<ParticleEmitter>(m_sprite_manager);
                bubbles->Set_Emitter_Rect(center_x - 8, head_y + 7, 16, 5);
                bubbles->Set_Image(pVideo->Get_Surface("game/water/bubble.png"));
                bubbles->Set_Quota(8);
                bubbles->Set_Direction_Range(245.0f, 50.0f);
                bubbles->Set_Speed(1.7f, 0.8f);
                bubbles->Set_Scale(0.35f, 0.25f);
                bubbles->Set_Time_to_Live(0.8f, 0.3f);
                bubbles->Set_Fading_Alpha(true);
                bubbles->Emit();
                m_sprite_manager->Add_Animation(std::move(bubbles));
            }
            DownGrade_Player(true, true, true, true);
        }
    }

    if (!m_swimming) {
        Update_Quicksand(nearby);
        return false;
    }

    m_quicksand_speed = 0.0f;
    m_quicksand_submerged = 0.0f;
    Stop_Ducking();
    Set_Moving_State(STA_FALL);
    Reset_On_Ground();
    const float direction_length = std::hypot(horizontal, vertical);
    if (direction_length > 1.0f) {
        horizontal /= direction_length;
        vertical /= direction_length;
    }
    const float drag = std::min(pFramerate->m_speed_factor * 0.22f, 1.0f);
    const float speed = m_scuba_gear ? 6.0f : 4.2f;
    m_velx += drag * (horizontal * speed + water->Current_X() - m_velx);
    m_vely += drag * (vertical * speed + water->Current_Y() - m_vely);
    if (horizontal != 0.0f)
        m_direction = horizontal < 0.0f ? DIR_LEFT : DIR_RIGHT;
    return true;
}

void LevelPlayer::Update_Quicksand(const SpriteList& nearby)
{
    m_quicksand_speed = 0.0f;
    bool head_submerged = false;
    const GLPoint head(m_col_rect.m_x + m_col_rect.m_w * 0.5f, m_col_rect.m_y);
    for (const auto* target : nearby) {
        const auto* sand = dynamic_cast<const Quicksand*>(target);
        if (!sand || !sand->m_active)
            continue;
        m_quicksand_speed = m_quicksand_speed == 0.0f
            ? sand->Sink_Speed() : std::min(m_quicksand_speed, sand->Sink_Speed());
        const auto& bounds = sand->m_col_rect;
        if (sand->Is_Deadly() && head.m_x >= bounds.m_x && head.m_x < bounds.m_x + bounds.m_w &&
            head.m_y >= bounds.m_y && head.m_y < bounds.m_y + bounds.m_h)
            head_submerged = true;
    }

    if (!head_submerged || m_alex_type == ALEX_GHOST || m_alex_type == ALEX_DEAD || m_omega_mode) {
        m_quicksand_submerged = 0.0f;
        return;
    }
    m_quicksand_submerged += pFramerate->m_speed_factor;
    if (m_quicksand_submerged >= quicksand_air_time * (m_scuba_gear ? scuba_air_multiplier : 1.0f))
        DownGrade_Player(true, true, true);
}

void LevelPlayer::Update_Falling(void)
{
    // only if not on ground
    if (m_ground_object || m_state == STA_CLIMB || m_state == STA_FLY) {
        return;
    }

    if (m_quicksand_speed > 0.0f && m_vely >= 0.0f) {
        m_vely = m_quicksand_speed;
    }
    else {
        // A parachute reduces the falling acceleration.
        Apply_Gravity(m_parachute ? 0.6f : 2.8f);
    }

    if (m_state != STA_JUMP && m_state != STA_FALL) {
        Set_Moving_State(STA_FALL);
    }
}

void LevelPlayer::Start_Ducking(void)
{
    // only if massive ground
    if ((m_state != STA_STAY && m_state != STA_WALK && m_state != STA_RUN) || m_state == STA_CLIMB || !m_ground_object || m_ground_object->m_massive_type == MASS_HALFMASSIVE || m_ducked_counter) {
        return;
    }

    /* Always set the initial duck direction according to the moving direction,
     * not to Alex’s direction, because the player could run otherwise, turn
     * around, and duck then, allowing him to hop through narrow passages
     * where it isn’t allowed (see Start_Jumping() for the actual test
     * of the m_duck_direction variable). */
    if (m_velx > 0.0f)
        m_duck_direction = DIR_RIGHT;
    else if (m_velx < 0.0f)
        m_duck_direction = DIR_LEFT;

    Release_Item(true, true);

    // set ducking image ( without Check_OutofLevel from MovingSprite )
    Sprite::Move(0.0f, m_image->m_col_h - m_images[ALEX_IMG_DUCK].m_image->m_col_h, true);
    Set_Image_Num(ALEX_IMG_DUCK + m_direction);

    m_ducked_counter = 1;
    Set_Moving_State(STA_STAY);
}

void LevelPlayer::Stop_Ducking(void)
{
    if (!m_ducked_counter) {
        return;
    }

    // get space needed to stand up
    const float move_y = -(m_images[ALEX_IMG_STAND].m_image->m_col_h - m_image->m_col_h);

    ObjectCollisionType* col_list = Collision_Check_Relative(0.0f, move_y, 0.0f, 0.0f, COLLIDE_ONLY_BLOCKING);

    // failed to stand up because something is blocking
    if (col_list->size()) {
        // set ducked time again to stop possible power jump while in air
        m_ducked_counter = 1;
        delete col_list;
        return;
    }

    delete col_list;

    // unset ducking image ( without Check_out_of_Level from MovingSprite )
    Sprite::Move(0.0f, move_y, true);
    Set_Image_Num(ALEX_IMG_STAND + m_direction);

    m_ducked_counter = 0;
    m_ducked_animation_counter = 0.0f;
    Set_Moving_State(STA_STAY);
}

void LevelPlayer::Update_Ducking(void)
{
    if (!m_ducked_counter) {
        return;
    }

    // lost ground object
    if (!m_ground_object) {
        Stop_Ducking();
        return;
    }

    m_ducked_counter += pFramerate->m_elapsed_ticks;

    if (m_ducked_counter > power_jump_delta) {
        // particle animation
        m_ducked_animation_counter += pFramerate->m_speed_factor * 2;

        if (m_ducked_animation_counter > 1.0f) {
            // create particle
            auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
            anim->Set_Emitter_Rect(m_col_rect.m_x, m_col_rect.m_y + (m_col_rect.m_h * 0.8f), m_col_rect.m_w * 0.9f, m_col_rect.m_h * 0.1f);
            anim->Set_Quota(static_cast<int>(m_ducked_animation_counter));
            anim->Set_Image(pVideo->Get_Surface("animation/particles/star_2.png"));
            anim->Set_Pos_Z(m_pos_z - m_pos_z_delta, 0.000002f);
            anim->Set_Time_to_Live(0.3f);
            anim->Set_Fading_Alpha(true);
            anim->Set_Fading_Size(true);
            anim->Set_Const_Rotation_Z(-5.0f, 10.0f);
            anim->Set_Direction_Range(90.0f, 20.0f);
            anim->Set_Speed(1.5f, 0.5f);
            anim->Set_Scale(0.2f);
            anim->Set_Color(whitealpha128);
            anim->Set_Blending(BLEND_ADD);
            anim->Emit();
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(anim));

            m_ducked_animation_counter -= static_cast<int>(m_ducked_animation_counter);
        }
    }

    // slow down
    if (m_velx) {
        Auto_Slow_Down(0.6f);
    }
}

void LevelPlayer::Start_Climbing(void)
{
    // invalid state
    if (m_ducked_counter || m_state == STA_CLIMB || m_jump_power > 5.0f) {
        return;
    }

    const float move_y = -1.0f;

    // if not on climbable
    if (!Is_On_Climbable(move_y)) {
        return;
    }

    // avoid that we are set on the ground again
    Col_Move(0.0f, move_y, true, true);

    Release_Item(true, true);
    Set_Moving_State(STA_CLIMB);
}

void LevelPlayer::Update_Climbing(void)
{
    if (m_state != STA_CLIMB) {
        return;
    }

    m_velx = 0.0f;
    m_vely = 0.0f;

    if (Is_On_Climbable()) {
        // set velocity
        if (Is_Control_Held(INP_LEFT)) {
            m_velx = -2.0f * Get_Vel_Modifier();
        }
        else if (Is_Control_Held(INP_RIGHT)) {
            m_velx = 2.0f * Get_Vel_Modifier();
        }

        if (Is_Control_Held(INP_UP)) {
            m_vely = -4.0f * Get_Vel_Modifier();
        }
        else if (Is_Control_Held(INP_DOWN)) {
            m_vely = 4.0f * Get_Vel_Modifier();
        }

        // check if reached climbable top
        if (m_vely < 0.0f) {
            // do not climb further upwards if alex will loose contact
            if (!Is_On_Climbable(-10.0f)) {
                // only stop if loosing contact upwards
                m_vely = 0.0f;
            }
        }
    }
    else {
        // lost contact
        Set_Moving_State(STA_FALL);
    }
}

bool LevelPlayer::Is_On_Climbable(float move_y /* = 0.0f */)
{
    // create climb rect
    GLRect climb_rect = m_col_rect;
    climb_rect.m_x += (climb_rect.m_w * 0.5f) - 2.0f;
    climb_rect.m_y += move_y;
    climb_rect.m_w = 4.0f;
    climb_rect.m_h = 4.0f;

    // collision testing
    ObjectCollisionType* col_list = Collision_Check(&climb_rect, COLLIDE_ONLY_INTERNAL);

    // check objects
    for (ObjectCollisionList::iterator itr = col_list->objects.begin(); itr != col_list->objects.end(); ++itr) {
        ObjectCollision* col_obj = (*itr);

        // collision with climbable object
        if (col_obj->m_obj->m_massive_type == MASS_CLIMBABLE) {
            delete col_list;
            return true;
        }
    }

    delete col_list;
    return false;
}

void LevelPlayer::Start_Jump_Keytime(void)
{
    if (m_omega_mode || m_state == STA_STAY || m_state == STA_WALK || m_state == STA_RUN
        || m_state == STA_FALL || m_state == STA_FLY || m_state == STA_JUMP || m_state == STA_CLIMB) {
        m_up_key_time = speedfactor_fps / 4;
    }
}

void LevelPlayer::Update_Jump_Keytime(void)
{
    // handle jumping start
    if (m_force_jump || (m_up_key_time && (m_ground_object || m_omega_mode || m_state == STA_CLIMB ||
        (m_quicksand_speed > 0.0f && m_vely >= 0.0f)))) {
        Start_Jump();
    }
}

void LevelPlayer::Start_Jump(float deaccel /* = 0.08f */)
{
    // play sound
    if (m_next_jump_sound) {
        // small
        if (m_alex_type == ALEX_SMALL) {
            if (m_force_jump) {
                pAudio->Play_Sound("player/jump_small_power.ogg", RID_ALEX_JUMP);
            }
            else {
                pAudio->Play_Sound("player/jump_small.ogg", RID_ALEX_JUMP);
            }
        }
        // ghost
        else if (m_alex_type == ALEX_GHOST) {
            pAudio->Play_Sound("player/jump_ghost.ogg", RID_ALEX_JUMP);
        }
        // big
        else {
            if (m_force_jump) {
                pAudio->Play_Sound("player/jump_big_power.ogg", RID_ALEX_JUMP);
            }
            else {
                pAudio->Play_Sound("player/jump_big.ogg", RID_ALEX_JUMP);
            }
        }
    }

    bool jump_key = false;

    // if jump key pressed
    if (Is_Control_Held(INP_JUMP)) {
        jump_key = true;
    }

    // todo : is this needed ?
    // avoid that we are set on the ground again
    Col_Move(0.0f, -1.0f, true, true);

    // fly
    if (m_alex_type == ALEX_CAPE && !m_force_jump && m_state == STA_RUN && jump_key && ((m_direction == DIR_RIGHT && m_velx > 14) || (m_direction == DIR_LEFT && m_velx < -14))) {
        m_vely = -m_next_jump_power * 0.5f;
        Set_Moving_State(STA_FLY);
    }
    // jump
    else {
        m_jump_accel_up = m_next_jump_accel;
        m_jump_vel_deaccel = deaccel;

        if (jump_key) {
            m_jump_power = m_next_jump_power * 0.59f;
        }
        else {
            m_jump_power = m_next_jump_power * 0.12f;
        }

        // Issue jump event
        Scripting::JumpEvent evt;
        evt.Fire(*this);

        m_vely = -m_next_jump_power;
        Set_Moving_State(STA_JUMP);
    }

    // jump higher when running
    if (m_velx < 0.0f) {
        m_vely += m_velx / 9.5f;
    }
    else if (m_velx > 0.0f) {
        m_vely -= m_velx / 9.5f;
    }

    // slow down if running
    m_velx = m_velx * 0.9f;

    // jump with velx if ducking but only into the opposite start duck direction to get out of a hole
    if (m_ducked_counter) {
        if (m_direction == DIR_RIGHT && m_duck_direction != m_direction) {
            if (m_velx < 5.0f) {
                m_velx += 2.0f;
            }
        }
        else if (m_direction == DIR_LEFT && m_duck_direction != m_direction) {
            if (m_velx > -5.0f) {
                m_velx -= 2.0f;
            }
        }
    }

    // reset variables
    m_up_key_time = 0.0f;
    m_force_jump = false;
    m_next_jump_sound = true;
    m_next_jump_power = 17.0f;
    m_next_jump_accel = 4.0f;
}

void LevelPlayer::Update_Jump(void)
{
    // jumping keytime
    if (m_up_key_time) {
        m_up_key_time -= pFramerate->m_speed_factor;

        if (m_up_key_time < 0.0f) {
            m_up_key_time = 0.0f;
        }
    }

    // only if jumping
    if (m_state != STA_JUMP) {
        return;
    }

    // jumping physics
    if (Is_Control_Held(INP_JUMP)) {
        Add_Velocity_Y(-(m_jump_accel_up + (m_vely * m_jump_vel_deaccel) / Get_Vel_Modifier()));
        m_jump_power -= pFramerate->m_speed_factor;
    }
    else {
        Add_Velocity_Y(0.5f);
        m_jump_power -= 6.0f * pFramerate->m_speed_factor;
    }

    // left right physics
    if (Is_Control_Held(INP_LEFT) && !m_ducked_counter) {
        const float max_vel = -10.0f * Get_Vel_Modifier();

        if (m_velx > max_vel) {
            Add_Velocity_X_Min((-1.1f * Get_Vel_Modifier()) - (m_velx / 100), max_vel);
        }

    }
    else if (Is_Control_Held(INP_RIGHT) && !m_ducked_counter) {
        const float max_vel = 10.0f * Get_Vel_Modifier();

        if (m_velx < max_vel) {
            Add_Velocity_X_Max((1.1f * Get_Vel_Modifier()) + (m_velx / 100), max_vel);
        }
    }
    // slow down
    else {
        Auto_Slow_Down(0.2f);
    }

    // if no more jump power set to falling
    if (m_jump_power <= 0.0f) {
        Set_Moving_State(STA_FALL);
    }
}

void LevelPlayer::Update_Item(void)
{
    // if active object item is available
    if (m_active_object) {
        // collision with something or activated
        if (const auto* army = dynamic_cast<Army*>(m_active_object); army && army->m_dead) {
            Release_Item(false);
            return;
        }

        // update the item position
        float item_pos_x = 0.0f;
        float item_pos_y = 0.0f;

        if (m_alex_type == ALEX_SMALL) {
            if (m_direction == DIR_LEFT) {
                item_pos_x = (m_rect.m_w * 0.20f) - m_active_object->m_col_rect.m_w;
            }
            else {
                item_pos_x = m_rect.m_w * 0.64f;
            }

            item_pos_y = m_rect.m_h * 0.14f;
        }
        // big
        else {
            if (m_direction == DIR_LEFT) {
                item_pos_x = (m_rect.m_w * 0.21f) - m_active_object->m_col_rect.m_w;
            }
            else {
                item_pos_x = m_rect.m_w * 0.66f;
            }

            item_pos_y = m_rect.m_h * 0.18f;
        }

        m_active_object->Set_Pos(m_pos_x + item_pos_x, m_pos_y + item_pos_y);

        return;
    }

    // invalid state
    if (m_state == STA_FLY || m_ducked_counter || m_state == STA_CLIMB) {
        return;
    }

    // if control is pressed search for items in front of the player
    if (Is_Control_Held(INP_ACTION)) {
        // next position velocity with extra size
        float check_x = (m_velx > 0.0f) ? (m_velx + 5.0f) : (m_velx - 5.0f);

        // if wrong direction return
        if ((m_direction == DIR_LEFT && check_x >= 0.0f) || (m_direction == DIR_RIGHT && check_x <= 0.0f)) {
            return;
        }

        // check the next player position for objects
        ObjectCollisionType* col_list = Collision_Check_Relative((m_direction == DIR_LEFT) ? (check_x) : (m_col_rect.m_w), 0, (m_direction == DIR_LEFT) ? (-check_x) : (check_x));

        // possible objects
        for (ObjectCollisionList::iterator itr = col_list->objects.begin(); itr != col_list->objects.end(); ++itr) {
            ObjectCollision* col = (*itr);

            // enemy item
            if (col->m_array == ARRAY_ENEMY) {
                if (auto* army = dynamic_cast<Army*>(col->m_obj); army && army->m_state == STA_STAY) {
                    Carry_Shell(*army);
                    break;
                }
            }
            // other items here...
        }

        delete col_list;
    }
}

void LevelPlayer::Release_Item(bool set_position /* = true */, bool no_action /* = false */)
{
    if (!m_active_object) {
        return;
    }

    ObjectDirection kick_direction = DIR_UNDEFINED;

    // if flying : opposite direction
    if (m_state == STA_FLY) {
        kick_direction = Get_Opposite_Direction(m_direction);
    }
    // if jumping
    else if (m_jump_power > 0.0f) {
        // kick it upwards
        kick_direction = DIR_UP;
    }
    // use current direction
    else {
        kick_direction = m_direction;
    }

    // add back to level
    if (auto* army = dynamic_cast<Army*>(m_active_object)) {

        // play kick sound if not dead
        if (!army->m_dead) {
            pAudio->Play_Sound("enemy/army/shell/hit.ogg");
        }

        // if object got kicked upwards use state stay
        if (kick_direction == DIR_UP || no_action) {
            army->m_army_state = ARMY_DEAD;
            army->Set_Army_Moving_State(ARMY_SHELL_STAND);

            // small direction acceleration if no object action
            if (kick_direction == DIR_LEFT) {
                if (no_action) {
                    army->m_direction = kick_direction;
                    army->m_velx = -5.0f;
                }
            }
            else if (kick_direction == DIR_RIGHT) {
                if (no_action) {
                    army->m_direction = kick_direction;
                    army->m_velx = 5.0f;
                }
            }
            // upwards
            else if (kick_direction == DIR_UP) {
                if (!no_action) {
                    army->m_vely = m_vely - 10.0f;
                }
            }
        }
        // default object horizontal kicking
        else {
            army->Set_Direction(kick_direction);
            army->m_army_state = ARMY_DEAD;
            army->Set_Army_Moving_State(ARMY_SHELL_RUN);

            if (army->m_direction == DIR_RIGHT) {
                army->m_velx = army->m_velx_max;
            }
            else {
                army->m_velx = -army->m_velx_max;
            }
        }

        if (!army->m_dead) {
            army->m_massive_type = MASS_MASSIVE;

            // if shell and not frozen
            if (army->m_state == STA_RUN && !army->m_freeze_counter) {
                // safe time
                army->m_player_counter = speedfactor_fps * 0.5f;
            }
        }

        army->Update_Valid_Update();
    }

    // set position
    if (set_position) {
        // set start position
        // center it horizontally
        float start_posx = m_pos_x + m_col_pos.m_x + (m_active_object->m_col_rect.m_w / 2) - (m_col_rect.m_w / 2);
        float start_posy = m_pos_y + m_col_pos.m_y;

        // put in front if left or right
        if (kick_direction == DIR_LEFT) {
            start_posx -= m_col_rect.m_w + 9.0f;
        }
        else if (kick_direction == DIR_RIGHT) {
            start_posx += m_col_rect.m_w + 2.0f;
        }
        else if (kick_direction == DIR_UP) {
            // put on top
            start_posy += -(m_active_object->m_col_pos.m_y + m_active_object->m_col_rect.m_h) + (m_active_object->m_vely * pFramerate->m_speed_factor);
        }

        m_active_object->Set_Pos(start_posx, start_posy);

        // set step size
        float step_size = 0.0f;
        ObjectCollisionType* col_list = NULL;

        // check for a valid position to release the object
        while (step_size < 50.0f) {
            if (col_list) {
                delete col_list;
            }

            // check left side
            col_list = m_active_object->Collision_Check_Relative(step_size, 0.0f, 0.0f, 0.0f, COLLIDE_ONLY_BLOCKING);

            // collides with a blocking object on the left side
            if (!col_list->empty() && (col_list->Is_Included(ARRAY_MASSIVE) || col_list->Is_Included(ARRAY_ACTIVE) || col_list->Is_Included(ARRAY_ENEMY))) {
                delete col_list;
                // check right side
                col_list = m_active_object->Collision_Check_Relative(-step_size, 0.0f, 0.0f, 0.0f, COLLIDE_ONLY_BLOCKING);

                // also collides on the right side
                if (!col_list->empty() && (col_list->Is_Included(ARRAY_MASSIVE) || col_list->Is_Included(ARRAY_ACTIVE) || col_list->Is_Included(ARRAY_ENEMY))) {
                    // continue moving
                }
                else {
                    // move to the right
                    m_active_object->Move(-step_size, 0.0f, true);
                    break;
                }
            }
            else {
                // move to the left
                m_active_object->Move(step_size, 0.0f, true);
                break;
            }

            step_size += 2.0f;
        }

        // check if still blocking objects on the final position
        if (!col_list->empty() && (col_list->Is_Included(ARRAY_MASSIVE) || col_list->Is_Included(ARRAY_ACTIVE) || col_list->Is_Included(ARRAY_ENEMY))) {
            if (dynamic_cast<Army*>(m_active_object)) {
                // shell
                if (m_active_object->m_state == STA_RUN) {
                    // if collision with static blocking objects
                    if (col_list->Is_Included(ARRAY_MASSIVE) || col_list->Is_Included(ARRAY_ACTIVE)) {
                        m_active_object->DownGrade(true);
                    }
                }
                // normal
                else if (m_active_object->m_state == STA_STAY) {
                    // downgrade always
                    m_active_object->DownGrade(true);
                }
            }
        }

        delete col_list;
    }

    m_active_object->Clear_Collisions();
    m_active_object->Reset_On_Ground();

    // unset link
    m_active_object = NULL;
    // load default images
    Load_Images();
}

void LevelPlayer::Set_Type(SpriteType item_type, bool animation /* = true */, bool sound /* = true */, bool temp_power /* = false */)
{
    if (item_type == TYPE_PLAYER) {
        Set_Type(ALEX_SMALL, animation, sound, temp_power);
    }
    else if (item_type == TYPE_BERRY_GROWTH) {
        Set_Type(ALEX_BIG, animation, sound, temp_power);
    }
    else if (item_type == TYPE_BERRY_ICE) {
        Set_Type(ALEX_ICE, animation, sound, temp_power);
    }
    else if (item_type == TYPE_BERRY_GHOST) {
        Set_Type(ALEX_GHOST, animation, sound, temp_power);
    }
    else if (item_type == TYPE_FIREPLANT) {
        Set_Type(ALEX_FIRE, animation, sound, temp_power);
    }
}

void LevelPlayer::Set_Type(AlexType new_type, bool animation /* = true */, bool sound /* = true */, bool temp_power /* = false */)
{
    // already set
    if (m_alex_type == new_type) {
        return;
    }

    // play sound
    if (sound) {
        if (new_type == ALEX_BIG) {
            pAudio->Play_Sound("item/mushroom.ogg", RID_MUSHROOM);
        }
        else if (new_type == ALEX_FIRE) {
            pAudio->Play_Sound("item/fireplant.ogg", RID_FIREPLANT);
        }
        else if (new_type == ALEX_ICE) {
            pAudio->Play_Sound("item/mushroom_blue.wav", RID_MUSHROOM_BLUE);
        }
        else if (new_type == ALEX_CAPE) {
            pAudio->Play_Sound("item/mushroom_blue.wav", RID_MUSHROOM_BLUE);
        }
        else if (new_type == ALEX_GHOST) {
            pAudio->Play_Sound("item/mushroom_ghost.ogg", RID_MUSHROOM_GHOST);
        }
    }

    if (!temp_power) {
        // was flying
        if (m_alex_type == ALEX_CAPE) {
            Stop_Flying(false);
        }
    }

    // remember old type
    AlexType old_type = m_alex_type;

    // draw animation and set new type
    if (animation) {
        Draw_Animation(new_type);

        if (temp_power) {
            m_alex_type = old_type;
            m_alex_type_temp_power = new_type;
            // Draw_Animation ends with the new type images
            Load_Images();
        }

    }
    // only set type
    else {
        if (temp_power) {
            m_alex_type_temp_power = new_type;
        }
        else {
            m_alex_type = new_type;
            Load_Images();
        }
    }

    // nothing more needed for setting the temp power
    if (temp_power) {
        return;
    }

    // to ghost
    if (m_alex_type == ALEX_GHOST) {
        m_ghost_time = speedfactor_fps * 10;
        m_alex_type_temp_power = old_type;
    }
    // was ghost
    else if (old_type == ALEX_GHOST) {
        m_ghost_time = 0;
        m_ghost_time_mod = 0;
        m_alex_type_temp_power = ALEX_DEAD;

        // check for ghost ground
        if (m_ground_object) {
            BaseBox* box = dynamic_cast<BaseBox*>(m_ground_object);

            if (box) {
                // ghost box
                if (box->m_box_invisible == BOX_GHOST) {
                    Reset_On_Ground();
                }
            }
        }
    }

    // check if on ground as the size could also change
    Check_on_Ground();
    Notify_Type_Change(old_type);
}

void LevelPlayer::Set_Moving_State(MovingSpriteState new_state)
{
    if (new_state == m_state) {
        return;
    }

    // can not change from linked state
    if (m_state == STA_OBJ_LINKED) {
        return;
    }

    // was falling
    if (m_state == STA_FALL) {
        // reset slow fall/parachute
        Parachute(false);
    }
    // was flying
    else if (m_state == STA_FLY) {
        Change_Size(0, -(m_images[ALEX_IMG_FALL].m_image->m_h - m_images[ALEX_IMG_FLY].m_image->m_h));
        Set_Image_Num(ALEX_IMG_FALL + m_direction);

        // reset flying rotation
        m_rotation = 0.0f;
    }
    // was jumping
    else if (m_state == STA_JUMP) {
        // reset variables
        m_up_key_time = 0.0f;
        m_jump_power = 0.0f;
        m_force_jump = false;
        m_next_jump_sound = true;
        m_next_jump_power = 17.0f;
        m_next_jump_accel = 4.0f;
    }
    // was running
    else if (m_state == STA_RUN) {
        m_walk_time = 0.0f;
        m_running_particle_counter = 0.0f;
    }

    // # before new state is set
    if (new_state == STA_STAY) {
        if (m_ground_object && Get_Gravity_Direction() == DIR_DOWN) {
            m_vely = 0.0f;
        }
    }
    else if (new_state == STA_FALL) {
        Reset_On_Ground();
        m_walk_count = 0.0f;
        m_jump_power = 0.0f;
    }
    else if (new_state == STA_FLY) {
        Reset_On_Ground();
    }
    else if (new_state == STA_JUMP) {
        Reset_On_Ground();
    }
    else if (new_state == STA_CLIMB) {
        Reset_On_Ground();
        m_velx = 0.0f;
        m_vely = 0.0f;
    }

    m_state = new_state;

    // # after new state is set
    if (m_state == STA_FLY) {
        Release_Item(true);
    }
}

bool LevelPlayer::Change_Size(float x, float y, bool only_check /* = false */)
{
    bool valid_hor = false;
    float check_pos = x;

    // no value
    if (Is_Float_Equal(x, 0.0f)) {
        valid_hor = true;
    }

    while (!valid_hor) {
        ObjectCollisionType* col_list = Collision_Check_Relative(check_pos, 0.0f, 0.0f, 0.0f, COLLIDE_ONLY_BLOCKING);

        if (col_list->empty()) {
            if (!only_check) {
                Col_Move(check_pos, 0.0f, true, true);
            }

            valid_hor = true;
            delete col_list;
            break;
        }

        delete col_list;

        // move to opposite direction
        if (x > 0.0f) {
            check_pos--;

            // nothing found
            if (check_pos < -x) {
                break;
            }
        }
        else {
            check_pos++;

            // nothing found
            if (check_pos > -x) {
                break;
            }
        }
    }

    bool valid_ver = false;
    check_pos = y;

    // no value
    if (Is_Float_Equal(y, 0.0f)) {
        valid_ver = true;
    }

    while (!valid_ver) {
        ObjectCollisionType* col_list = Collision_Check_Relative(0.0f, check_pos, 0.0f, 0.0f, COLLIDE_ONLY_BLOCKING);

        if (col_list->empty()) {
            if (!only_check) {
                Col_Move(0.0f, check_pos, true, true);
            }

            valid_ver = true;
            delete col_list;
            break;
        }

        delete col_list;

        // move to opposite direction
        if (y > 0.0f) {
            check_pos--;

            // nothing found
            if (check_pos < -y) {
                break;
            }
        }
        else {
            check_pos++;

            // nothing found
            if (check_pos > -y) {
                break;
            }
        }
    }


    // if both directions valid
    if (valid_hor && valid_ver) {
        return true;
    }

    return false;
}

void LevelPlayer::Reset_Save(void)
{
    pLevel_Manager->m_game_values = {};
    Reset_Gravity_Tuning();
    m_scuba_gear = false;
    // reset worlds
    pOverworld_Manager->Reset();
    // unload levels
    pLevel_Manager->Unload();

    // reset player
    Set_Type(ALEX_SMALL, false, false);
    Reset();
    gp_hud->Reset();
}

void LevelPlayer::Reset(bool full /* = true */)
{
    m_has_cinematic_pose = false;
    // reset level states
    Set_Gravity_Direction(DIR_DOWN);
    Clear_Blocked_Warp_Exits();
    m_quicksand_speed = 0.0f;
    m_quicksand_submerged = 0.0f;
    m_water_submerged = 0.0f;
    m_swimming = false;
    Set_Active(true);
    Reset_Position();
    Set_Direction(m_start_direction);
    m_ducked_counter = 0;
    Set_Moving_State(STA_FALL);
    Set_Image_Num(Get_Image() + m_direction);
    m_jump_power = 0.0f;
    m_jump_accel_up = 0.0f;
    m_jump_vel_deaccel = 0.0f;
    m_no_velx_counter = 0.0f;
    m_up_key_time = 0.0f;
    m_velx = 0.0f;
    m_vely = 0.0f;
    Clear_Collisions();
    m_walk_count = 0.0f;
    Reset_On_Ground();
    if (m_active_object) {
        m_active_object = NULL;
        Load_Images();
    }
    m_kill_multiplier = 1.0f;
    m_last_kill_counter = 0.0f;

    // reset item and camera
    if (full) {
        Ball_Clear();
        m_invincible = 0.0f;
        m_invincible_mod = 0.0f;
        m_invincible_lemon = 0.0f;
        Set_Color_Combine(0.0f, 0.0f, 0.0f, 0);
        gp_hud->Reset_Item();
    }
}

void LevelPlayer::Reset_Position(void)
{
    Set_Pos(m_start_pos_x, m_start_pos_y);

    /* change player position to the current state height
     * move to correct position but do not change start position
    */
    Col_Move(0.0f, m_start_image->m_h - m_rect.m_h, true, false, false);
}

bool LevelPlayer::Set_Gravity_Direction(ObjectDirection direction)
{
    const auto previous = Get_Gravity_Direction();
    if (!MovingSprite::Set_Gravity_Direction(direction))
        return false;
    if (previous == direction)
        return true;

    Stop_Ducking();
    Set_Moving_State(STA_FALL);
    Set_Tile_Rotation(Gravity_Rotation());
    return true;
}

void LevelPlayer::Update_Oriented_Movement(float horizontal)
{
    if (m_state == STA_OBJ_LINKED)
        return;

    const auto gravity = Get_Gravity_Direction();
    const bool on_wall = gravity == DIR_LEFT || gravity == DIR_RIGHT;
    // The local right key follows the direction Alex faces when rotated.
    const float tangent_sign = gravity == DIR_LEFT ? 1.0f : -1.0f;
    float& tangent_velocity = on_wall ? m_vely : m_velx;
    const float speed = 5.0f * Get_Vel_Modifier();
    const float desired_velocity = horizontal * speed * tangent_sign;
    const float step = pFramerate->m_speed_factor * (m_ground_object ? 1.25f : 0.6f);
    tangent_velocity += std::clamp(desired_velocity - tangent_velocity, -step, step);

    if (horizontal != 0.0f)
        m_direction = horizontal < 0.0f ? DIR_LEFT : DIR_RIGHT;
    if (m_ground_object) {
        (on_wall ? m_velx : m_vely) = 0.0f;
        Set_Moving_State(std::abs(tangent_velocity) > 0.1f ? STA_WALK : STA_STAY);
    }
    else {
        Apply_Gravity(2.8f);
        if (m_state != STA_JUMP)
            Set_Moving_State(STA_FALL);
    }
}

void LevelPlayer::Set_Actor_Controller(std::function<unsigned int()> read_controls,
                                       std::function<void(std::uint16_t, std::uint16_t, unsigned int)> rumble)
{
    if (this == pLevel_Player)
        return;

    Set_Actor_Controls(0);
    m_actor_controls = std::move(read_controls);
    m_actor_joystick.reset();
    m_actor_keys.reset();
    m_actor_rumble = std::move(rumble);
}

bool LevelPlayer::Uses_Local_Controls() const
{
    return m_sprite_manager && m_sprite_manager->Get_Local_Partner();
}

std::int64_t LevelPlayer::Get_Keys() const
{
    return Collection::Read(pLevel_Manager->m_game_values.level,
        Is_Local_Partner() ? Collection::partner_keys : Collection::run_keys);
}

void LevelPlayer::Collect_Key()
{
    Collection::Add(pLevel_Manager->m_game_values.level,
        Is_Local_Partner() ? Collection::partner_keys : Collection::run_keys, 1);
}

bool LevelPlayer::Give_Local_Key()
{
    if (!m_sprite_manager || !m_active || m_auto_destroy || m_alex_type == ALEX_DEAD)
        return false;
    auto* partner = m_sprite_manager->Get_Local_Partner();
    auto* primary = dynamic_cast<LevelPlayer*>(m_sprite_manager->Get_Scene_Player());
    if (!partner || !primary || (this != partner && this != primary))
        return false;
    auto* recipient = this == partner ? primary : partner;
    const GLRect reach(m_col_rect.m_x - 32, m_col_rect.m_y - 32,
                       m_col_rect.m_w + 64, m_col_rect.m_h + 64);
    if (!recipient->m_active || recipient->m_auto_destroy || recipient->m_alex_type == ALEX_DEAD ||
        !reach.Intersects(recipient->m_col_rect) || Get_Keys() == 0 ||
        recipient->Get_Keys() == std::numeric_limits<std::int64_t>::max())
        return false;

    pLevel_Manager->m_game_values.level[Is_Local_Partner()
        ? Collection::partner_keys : Collection::run_keys] = Get_Keys() - 1;
    recipient->Collect_Key();
    pAudio->Play_Sound("item/jewel_1.ogg");
    return true;
}

bool LevelPlayer::Set_Actor_Joystick(unsigned int index)
{
    if (this == pLevel_Player || !m_sprite_manager || !pJoystick || index >= sf::Joystick::Count ||
        (!Is_Local_Partner() && index == pJoystick->m_current_joystick))
        return false;

    for (const auto* sprite : m_sprite_manager->objects) {
        const auto* actor = dynamic_cast<const LevelPlayer*>(sprite);
        if (actor && actor != this && !actor->m_auto_destroy && actor->m_actor_joystick == index)
            return false;
    }

    Set_Actor_Controller([this, index] { return pJoystick ? pJoystick->Read_Actor_Controls(index, Is_Local_Partner()) : 0u; });
    m_actor_joystick = index;
    return true;
}

namespace {

bool Is_Primary_Game_Key(sf::Keyboard::Key key)
{
    if (!pPreferences)
        return true;
    using Key = sf::Keyboard::Key;
    if (key == Key::Escape || key == Key::L || key == Key::F2 || key == Key::F3 ||
        key == Key::F4 || key == Key::F7 || key == Key::F8 || key == pPreferences->m_key_screenshot)
        return true;
    return key == pPreferences->m_key_up || key == pPreferences->m_key_down ||
        key == pPreferences->m_key_left || key == pPreferences->m_key_right ||
        key == pPreferences->m_key_jump || key == pPreferences->m_key_shoot ||
        key == pPreferences->m_key_action || key == pPreferences->m_key_item;
}

} // namespace

bool LevelPlayer::Set_Actor_Keyboard(const ActorKeys& keys)
{
    if (this == pLevel_Player || !m_sprite_manager)
        return false;

    bool any_key = false;
    for (auto entry = keys.begin(); entry != keys.end(); ++entry) {
        const auto key = *entry;
        if (key == sf::Keyboard::Key::Unknown)
            continue;
        any_key = true;
        if (static_cast<unsigned int>(key) >= sf::Keyboard::KeyCount || Is_Primary_Game_Key(key) ||
            std::find(keys.begin(), entry, key) != entry)
            return false;

        for (const auto* sprite : m_sprite_manager->objects) {
            const auto* actor = dynamic_cast<const LevelPlayer*>(sprite);
            if (actor && actor != this && !actor->m_auto_destroy && actor->m_actor_keys &&
                std::find(actor->m_actor_keys->begin(), actor->m_actor_keys->end(), key) != actor->m_actor_keys->end())
                return false;
        }
    }
    if (!any_key)
        return false;

    Set_Actor_Controller([keys] {
        unsigned int mask = 0;
        for (std::size_t index = 0; index < keys.size(); ++index) {
            const auto key = keys[index];
            if (key != sf::Keyboard::Key::Unknown && !Is_Primary_Game_Key(key) && sf::Keyboard::isKeyPressed(key))
                mask |= 1u << (INP_UP + index);
        }
        return mask;
    });
    m_actor_keys = keys;
    return true;
}

void LevelPlayer::Rumble_Controller(std::uint16_t low, std::uint16_t high, unsigned int milliseconds) const
{
    if (this == pLevel_Player) {
        if (pJoystick)
            pJoystick->Rumble(low, high, milliseconds);
    }
    else if (m_actor_rumble) {
        m_actor_rumble(low, high, milliseconds);
    }
}

void LevelPlayer::Set_Actor_Controls(unsigned int held)
{
    if (this == pLevel_Player)
        return;

    constexpr unsigned int actor_controls = (1u << INP_UP) | (1u << INP_DOWN) |
        (1u << INP_LEFT) | (1u << INP_RIGHT) | (1u << INP_JUMP) | (1u << INP_SHOOT) | (1u << INP_ACTION);
    if (editor_enabled || !m_active || m_auto_destroy || m_alex_type == ALEX_DEAD) {
        m_control_override = 0;
        return;
    }

    held &= actor_controls | (Is_Local_Partner() ? (1u << INP_ITEM) : 0u);
    const unsigned int changed = m_control_override.value_or(0) ^ held;
    m_control_override = held;
    for (int input = INP_UP; input <= INP_ITEM; ++input) {
        const auto bit = 1u << input;
        if (!(changed & bit))
            continue;

        const auto action = static_cast<InputIdentifier>(input);
        if (held & bit)
            Action_Interact(action);
        else
            Action_Stop_Interact(action);
    }
}

bool LevelPlayer::Is_Control_Held(InputIdentifier input) const
{
    if (input < INP_UP || input > INP_EXIT)
        return false;
    if (m_control_override)
        return (*m_control_override & (1u << input)) != 0;
    if (this != pLevel_Player)
        return false;

    const auto isKeyPressed = [](sf::Keyboard::Key key) {
        return !Network_Text_Focused() && sf::Keyboard::isKeyPressed(key);
    };
    const bool joystick = !Uses_Local_Controls();
    switch (input) {
    case INP_UP: return isKeyPressed(pPreferences->m_key_up) || (joystick && pJoystick->Up());
    case INP_DOWN: return isKeyPressed(pPreferences->m_key_down) || (joystick && pJoystick->Down());
    case INP_LEFT: return isKeyPressed(pPreferences->m_key_left) || (joystick && pJoystick->Left());
    case INP_RIGHT: return isKeyPressed(pPreferences->m_key_right) || (joystick && pJoystick->Right());
    case INP_JUMP: return isKeyPressed(pPreferences->m_key_jump) || (joystick && pJoystick->Button(pPreferences->m_joy_button_jump));
    case INP_SHOOT: return isKeyPressed(pPreferences->m_key_shoot) || (joystick && pJoystick->Button(pPreferences->m_joy_button_shoot));
    case INP_ACTION: return isKeyPressed(pPreferences->m_key_action) || (joystick && pJoystick->Button(pPreferences->m_joy_button_action));
    case INP_ITEM: return isKeyPressed(pPreferences->m_key_item) || (joystick && pJoystick->Button(pPreferences->m_joy_button_item));
    case INP_EXIT: return isKeyPressed(sf::Keyboard::Key::Escape) || (joystick && pJoystick->Button(pPreferences->m_joy_button_exit));
    default: return false;
    }
}

void LevelPlayer::Update(void)
{
    if (editor_enabled) {
        return;
    }

    if (m_actor_controls && this != pLevel_Player) {
        auto& replay = Get_Level_Replay();
        const bool allow_input = !replay.Playing() && m_active && !m_auto_destroy && m_alex_type != ALEX_DEAD &&
            (!gp_game_console || !gp_game_console->IsVisible());
        Set_Actor_Controls(replay.Actor_Controls(m_uid, allow_input ? m_actor_controls() : 0u));
    }

    Update_Blocked_Warp_Exits();

    // check if got stuck
    if (!m_ducked_counter) {
        Update_Anti_Stuck();
    }

    const float horizontal = static_cast<float>(Is_Control_Held(INP_RIGHT)) -
        static_cast<float>(Is_Control_Held(INP_LEFT));
    const float vertical = static_cast<float>(Is_Control_Held(INP_DOWN)) -
        static_cast<float>(Is_Control_Held(INP_UP) || Is_Control_Held(INP_JUMP));
    const bool swimming = Update_Swimming(horizontal, vertical);
    if (!swimming && Get_Gravity_Direction() != DIR_DOWN) {
        Update_Oriented_Movement(gp_game_console->IsVisible() ? 0.0f : horizontal);
    }
    else if (!swimming) {
        Update_Jump_Keytime();
        Update_Jump();
        Update_Climbing();
        Update_Falling();
        Update_Walking();
        Update_Running();
        Update_Ducking();
        Update_Staying();
        Update_Flying();
    }
    // throw animation counter
    if (m_throwing_counter > 0.0f) {
        m_throwing_counter -= pFramerate->m_speed_factor;

        if (m_throwing_counter < 0.0f) {
            m_throwing_counter = 0.0f;
        }
    }
    // shoot counter
    if (m_shoot_counter > 0.0f) {
        m_shoot_counter -= pFramerate->m_speed_factor;

        if (m_shoot_counter < 0.0f) {
            m_shoot_counter = 0.0f;
        }
    }
    // ghost
    if (m_ghost_time > 0.0f) {
        m_ghost_time -= pFramerate->m_speed_factor;

        // ended
        if (m_ghost_time <= 0.0f) {
            pAudio->Play_Sound("player/ghost_end.ogg", RID_MUSHROOM_GHOST);
            Set_Type(m_alex_type_temp_power, true, false);
        }
        // near end
        else if (m_ghost_time * 0.5f < speedfactor_fps * 3) {
            m_ghost_time_mod = (speedfactor_fps * 3) - (m_ghost_time * 0.5f);
        }
    }
    // invincible
    if (m_invincible > 0.0f) {
        m_invincible -= pFramerate->m_speed_factor;

        if (m_invincible < 0.0f) {
            m_invincible = 0.0f;
        }
        else {
            m_invincible_mod -= pFramerate->m_speed_factor * 20.0f;

            if (m_invincible_mod < 0.0f) {
                m_invincible_mod = m_invincible * 3.0f;

                if (m_invincible_mod > 180.0f) {
                    m_invincible_mod = 180.0f;
                }
            }
        }
    }
    // draw stars if in omegamode or lemon invincibility is active
    if (m_omega_mode || m_invincible_lemon > 0.0f) {
        if (editor_level_enabled) {
            Set_Color_Combine(0.0f, 0.0f, 0.0f, 0);
        }
        else {
            // draw stars
            m_invincibility_particle_counter += pFramerate->m_speed_factor;

            if (m_invincible_lemon > 0.0f) {
                m_invincible_lemon -= pFramerate->m_speed_factor;

                if (m_invincible_lemon <= 0.0f) {
                    Set_Color_Combine(0.0f, 0.0f, 0.0f, 0);
                    m_invincible_lemon = 0.0f;
                    pAudio->Fadeout_Music(500);
                }
            }

            if (m_invincibility_particle_counter > 1.0f) {
                // set particle color
                Color particle_color = green;
                particle_color.green += static_cast<uint8_t>(m_invincible_mod / 5.0f);
                particle_color.blue += static_cast<uint8_t>(m_invincible_mod / 1.5f);

                // create particle
                auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
                anim->Set_Emitter_Rect(m_col_rect.m_x + m_col_rect.m_w * 0.1f, m_col_rect.m_y + m_col_rect.m_h * 0.1f, m_col_rect.m_w * 0.8f, m_col_rect.m_h * 0.8f);
                anim->Set_Quota(static_cast<int>(m_invincibility_particle_counter));
                anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
                anim->Set_Pos_Z(m_pos_z - m_pos_z_delta);
                anim->Set_Time_to_Live(0.3f);
                anim->Set_Fading_Alpha(true);
                anim->Set_Fading_Size(true);
                anim->Set_Const_Rotation_Z(-5.0f, 10.0f);
                // omegamode stars
                if (m_omega_mode) {
                    anim->Set_Direction_Range(180.0f, 180.0f);
                    anim->Set_Speed(3.5f, 2.5f);
                    anim->Set_Scale(0.3f);
                    anim->Set_Color(lightblue);
                }
                // default
                else {
                    anim->Set_Time_to_Live(2.0f);
                    anim->Set_Speed(1.0f, 1.5f);
                    anim->Set_Scale(0.2f);
                    anim->Set_Color(particle_color);
                }

                anim->Set_Blending(BLEND_ADD);
                anim->Emit();
                if (m_sprite_manager)
                    m_sprite_manager->Add_Animation(std::move(anim));

                m_invincibility_particle_counter -= static_cast<int>(m_invincibility_particle_counter);
            }
        }
    }

    // update active item
    Update_Item();

    // image counter
    if (m_state == STA_WALK || (m_alex_type != ALEX_CAPE && m_state == STA_RUN)) {
        // 4 frames
        if (m_alex_type == ALEX_SMALL) {
            m_walk_count += pFramerate->m_speed_factor * 0.35f;
        }
        // 4 frames
        else if (m_alex_type == ALEX_BIG) {
            m_walk_count += pFramerate->m_speed_factor * 0.3f;
        }
        // 4 frames
        else {
            m_walk_count += pFramerate->m_speed_factor * 0.3f;
        }

        // ground type modification
        float vel = (m_velx > 0.0f ? m_velx : -m_velx);

        if (vel && m_ground_object && m_ground_object->m_image) {
            float ground_mod = 0.0f;

            switch (m_ground_object->m_image->m_ground_type) {
            case GROUND_ICE: {
                ground_mod = 0.125f;
                break;
            }
            case GROUND_SAND: {
                ground_mod = 0.075f;
                break;
            }
            case GROUND_PLASTIC: {
                ground_mod = 0.03f;
                break;
            }
            default: {
                break;
            }
            }

            if (ground_mod) {
                m_walk_count += ground_mod * (5.0f / vel) * pFramerate->m_speed_factor;
            }
        }
    }
    else if (m_state == STA_RUN) {
        // ? frames
        if (m_alex_type == ALEX_SMALL) {
            //m_walk_count += pFramerate->m_speed_factor * 0.35f;
        }
        // ? frames
        else if (m_alex_type == ALEX_BIG) {
            //m_walk_count += pFramerate->m_speed_factor * 0.3f;
        }
        // 2 frames
        else if (m_alex_type == ALEX_CAPE) {
            m_walk_count += pFramerate->m_speed_factor * 0.35f;
        }
        // ? frames
        else {
            //m_walk_count += pFramerate->m_speed_factor * 0.3f;
        }
    }
    /*else if( state == FALL || state == JUMP )
    {
        m_walk_count += pFramerate->m_speed_factor * 0.3f;
    }*/
    else if (m_state == STA_CLIMB) {
        if (!Is_Float_Equal(m_vely, 0.0f) || !Is_Float_Equal(m_velx, 0.0f)) {
            m_walk_count += pFramerate->m_speed_factor * 0.7f;
        }
    }
    else if (m_state == STA_FLY) {
        m_walk_count += pFramerate->m_speed_factor * 0.6f;
    }

    // add x velocity
    if (m_state == STA_WALK || m_state == STA_RUN || m_state == STA_CLIMB) {
        if (m_velx > 0.0f) {
            m_walk_count += (m_velx * 0.05f) * pFramerate->m_speed_factor;
        }
        else if (m_velx < 0.0f) {
            m_walk_count += (-m_velx * 0.05f) * pFramerate->m_speed_factor;
        }
    }

    if (m_state == STA_WALK || m_state == STA_STAY || (m_alex_type != ALEX_CAPE && m_state == STA_RUN)) {
        // 4 frames
        if (m_alex_type == ALEX_SMALL) {
            if (m_walk_count >= 8.0f) {
                m_walk_count = 0.0f;
            }
        }
        // 4 frames
        else if (m_alex_type == ALEX_BIG) {
            if (m_walk_count >= 8.0f) {
                m_walk_count = 0.0f;
            }
        }
        // 4 frames
        else {
            if (m_walk_count >= 8.0f) {
                m_walk_count = 0.0f;
            }
        }
    }
    else if (m_state == STA_RUN) {
        // ? frames
        if (m_alex_type == ALEX_SMALL) {
        }
        // ? frames
        else if (m_alex_type == ALEX_BIG) {
        }
        // 2 frames
        else if (m_alex_type == ALEX_CAPE) {
            if (m_walk_count >= 4.0f) {
                m_walk_count = 0.0f;
            }
        }
        // ? frames
        else {
        }
    }
    /*else if( m_state == STA_FALL || m_state == STA_JUMP )
    {
        if( m_walk_count > 6.0f )
        {
            m_walk_count = 6.0f;
        }
    }*/
    else if (m_state == STA_FLY) {
        // 4 frames
        if (m_walk_count > 8.0f) {
            m_walk_count = 0.0f;
        }
    }
    else {
        // 4 frames
        if (m_walk_count >= 8.0f) {
            m_walk_count = 0.0f;
        }
    }

    // Set image
    if (m_state != STA_CLIMB) {
        Set_Image_Num(Get_Image() + m_direction);
    }
    else {
        Set_Image_Num(Get_Image());
    }

    // Special
    Update_Kill_Multiplier();
}

void LevelPlayer::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    const float air_multiplier = m_scuba_gear ? scuba_air_multiplier : 1.0f;
    const float water_capacity = water_air_time * air_multiplier;
    if (!editor_enabled && !request && m_water_submerged > water_capacity * 0.5f) {
        const float warning = std::min((m_water_submerged / water_capacity - 0.5f) * 2.0f, 1.0f);
        const Color shade(static_cast<uint8_t>(17), 8, 24, static_cast<uint8_t>(warning * 160.0f));
        pVideo->Draw_Rect(nullptr, 0.75f, &shade);
    }

    if (!editor_enabled && !request && m_quicksand_submerged > 0.0f) {
        const float fraction = std::min(m_quicksand_submerged / (quicksand_air_time * air_multiplier), 1.0f);
        const Color warning(static_cast<uint8_t>(50), 12, 4, static_cast<uint8_t>(fraction * 145.0f));
        pVideo->Draw_Rect(nullptr, 0.75f, &warning);
    }

    // invincible
    if (m_invincible > 0.0f) {
        // Lemon invincibility
        if (m_invincible_lemon > 0.0f) {
            Set_Color_Combine(0, m_invincible_mod / 130, 0, GL_ADD);
        }
        // default invincible
        else {
            Set_Color(255, 255, 255, 255 - static_cast<uint8_t>(m_invincible_mod));
        }
    }
    // ghost
    if (m_ghost_time > 0.0f) {
        // ghost shadows
        m_color.alpha = 32 + static_cast<int>(m_ghost_time_mod);
        float old_posx = m_pos_x;
        float old_posy = m_pos_y;
        float old_posz = m_pos_z;

        for (unsigned int i = 0; i < 5; i++) {
            m_color.alpha -= 5;
            m_pos_x -= m_velx * 0.2f + Presentation_Random_Float(0, 1);
            m_pos_y -= m_vely * 0.2f + Presentation_Random_Float(0, 1);
            m_pos_z -= m_pos_z_delta;

            MovingSprite::Draw(request);
        }

        // set original values
        m_pos_x = old_posx;
        m_pos_y = old_posy;
        m_pos_z = old_posz;
        m_color.alpha = 48 + static_cast<int>(m_ghost_time_mod);
    }

    MovingSprite::Draw(request);

    if (m_scuba_gear && m_alex_type != ALEX_DEAD && !editor_enabled && !request) {
        const auto* image = pVideo->Get_Surface("game/items/scuba_helmet.png");
        if (image) {
            auto* helmet = new SurfaceRequest();
            image->Blit_Data(helmet);
            helmet->m_pos_x = m_col_rect.m_x + (m_col_rect.m_w - helmet->m_w) * 0.5f;
            helmet->m_pos_y = m_col_rect.m_y - 4.0f;
            helmet->m_pos_z = m_pos_z + 0.000002f;
            helmet->m_no_camera = m_no_camera;
            pRenderer->Add(helmet);
        }
    }

    if (m_invincible > 0.0f || m_ghost_time > 0.0f) {
        Set_Color(white);
    }

    if (!editor_enabled) {
        // draw debug rect
        if (game_debug) {
            // if on ground
            if (m_ground_object) {
                // create request
                RectRequest* rect_request = new RectRequest();
                // draw
                pVideo->Draw_Rect(&m_ground_object->m_col_rect, m_pos_z + 0.000009f, &grey, rect_request);
                rect_request->m_no_camera = false;
                // blending
                rect_request->m_blend_sfactor = GL_SRC_COLOR;
                rect_request->m_blend_dfactor = GL_DST_ALPHA;

                // add request
                pRenderer->Add(rect_request);
            }
        }
    }
}

void LevelPlayer::Draw_Animation(AlexType new_mtype)
{
    // already set or invalid
    if (new_mtype == m_alex_type || m_alex_type == ALEX_DEAD || new_mtype == ALEX_DEAD) {
        return;
    }

    AlexType alex_type_old = m_alex_type;
    bool parachute_old = m_parachute;

    float posx_old = m_pos_x;
    float posy_old = m_pos_y;

    // Load the starting form before calculating the animation positions.
    m_alex_type = alex_type_old;
    Parachute(parachute_old);
    Load_Images();

    // correct position for bigger alex
    if (alex_type_old == ALEX_SMALL && (new_mtype == ALEX_BIG || new_mtype == ALEX_FIRE || new_mtype == ALEX_ICE || new_mtype == ALEX_CAPE || new_mtype == ALEX_GHOST)) {
        Change_Size(-5.0f, -12.0f);
    }
    // Check clearance with the smaller collision box and keep the gravity-side edge in place.
    else if (new_mtype == ALEX_SMALL) {
        const auto previous = m_col_rect;
        m_alex_type = new_mtype;
        Parachute(false);
        Load_Images();

        float x = previous.m_x - m_col_rect.m_x + (previous.m_w - m_col_rect.m_w) * 0.5f;
        float y = previous.m_y - m_col_rect.m_y + (previous.m_h - m_col_rect.m_h) * 0.5f;
        switch (Get_Gravity_Direction()) {
        case DIR_LEFT:
            x = previous.m_x - m_col_rect.m_x;
            break;
        case DIR_RIGHT:
            x = (previous.m_x + previous.m_w) - (m_col_rect.m_x + m_col_rect.m_w);
            break;
        case DIR_UP:
            y = previous.m_y - m_col_rect.m_y;
            break;
        default:
            y = (previous.m_y + previous.m_h) - (m_col_rect.m_y + m_col_rect.m_h);
            break;
        }

        const std::unique_ptr<ObjectCollisionType> contacts(
            Collision_Check_Relative(x, y, 0.0f, 0.0f, COLLIDE_ONLY_BLOCKING));
        if (contacts->empty())
            Set_Pos(m_pos_x + x, m_pos_y + y);
        else
            Change_Size(x, y);
    }

    float posx_new = m_pos_x;
    float posy_new = m_pos_y;

    constexpr unsigned int frame_count = 5;
    for (unsigned int i = 0; i < frame_count; i++) {
        // set to current type
        if (i % 2) {
            m_alex_type = alex_type_old;
            Parachute(parachute_old);
            Load_Images();

            Set_Pos(posx_old, posy_old);
        }
        // set to new type
        else {
            m_alex_type = new_mtype;
            if (new_mtype != ALEX_CAPE) {
                Parachute(false);
            }
            Load_Images();

            // always set the ghost type to draw the ghost rect until it ends
            if (i + 1 < frame_count && alex_type_old == ALEX_GHOST) {
                m_alex_type = alex_type_old;
            }

            Set_Pos(posx_new, posy_new);
        }

        // draw
        Draw_Game();
        pVideo->Render();

        if (i + 1 < frame_count) {
            sf::sleep(sf::milliseconds(50));
        }
    }

    pFramerate->Reset();
}

unsigned int LevelPlayer::Get_Image(void) const
{
    // throwing
    if (m_throwing_counter && (m_alex_type == ALEX_FIRE || m_alex_type == ALEX_ICE) && !m_ducked_counter && (m_state == STA_FALL || m_state == STA_STAY || m_state == STA_WALK || m_state == STA_RUN || m_state == STA_JUMP)) {
        int imgnum = 0;

        if (m_throwing_counter < speedfactor_fps * 0.2f) {
            imgnum = 2;
        }

        return ALEX_IMG_THROW + imgnum;
    }

    // ducked
    if (m_ducked_counter && (m_state == STA_STAY || m_state == STA_WALK || m_state == STA_RUN || m_state == STA_JUMP || m_state == STA_FALL)) {
        return ALEX_IMG_DUCK;
    }

    // parachute
    if (m_parachute && m_state == STA_FALL) {
        return ALEX_IMG_SPECIAL_1;
    }

    if (m_state == STA_STAY || m_state == STA_WALK || (m_alex_type != ALEX_CAPE && m_state == STA_RUN)) {
        unsigned int imgnum = static_cast<unsigned int>(m_walk_count);

        for (unsigned int i = 0; i < imgnum; i++) {
            if (imgnum % 2) {
                imgnum--;
            }
        }

        return ALEX_IMG_WALK + imgnum;
    }
    else if (m_state == STA_RUN) {
        unsigned int imgnum = static_cast<unsigned int>(m_walk_count);

        for (unsigned int i = 0; i < imgnum; i++) {
            if (imgnum % 2) {
                imgnum--;
            }
        }

        return ALEX_IMG_RUN + imgnum;
    }
    else if (m_state == STA_FALL) {
        /*unsigned int imgnum = static_cast<unsigned int>(m_walk_count);

        for( unsigned int i = 0; i < imgnum; i++ )
        {
            if( imgnum % 2 )
            {
                imgnum--;
            }
        }

        return ALEX_IMG_FALL + imgnum;*/
        return ALEX_IMG_FALL;
    }
    /*else if( m_state == STAY )
    {
        return ALEX_IMG_STAND;
    }*/
    else if (m_state == STA_JUMP) {
        /*unsigned int imgnum = static_cast<unsigned int>(m_walk_count);

        for( unsigned int i = 0; i < imgnum; i++ )
        {
            if( imgnum % 2 )
            {
                imgnum--;
            }
        }

        return ALEX_IMG_JUMP + imgnum;*/
        return ALEX_IMG_JUMP;
    }
    else if (m_state == STA_FLY) {
        unsigned int imgnum = static_cast<unsigned int>(m_walk_count);

        for (unsigned int i = 0; i < imgnum; i++) {
            if (imgnum % 2) {
                imgnum--;
            }
        }

        return ALEX_IMG_FLY + imgnum;
    }
    else if (m_state == STA_CLIMB) {
        if (m_walk_count > 4) {
            return ALEX_IMG_CLIMB;
        }
        else {
            return ALEX_IMG_CLIMB + 1;
        }
    }

    return ALEX_IMG_STAND;
}

void LevelPlayer::Load_Images(void)
{
    // not valid
    if (m_alex_type == ALEX_DEAD) {
        return;
    }

    Clear_Images();

    // special alex images state
    std::string special_state;
    // if holding item
    if (m_active_object) {
        special_state = "_holding";
    }

    if (m_alex_type == ALEX_SMALL) {
        /********************* Small **************************/
        // standing
        Add_Image(pVideo->Get_Surface("alex/small/stand_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/small/stand_right" + special_state + ".png"));
        // walking
        Add_Image(pVideo->Get_Surface("alex/small/walk_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/small/walk_right_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/small/walk_left_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/small/walk_right_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/small/walk_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/small/walk_right_1" + special_state + ".png"));
        // running
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        // falling
        Add_Image(pVideo->Get_Surface("alex/small/fall_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/small/fall_right" + special_state + ".png"));
        // jumping
        Add_Image(pVideo->Get_Surface("alex/small/jump_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/small/jump_right" + special_state + ".png"));
        // dead
        Add_Image(pVideo->Get_Surface("alex/small/dead_left.png"));
        Add_Image(pVideo->Get_Surface("alex/small/dead_right.png"));
        // ducked
        Add_Image(pVideo->Get_Surface("alex/small/duck_left.png"));
        Add_Image(pVideo->Get_Surface("alex/small/duck_right.png"));
        // climbing
        Add_Image(pVideo->Get_Surface("alex/small/climb_left.png"));
        Add_Image(pVideo->Get_Surface("alex/small/climb_right.png"));
        /****************************************************/
    }
    else if (m_alex_type == ALEX_BIG) {
        /********************* Big ****************************/
        // standing
        Add_Image(pVideo->Get_Surface("alex/big/stand_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/big/stand_right" + special_state + ".png"));
        // walking
        Add_Image(pVideo->Get_Surface("alex/big/walk_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/big/walk_right_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/big/walk_left_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/big/walk_right_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/big/walk_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/big/walk_right_1" + special_state + ".png"));
        // running
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        // falling
        Add_Image(pVideo->Get_Surface("alex/big/fall_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/big/fall_right" + special_state + ".png"));
        // jumping
        Add_Image(pVideo->Get_Surface("alex/big/jump_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/big/jump_right" + special_state + ".png"));
        // dead
        Add_Image(pVideo->Get_Surface("alex/small/dead_left.png"));
        Add_Image(pVideo->Get_Surface("alex/small/dead_right.png"));
        // ducked
        Add_Image(pVideo->Get_Surface("alex/big/duck_left.png"));
        Add_Image(pVideo->Get_Surface("alex/big/duck_right.png"));
        // climbing
        Add_Image(pVideo->Get_Surface("alex/big/climb_left.png"));
        Add_Image(pVideo->Get_Surface("alex/big/climb_right.png"));
        // throwing
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        /****************************************************/
    }
    else if (m_alex_type == ALEX_FIRE) {
        /********************* Fire **************************/
        // standing
        Add_Image(pVideo->Get_Surface("alex/fire/stand_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/fire/stand_right" + special_state + ".png"));
        // walking
        Add_Image(pVideo->Get_Surface("alex/fire/walk_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/fire/walk_right_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/fire/walk_left_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/fire/walk_right_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/fire/walk_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/fire/walk_right_1" + special_state + ".png"));
        // running
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        // falling
        Add_Image(pVideo->Get_Surface("alex/fire/fall_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/fire/fall_right" + special_state + ".png"));
        // jumping
        Add_Image(pVideo->Get_Surface("alex/fire/jump_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/fire/jump_right" + special_state + ".png"));
        // dead
        Add_Image(pVideo->Get_Surface("alex/small/dead_left.png"));
        Add_Image(pVideo->Get_Surface("alex/small/dead_right.png"));
        // ducked
        Add_Image(pVideo->Get_Surface("alex/fire/duck_left.png"));
        Add_Image(pVideo->Get_Surface("alex/fire/duck_right.png"));
        // climbing
        Add_Image(pVideo->Get_Surface("alex/fire/climb_left.png"));
        Add_Image(pVideo->Get_Surface("alex/fire/climb_right.png"));
        // throwing
        Add_Image(pVideo->Get_Surface("alex/fire/throw_left_1.png"));
        Add_Image(pVideo->Get_Surface("alex/fire/throw_right_1.png"));
        Add_Image(pVideo->Get_Surface("alex/fire/throw_left_2.png"));
        Add_Image(pVideo->Get_Surface("alex/fire/throw_right_2.png"));
        /****************************************************/
    }
    else if (m_alex_type == ALEX_ICE) {
        /********************* Ice **************************/
        // standing
        Add_Image(pVideo->Get_Surface("alex/ice/stand_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ice/stand_right" + special_state + ".png"));
        // walking
        Add_Image(pVideo->Get_Surface("alex/ice/walk_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ice/walk_right_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ice/walk_left_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ice/walk_right_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ice/walk_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ice/walk_right_1" + special_state + ".png"));
        // running
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        // falling
        Add_Image(pVideo->Get_Surface("alex/ice/fall_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ice/fall_right" + special_state + ".png"));
        // jumping
        Add_Image(pVideo->Get_Surface("alex/ice/jump_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ice/jump_right" + special_state + ".png"));
        // dead
        Add_Image(pVideo->Get_Surface("alex/small/dead_left.png"));
        Add_Image(pVideo->Get_Surface("alex/small/dead_right.png"));
        // ducked
        Add_Image(pVideo->Get_Surface("alex/ice/duck_left.png"));
        Add_Image(pVideo->Get_Surface("alex/ice/duck_right.png"));
        // climbing
        Add_Image(pVideo->Get_Surface("alex/ice/climb_left.png"));
        Add_Image(pVideo->Get_Surface("alex/ice/climb_right.png"));
        // throwing
        Add_Image(pVideo->Get_Surface("alex/ice/throw_left_1.png"));
        Add_Image(pVideo->Get_Surface("alex/ice/throw_right_1.png"));
        Add_Image(pVideo->Get_Surface("alex/ice/throw_left_2.png"));
        Add_Image(pVideo->Get_Surface("alex/ice/throw_right_2.png"));
        /****************************************************/
    }
    else if (m_alex_type == ALEX_CAPE) {
        /********************* Cape **************************/
        // standing
        Add_Image(pVideo->Get_Surface("alex/flying/left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/flying/right" + special_state + ".png"));
        // walking
        Add_Image(pVideo->Get_Surface("alex/flying/walk_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/flying/walk_right_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/flying/walk_left_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/flying/walk_right_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/flying/walk_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/flying/walk_right_1" + special_state + ".png"));
        // running
        Add_Image(pVideo->Get_Surface("alex/flying/run_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/flying/run_right_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/flying/run_left_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/flying/run_right_2" + special_state + ".png"));
        // falling
        Add_Image(pVideo->Get_Surface("alex/flying/fall_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/flying/fall_right" + special_state + ".png"));
        // jumping
        Add_Image(pVideo->Get_Surface("alex/flying/jump_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/flying/jump_right" + special_state + ".png"));
        // dead
        Add_Image(pVideo->Get_Surface("alex/small/dead_left.png"));
        Add_Image(pVideo->Get_Surface("alex/small/dead_right.png"));
        // ducked
        Add_Image(pVideo->Get_Surface("alex/flying/duck_left.png"));
        Add_Image(pVideo->Get_Surface("alex/flying/duck_right.png"));
        // climbing
        Add_Image(pVideo->Get_Surface("alex/flying/climb_left.png"));
        Add_Image(pVideo->Get_Surface("alex/flying/climb_right.png"));
        // throwing
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        // flying
        Add_Image(pVideo->Get_Surface("alex/flying/fly_left_1.png"));
        Add_Image(pVideo->Get_Surface("alex/flying/fly_right_1.png"));
        Add_Image(pVideo->Get_Surface("alex/flying/fly_left_2.png"));
        Add_Image(pVideo->Get_Surface("alex/flying/fly_right_2.png"));
        Add_Image(pVideo->Get_Surface("alex/flying/fly_left_3.png"));
        Add_Image(pVideo->Get_Surface("alex/flying/fly_right_3.png"));
        Add_Image(pVideo->Get_Surface("alex/flying/fly_left_4.png"));
        Add_Image(pVideo->Get_Surface("alex/flying/fly_right_4.png"));
        // slow fall/parachute
        Add_Image(pVideo->Get_Surface("alex/flying/slow_fall_left.png"));
        Add_Image(pVideo->Get_Surface("alex/flying/slow_fall_right.png"));
        /****************************************************/
    }
    else if (m_alex_type == ALEX_GHOST) {
        /********************* Ghost **************************/
        // standing
        Add_Image(pVideo->Get_Surface("alex/ghost/stand_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ghost/stand_right" + special_state + ".png"));
        // walking
        Add_Image(pVideo->Get_Surface("alex/ghost/walk_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ghost/walk_right_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ghost/walk_left_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ghost/walk_right_2" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ghost/walk_left_1" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ghost/walk_right_1" + special_state + ".png"));
        // running
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        // falling
        Add_Image(pVideo->Get_Surface("alex/ghost/fall_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ghost/fall_right" + special_state + ".png"));
        // jumping
        Add_Image(pVideo->Get_Surface("alex/ghost/jump_left" + special_state + ".png"));
        Add_Image(pVideo->Get_Surface("alex/ghost/jump_right" + special_state + ".png"));
        // dead
        Add_Image(pVideo->Get_Surface("alex/small/dead_left.png"));
        Add_Image(pVideo->Get_Surface("alex/small/dead_right.png"));
        // ducked
        Add_Image(pVideo->Get_Surface("alex/ghost/duck_left.png"));
        Add_Image(pVideo->Get_Surface("alex/ghost/duck_right.png"));
        // climbing
        Add_Image(pVideo->Get_Surface("alex/ghost/climb_left.png"));
        Add_Image(pVideo->Get_Surface("alex/ghost/climb_right.png"));
        // throwing
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        Add_Image(NULL);
        /****************************************************/
    }

    // set image
    Set_Image_Num(Get_Image() + m_direction);
}

void LevelPlayer::Get_Item(SpriteType item_type, bool force /* = false */)
{
    AlexType current_alex_type;
    bool use_temp_power;
    const bool owns_reserve = this == pLevel_Player;
    const auto store_item = [&](SpriteType type) {
        if (owns_reserve)
            gp_hud->Set_Item(type);
        else if (Is_Local_Partner())
            Set_Local_Reserve(type);
    };

    // use original type
    if (m_alex_type == ALEX_GHOST) {
        current_alex_type = m_alex_type_temp_power;
        use_temp_power = true;
    }
    // already using original type
    else {
        current_alex_type = m_alex_type;
        use_temp_power = false;
    }

    // Default Mushroom
    if (item_type == TYPE_BERRY_GROWTH) {
        if ((current_alex_type == ALEX_SMALL || force) && Change_Size(-5, -12, true)) {
            // change to big
            if (current_alex_type == ALEX_SMALL) {
                // set type
                Set_Type(ALEX_BIG, true, true, use_temp_power);
            }
            // move item to itembox
            else if (current_alex_type == ALEX_BIG) {
                // item to itembox
                store_item(TYPE_BERRY_GROWTH);
            }
            // change to big
            else if (current_alex_type == ALEX_FIRE) {
                // set type
                Set_Type(ALEX_BIG, false, true, use_temp_power);
                // old item to itembox
                store_item(TYPE_FIREPLANT);
            }
        }
        // move item to itembox
        else {
            store_item(TYPE_BERRY_GROWTH);
        }
    }
    // Fireplant
    else if (item_type == TYPE_FIREPLANT) {
        if (((current_alex_type == ALEX_SMALL || force) && Change_Size(-5, -12, true)) ||
                (current_alex_type == ALEX_BIG || current_alex_type == ALEX_ICE || force)) {
            // move item to itembox
            if (current_alex_type == ALEX_FIRE) {
                // move item to itembox
                store_item(TYPE_FIREPLANT);
            }
            // change to fire
            else {
                // set type
                Set_Type(ALEX_FIRE, true, true, use_temp_power);
            }
        }
        // fire explosion
        else if (owns_reserve && current_alex_type == ALEX_FIRE && gp_hud->Get_Item() == TYPE_FIREPLANT) {
            unsigned int ball_amount = 10;

            // Add another ball during lemon invincibility
            if (m_invincible_lemon) {
                ball_amount = 20;
            }

            Ball_Add(FIREBALL_EXPLOSION, 180, ball_amount);
            gp_hud->Add_Points(1000, m_pos_x + (m_col_rect.m_w / 2), m_pos_y + 2);
        }
        // move item to itembox
        else {
            store_item(TYPE_FIREPLANT);
        }
    }
    // Blue Mushroom
    else if (item_type == TYPE_BERRY_ICE) {
        if (((current_alex_type == ALEX_SMALL || force) && Change_Size(-5, -20, true)) ||
                ((current_alex_type == ALEX_BIG || current_alex_type == ALEX_FIRE || force))) {
            // move item to itembox
            if (current_alex_type == ALEX_ICE) {
                // move item to itembox
                store_item(TYPE_BERRY_ICE);
            }
            // change to ice
            else {
                // set type
                Set_Type(ALEX_ICE, true, true, use_temp_power);
            }
        }
        // ice explosion
        else if (owns_reserve && current_alex_type == ALEX_ICE && gp_hud->Get_Item() == TYPE_BERRY_ICE) {
            unsigned int ball_amount = 10;

            // Add another ball during lemon invincibility
            if (m_invincible_lemon) {
                ball_amount = 20;
            }

            Ball_Add(ICEBALL_EXPLOSION, 180, ball_amount);
            gp_hud->Add_Points(1000, m_pos_x + (m_col_rect.m_w / 2), m_pos_y + 2);
        }
        // move item to itembox
        else {
            store_item(TYPE_BERRY_ICE);
        }
    }
    // Ghost Mushroom
    else if (item_type == TYPE_BERRY_GHOST) {
        if (((m_alex_type == ALEX_SMALL || force) && Change_Size(-5, -20, true)) ||
                m_alex_type != ALEX_SMALL) {
            // set back ghost time
            if (m_alex_type == ALEX_GHOST) {
                m_ghost_time = speedfactor_fps * 10;
                m_ghost_time_mod = 0;
            }
            // change to ghost
            else {
                // set type
                Set_Type(ALEX_GHOST, true, true);
            }
        }
        // move item to itembox
        else {
            store_item(TYPE_BERRY_GHOST);
        }
    }
    // Mushroom 1-UP
    else if (item_type == TYPE_BERRY_LIFE) {
        pAudio->Play_Sound("item/live_up.ogg", RID_1UP_MUSHROOM);
        gp_hud->Add_Lives(1);
    }
    // Mushroom Poison
    else if (item_type == TYPE_BERRY_POISON) {
        DownGrade_Player();
    }
    // Cookie
    else if (item_type == TYPE_COOKIE) {
        pAudio->Play_Sound("item/moon.ogg", RID_COOKIE);
        gp_hud->Add_Lives(3);
    }
    // Lemon
    else if (item_type == TYPE_LEMON) {
        auto* level = m_sprite_manager ? m_sprite_manager->Get_Owning_Level() : nullptr;
        if (level && level == pActive_Level) {
            pAudio->Play_Music("game/star.ogg", false, true, 500);
            level->Play_Music(false);
        }
        gp_hud->Add_Points(1000, m_pos_x + (m_col_rect.m_w / 2), m_pos_y + 2);
        m_invincible = speedfactor_fps * 16.0f;
        m_invincible_lemon = speedfactor_fps * 15.0f;
    }
}

void LevelPlayer::Carry_Shell(Army& shell)
{
    shell.Set_Shell_Player(*this);
    pAudio->Play_Sound("player/pickup_item.wav");

    m_active_object = &shell;
    shell.m_massive_type = MASS_PASSIVE;
    shell.m_state = STA_OBJ_LINKED;
    shell.Update_Valid_Update();
    shell.Reset_On_Ground();
    shell.m_velx = 0.0f;
    shell.m_vely = 0.0f;

    // Clear the shell's standing and player counters.
    shell.m_counter = 0.0f;
    shell.m_player_counter = 0.0f;
    shell.Set_Image_Num(5 + 5);

    // Load holding images.
    Load_Images();
}

float LevelPlayer::Get_Vel_Modifier(void) const
{
    float vel_mod = 1.0f;

    // if running key is pressed or always run
    const auto& replay = Get_Level_Replay();
    const bool always_run = replay.Playing() ? replay.Always_Run() : pPreferences->m_always_run;
    if (always_run || Is_Control_Held(INP_ACTION)) {
        vel_mod = 1.5f;
    }

    if (m_invincible_lemon > 0.0f) {
        vel_mod *= 1.2f;
    }

    if (m_state == STA_RUN) {
        vel_mod *= 1.2f;
    }

    return vel_mod;
}

void LevelPlayer::Action_Jump(bool enemy_jump /* = false */)
{
    const auto gravity = Get_Gravity_Direction();
    if (!m_swimming && gravity != DIR_DOWN) {
        if ((!m_ground_object && !enemy_jump) || m_state == STA_OBJ_LINKED || m_alex_type == ALEX_DEAD)
            return;
        const float impulse = enemy_jump ? 13.0f : 17.0f;
        if (gravity == DIR_UP)
            m_vely = impulse;
        else
            m_velx = gravity == DIR_LEFT ? impulse : -impulse;
        Set_Moving_State(STA_JUMP);
        if (!enemy_jump)
            pAudio->Play_Sound(m_alex_type == ALEX_SMALL ? "player/jump_small.ogg" : "player/jump_big.ogg", RID_ALEX_JUMP);
        Scripting::JumpEvent evt;
        evt.Fire(*this);
        return;
    }
    if (m_swimming) {
        m_vely = std::min(m_vely, -6.0f);
        return;
    }
    if (m_ducked_counter) {
        // power jump
        if (m_ducked_counter > power_jump_delta) {
            m_force_jump = true;
            m_next_jump_power += 2.0f;
            m_next_jump_accel += 0.2f;
        }
        // stop ducking after setting power jump
        Stop_Ducking();
    }

    // enemy jump
    if (enemy_jump) {
        Rumble_Controller(8000, 16000, 55);
        m_force_jump = true;
        m_next_jump_sound = false;
        m_next_jump_power += 1.0f;
        m_next_jump_accel += 0.1f;
    }

    // start keytime
    Start_Jump_Keytime();

    // check if starting a jump is possible
    Update_Jump_Keytime();
}

void LevelPlayer::Block_Overlapping_Warp_Exits()
{
    Clear_Blocked_Warp_Exits();
    for (const Sprite* sprite : m_sprite_manager->objects) {
        const auto* exit = dynamic_cast<const LevelExit*>(sprite);
        if (exit && exit->m_exit_type == LEVEL_EXIT_WARP && !exit->m_auto_destroy &&
            m_col_rect.Intersects(exit->m_col_rect)) {
            m_blocked_warp_exits.emplace_back(exit->m_uid, exit);
        }
    }
}

void LevelPlayer::Update_Blocked_Warp_Exits()
{
    const auto left_exit = [this](const auto& blocked) {
        const Sprite* sprite = m_sprite_manager->Get_by_UID(blocked.first);
        return !sprite || sprite != blocked.second || sprite->m_auto_destroy ||
            !m_col_rect.Intersects(sprite->m_col_rect);
    };
    m_blocked_warp_exits.erase(std::remove_if(m_blocked_warp_exits.begin(),
        m_blocked_warp_exits.end(), left_exit), m_blocked_warp_exits.end());
}

std::vector<int> LevelPlayer::Capture_Blocked_Warp_Exits()
{
    Update_Blocked_Warp_Exits();
    std::vector<int> uids;
    uids.reserve(m_blocked_warp_exits.size());
    for (const auto& blocked : m_blocked_warp_exits)
        uids.push_back(blocked.first);
    return uids;
}

void LevelPlayer::Restore_Blocked_Warp_Exits(const std::vector<int>& uids)
{
    // Match only live warp exits that still overlap the restored player.
    Block_Overlapping_Warp_Exits();
    m_blocked_warp_exits.erase(std::remove_if(m_blocked_warp_exits.begin(),
        m_blocked_warp_exits.end(), [&uids](const auto& blocked) {
            return std::find(uids.begin(), uids.end(), blocked.first) == uids.end();
        }), m_blocked_warp_exits.end());
}

bool LevelPlayer::Try_Activate_Level_Exit(ObjectDirection direction)
{
    // Level transitions currently move the primary player and the shared camera together.
    if (this != pLevel_Player || Get_Warping())
        return false;

    Update_Blocked_Warp_Exits();
    for (Sprite* obj : m_sprite_manager->objects) {
        if (obj->m_auto_destroy || !m_col_rect.Intersects(obj->m_col_rect))
            continue;

        auto* level_exit = dynamic_cast<LevelExit*>(obj);
        if (!level_exit)
            continue;
        if (level_exit->m_exit_type == LEVEL_EXIT_WARP &&
            std::find(m_blocked_warp_exits.begin(), m_blocked_warp_exits.end(),
                std::pair<int, const Sprite*>(level_exit->m_uid, level_exit)) != m_blocked_warp_exits.end()) {
            continue;
        }
        if (level_exit->m_direction != direction) {
            continue;
        }

        bool can_activate = false;
        if (level_exit->m_exit_type == LEVEL_EXIT_BEAM || level_exit->m_exit_type == LEVEL_EXIT_TELEPORT) {
            can_activate = direction == DIR_LEFT || direction == DIR_RIGHT || m_ground_object;
        }
        else if (level_exit->m_exit_type == LEVEL_EXIT_WARP) {
            switch (direction) {
            case DIR_UP: can_activate = m_vely <= 0; break;
            case DIR_DOWN: can_activate = m_ground_object != nullptr; break;
            case DIR_LEFT: can_activate = m_velx >= 0; break;
            case DIR_RIGHT: can_activate = m_velx <= 0; break;
            default: break;
            }
        }

        if (can_activate) {
            Game_Action = GA_ACTIVATE_LEVEL_EXIT;
            Game_Action_Level_Exit = level_exit->Get_Activation_Handle();
            if (level_exit->m_dest_level.empty() && level_exit->m_dest_entry.empty()) {
                Game_Action_Data_Start.add("music_fadeout", "1000");
            }
            return true;
        }
    }

    return false;
}

void LevelPlayer::Request_Rescue_Item()
{
    if (Is_Local_Partner() && Game_Mode == MODE_LEVEL && Get_Local_Reserve() != TYPE_UNDEFINED) {
        const auto item = Get_Local_Reserve();
        Set_Local_Reserve(TYPE_UNDEFINED);
        Get_Item(item, true);
        return;
    }
    // The reserve belongs to the primary player's HUD and drops into that player's scene.
    if (this != pLevel_Player || Game_Mode != MODE_LEVEL || !m_sprite_manager || !pActive_Camera)
        return;

    const auto type = gp_hud->Get_Item();
    if (type == TYPE_UNDEFINED)
        return;

    auto item = std::make_unique<RescueItem>(m_sprite_manager);
    item->Set_Item_Type(type);
    const auto view = pActive_Camera->Get_View_Rect();
    item->Set_Pos(view.m_x + (view.m_w - item->m_rect.m_w) * 0.5f, view.m_y);
    m_sprite_manager->Add(item.get());
    item.release();

    pAudio->Play_Sound("itembox_get.ogg");
    gp_hud->Reset_Item();
}

void LevelPlayer::Action_Interact(InputIdentifier key_type)
{
    if (key_type == INP_UP) {
        if (Try_Activate_Level_Exit(DIR_UP) || Get_Gravity_Direction() != DIR_DOWN) {
            return;
        }

        for (Sprite* obj : m_sprite_manager->objects) {
            if (obj->m_massive_type == MASS_CLIMBABLE && !obj->m_auto_destroy && m_col_rect.Intersects(obj->m_col_rect)) {
                Start_Climbing();
            }
        }
    }
    else if (key_type == INP_DOWN) {
        if (Try_Activate_Level_Exit(DIR_DOWN) || Get_Gravity_Direction() != DIR_DOWN) {
            return;
        }

        // ducking / falling
        if (m_state != STA_FLY) {
            if (m_ground_object) {
                if (m_ground_object->m_massive_type == MASS_MASSIVE) {
                    Start_Ducking();
                }
                else if (m_ground_object->m_massive_type == MASS_HALFMASSIVE) {
                    Start_Falling();
                }
            }
        }
    }
    // Left
    else if (key_type == INP_LEFT) {
        if (Try_Activate_Level_Exit(DIR_LEFT)) {
            return;
        }

        // direction
        if (m_state != STA_FLY) {
            if (m_direction != DIR_LEFT) {
                // play stop sound if already running
                if (m_velx > 12.0f && m_ground_object) {
                    pAudio->Play_Sound("player/run_stop.ogg", RID_ALEX_STOP);
                }

                m_direction = DIR_LEFT;
            }
        }
    }
    // Right
    else if (key_type == INP_RIGHT) {
        if (Try_Activate_Level_Exit(DIR_RIGHT)) {
            return;
        }

        // direction
        if (m_state != STA_FLY) {
            if (m_direction != DIR_RIGHT) {
                // play stop sound if already running
                if (m_velx < -12.0f && m_ground_object) {
                    pAudio->Play_Sound("player/run_stop.ogg", RID_ALEX_STOP);
                }

                m_direction = DIR_RIGHT;
            }
        }
    }
    else if (key_type == INP_ACTION && m_active && m_alex_type != ALEX_DEAD && !Get_Warping()) {
        if (Is_Control_Held(INP_DOWN) && Give_Local_Key())
            return;
        constexpr float reach = 28.0f;
        const GLRect nearby(m_col_rect.m_x - reach, m_col_rect.m_y - reach,
            m_col_rect.m_w + 2.0f * reach, m_col_rect.m_h + 2.0f * reach);
        SpriteList candidates;
        m_sprite_manager->Get_Colliding_Objects(candidates, nearby, false, this);

        NPC* nearest = nullptr;
        float best_distance = 0.0f;
        const float center_x = m_col_rect.m_x + m_col_rect.m_w * 0.5f;
        const float center_y = m_col_rect.m_y + m_col_rect.m_h * 0.5f;
        for (auto* candidate : candidates) {
            auto* npc = dynamic_cast<NPC*>(candidate);
            if (!npc || !npc->m_active || !npc->Has_Text())
                continue;
            const float dx = npc->m_col_rect.m_x + npc->m_col_rect.m_w * 0.5f - center_x;
            const float dy = npc->m_col_rect.m_y + npc->m_col_rect.m_h * 0.5f - center_y;
            const float distance = dx * dx + dy * dy;
            if (!nearest || distance < best_distance) {
                best_distance = distance;
                nearest = npc;
            }
        }
        if (nearest)
            nearest->Speak();
    }
    // Shoot
    else if (key_type == INP_SHOOT) {
        Action_Shoot();
    }
    // Jump
    else if (key_type == INP_JUMP) {
        Action_Jump();
    }
    // Request Item
    else if (key_type == INP_ITEM) {
        Request_Rescue_Item();
    }
    // Exit
    else if (key_type == INP_EXIT && this == pLevel_Player) {
        Game_Action = GA_ENTER_MENU;
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(MODE_LEVEL));

        if (Game_Mode_Type == MODE_TYPE_LEVEL_CUSTOM) {
            Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_START));
            Game_Action_Data_Middle.add("menu_start_current_level", path_to_utf8(pActive_Level->Get_Filename()));
        }
        else {
            Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_MAIN));
        }
    }
}

void LevelPlayer::Action_Shoot(void)
{
    // add fire or ice-ball
    BallEffect ball_type = FIREBALL_DEFAULT;
    // if ice alex
    if (m_alex_type == ALEX_ICE || m_alex_type_temp_power == ALEX_ICE) {
        ball_type = ICEBALL_DEFAULT;
    }

    unsigned int ball_amount = 1;

    // Add another ball during lemon invincibility
    if (m_invincible_lemon) {
        ball_amount = 2;
    }

    // if added ball
    if (Ball_Add(ball_type, -1, ball_amount)) {
        m_shoot_counter = speedfactor_fps;
        m_throwing_counter = speedfactor_fps * 0.3f;

        // Issue shoot event
        Scripting::ShootEvent evt(ball_type == ICEBALL_DEFAULT ? "ice" : "fire");
        evt.Fire(*this);
    }

}

void LevelPlayer::Action_Stop_Jump(void)
{
    Stop_Flying();
    m_up_key_time = 0;
}

void LevelPlayer::Action_Stop_Interact(InputIdentifier key_type)
{
    // Action
    if (key_type == INP_ACTION) {
        Release_Item();
    }
    // Down
    else if (key_type == INP_DOWN) {
        Stop_Ducking();
    }
    // Left
    else if (key_type == INP_LEFT) {
        // if key in opposite direction is still pressed only change direction
        if (Is_Control_Held(INP_RIGHT)) {
            m_direction = DIR_RIGHT;
        }
        else {
            Hold();
        }
    }
    // Right
    else if (key_type == INP_RIGHT) {
        // if key in opposite direction is still pressed only change direction
        if (Is_Control_Held(INP_LEFT)) {
            m_direction = DIR_LEFT;
        }
        else {
            Hold();
        }
    }
    // Jump
    else if (key_type == INP_JUMP) {
        Action_Stop_Jump();
    }
    // Shoot
    else if (key_type == INP_SHOOT) {
        Action_Stop_Shoot();
    }
}

void LevelPlayer::Action_Stop_Shoot(void)
{
    // nothing
}

bool LevelPlayer::Ball_Add(BallEffect effect_type /* = FIREBALL_DEFAULT */, float ball_start_angle /* = -1 */, unsigned int amount /* = 0 */) const
{
    if ((m_alex_type != ALEX_FIRE && m_alex_type_temp_power != ALEX_FIRE && m_alex_type != ALEX_ICE && m_alex_type_temp_power != ALEX_ICE) || m_ducked_counter) {
        return false;
    }

    if (amount == 0) {
        amount = 1;
    }

    // default fire/ice-ball
    if (effect_type == FIREBALL_DEFAULT || effect_type == ICEBALL_DEFAULT) {
        // if time not passed between last shot
        if ((effect_type == FIREBALL_DEFAULT || effect_type == ICEBALL_DEFAULT) && m_shoot_counter > 0.0f) {
            return false;
        }

        // position
        float ball_posx = m_pos_x;
        // horizontal speed
        float ball_vel_x = 17;

        if (effect_type == ICEBALL_DEFAULT) {
            // iceball has slow horizontal speed
            ball_vel_x = 12;

            // sound
            pAudio->Play_Sound("item/iceball.wav", RID_ALEX_BALL);
        }
        // fireball
        else {
            // sound
            pAudio->Play_Sound("item/fireball.ogg", RID_ALEX_BALL);
        }

        if (m_direction == DIR_LEFT) {
            ball_posx += 8;
            // change velocity direction
            ball_vel_x *= -1;
        }
        else {
            ball_posx += 20;
        }

        for (unsigned int i = 0; i < amount; i++) {
            // add ball
            Ball* ball = new Ball(m_sprite_manager);
            ball->Set_Pos(ball_posx, m_rect.m_y + (m_rect.m_h * 0.7f) - 20, true);
            ball->Set_Player_Origin(m_projectile_owner);
            ball->Set_Ball_Type(effect_type);
            m_sprite_manager->Add(ball);

            // set speed
            if (ball_start_angle >= 0) {
                ball->Set_Velocity_From_Angle(ball_start_angle, ball_vel_x);
                if (ball->m_velx > 0.0f) {
                    ball->m_direction = DIR_RIGHT;
                }
                else {
                    ball->m_direction = DIR_LEFT;
                }

                ball_start_angle += 20;
            }
            else {
                ball->Set_Velocity(ball_vel_x, -2.0f - static_cast<float>(i * 4));
            }
        }
    }
    // half circle fire/ice-ball explosion
    else if (effect_type == FIREBALL_EXPLOSION || effect_type == ICEBALL_EXPLOSION) {
        // start angle
        float ball_angle = 180;

        if (ball_start_angle >= 0) {
            ball_angle = ball_start_angle;
        }

        for (unsigned int i = 0; i < amount; i++) {
            // 10 * 18 = 180 degrees
            ball_angle += 180.0f / amount;

            // add ball
            Ball* ball = new Ball(m_sprite_manager);
            ball->Set_Pos(m_pos_x + m_col_rect.m_w / 2, m_pos_y + m_col_rect.m_h / 2, true);
            ball->Set_Player_Origin(m_projectile_owner);
            ball->Set_Ball_Type(effect_type);
            ball->Set_Velocity_From_Angle(ball_angle, 15);
            if (ball->m_velx > 0.0f) {
                ball->m_direction = DIR_RIGHT;
            }
            else {
                ball->m_direction = DIR_LEFT;
            }

            ball->Col_Move(ball->m_velx * 2, ball->m_vely * 2, true);
            m_sprite_manager->Add(ball);
        }

        // explosion animation and sound
        if (effect_type == FIREBALL_EXPLOSION) {
            auto anim = std::make_unique<AnimationFireball>(
                m_sprite_manager, m_pos_x + (m_col_rect.m_w / 2), m_pos_y + (m_col_rect.m_h / 3), 10);
            anim->Set_Fading_Speed(0.3f);
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(anim));

            pAudio->Play_Sound("item/fireball_explosion.wav", RID_ALEX_BALL);
        }
        else {
            // create animation
            auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
            anim->Set_Pos(m_pos_x + (m_col_rect.m_w * 0.5f), m_pos_y + (m_col_rect.m_h * 0.5f));
            anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
            anim->Set_Quota(10);
            anim->Set_Time_to_Live(1.5f);
            anim->Set_Pos_Z(m_pos_z + 0.0001f);
            anim->Set_Color(Color(static_cast<uint8_t>(50), 50, 250));
            anim->Set_Blending(BLEND_ADD);
            anim->Set_Speed(0.8f, 0.7f);
            anim->Set_Scale(0.4f, 0.2f);
            anim->Emit();
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(anim));

            pAudio->Play_Sound("item/iceball_explosion.wav", RID_ALEX_BALL);
        }
    }
    // unknown type
    else {
        return false;
    }

    return true;
}

LevelPlayer* LevelPlayer::Find_Projectile_Player(const SpriteManager* scene, const Ball::PlayerOwnerRef& owner)
{
    if (!scene)
        return nullptr;

    const auto identity = owner ? owner->lock() : nullptr;
    if (owner && !identity)
        return nullptr;
    const auto belongs_to = [&](const LevelPlayer* player) {
        return player && player->m_sprite_manager == scene && !player->m_auto_destroy &&
            (!identity || player->m_projectile_owner == identity);
    };

    // Untagged player projectiles retain the original primary-player credit.
    if (belongs_to(pLevel_Player))
        return pLevel_Player;
    if (!identity)
        return nullptr;
    if (auto* player = dynamic_cast<LevelPlayer*>(scene->Get_Scene_Player()); belongs_to(player))
        return player;

    for (auto* object : scene->objects) {
        if (object->m_sprite_array != ARRAY_PLAYER)
            continue;
        if (auto* player = dynamic_cast<LevelPlayer*>(object); belongs_to(player))
            return player;
    }
    return nullptr;
}

void LevelPlayer::Save_Projectile_Owner(xmlpp::Element* element, const char* property,
                                        const SpriteManager* scene, const Ball::PlayerOwnerRef& owner)
{
    if (!owner)
        return;

    const auto* player = Find_Projectile_Player(scene, owner);
    Add_Property(element, property, Glib::ustring(player && player == pLevel_Player ? "primary" : "unavailable"));
}

Ball::PlayerOwnerRef LevelPlayer::Load_Projectile_Owner(SaveLevelObject& save_object, const char* property)
{
    if (!save_object.exists(property))
        return std::nullopt;
    if (save_object.Get_Value(property) == "primary" && pLevel_Player)
        return std::weak_ptr<const Ball::PlayerOwner>{pLevel_Player->m_projectile_owner};

    // Additional players are not restored by the save. An expired token
    // preserves their lack of credit rather than falling back to the primary.
    return std::weak_ptr<const Ball::PlayerOwner>{};
}

void LevelPlayer::Ball_Clear(void) const
{
    if (!m_sprite_manager)
        return;

    // Unowned player projectiles in old content still belong to the primary player's cleanup.
    for (auto* object : m_sprite_manager->objects) {
        if (auto* ball = dynamic_cast<Ball*>(object);
            ball && ball->Belongs_To_Player(m_projectile_owner, this == pLevel_Player))
            ball->Destroy();
    }
}

void LevelPlayer::Add_Kill_Multiplier(void)
{
    m_kill_multiplier += 0.1f;

    // give lives after 10 continuous kills
    if (m_kill_multiplier >= 2) {
        // only every fifth kill
        if (static_cast<int>(m_kill_multiplier * 10) % 5 == 0) {
            // add 1 live
            gp_hud->Add_Jewels(100, this);
        }
    }

    m_last_kill_counter = 0;
}

void LevelPlayer::Update_Kill_Multiplier(void)
{
    m_last_kill_counter += pFramerate->m_speed_factor;

    if (m_kill_multiplier > 1) {
        // if longer than a second reset the multiplier
        if (m_last_kill_counter > speedfactor_fps) {
            m_kill_multiplier = 1;
        }
    }
}

// These pickups receive contact from the player. Animated jewels handle their own contacts.
static bool Is_Player_Contact_Pickup(const Sprite& object)
{
    return dynamic_cast<const FirePlant*>(&object) ||
        dynamic_cast<const Cookie*>(&object) || typeid(object) == typeid(Jewel);
}

CollisionValidType LevelPlayer::Validate_Collision(Sprite* obj)
{
    // Dead players ignore contacts. Living players can pass through each other.
    if (m_alex_type == ALEX_DEAD || dynamic_cast<const LevelPlayer*>(obj)) {
        return COL_VTYPE_NOT_VALID;
    }

    if (const auto* fish = dynamic_cast<const Snappy*>(obj)) {
        return Is_Swimming() && fish->In_Water() && !fish->m_dead
            ? COL_VTYPE_INTERNAL : COL_VTYPE_NOT_VALID;
    }

    if (const auto* wraith = dynamic_cast<const Wraith*>(obj)) {
        return wraith->Can_Interact(*this) ? COL_VTYPE_INTERNAL : COL_VTYPE_NOT_VALID;
    }

    if (const auto* pickup = dynamic_cast<const PowerUp*>(obj); pickup && pickup->Has_Wings()) {
        return pickup->m_active ? COL_VTYPE_INTERNAL : COL_VTYPE_NOT_VALID;
    }

    if (obj->m_massive_type == MASS_MASSIVE) {
        if (dynamic_cast<const Flyon*>(obj)) {
            if (m_invincible_lemon > 0.0f) {
                return COL_VTYPE_INTERNAL;
            }

            if (m_invincible > 0.0f) {
                return COL_VTYPE_NOT_VALID;
            }

            // internal as it could be frozen
            return COL_VTYPE_INTERNAL;
        }
        if (dynamic_cast<const Gee*>(obj)) {
            if (m_invincible_lemon > 0.0f) {
                return COL_VTYPE_INTERNAL;
            }

            // block if on top
            if (m_vely >= 0.0f && Is_On_Top(obj)) {
                return COL_VTYPE_BLOCKING;
            }

            if (m_invincible > 0.0f) {
                return COL_VTYPE_NOT_VALID;
            }

            // internal as it could be frozen
            return COL_VTYPE_INTERNAL;
        }
        if (dynamic_cast<const Rokko*>(obj)) {
            // block if on top (for walking on it)
            if (m_vely >= 0.0f && Is_On_Top(obj)) {
                return COL_VTYPE_BLOCKING;
            }

            if (m_invincible_lemon > 0) {
                return COL_VTYPE_INTERNAL;
            }

            return COL_VTYPE_NOT_VALID;
        }
        if (dynamic_cast<const Spika*>(obj) || dynamic_cast<const Eato*>(obj)) {
            // block if on top (for walking on it)
            if (m_vely >= 0.0f && Is_On_Top(obj)) {
                return COL_VTYPE_BLOCKING;
            }

            if (m_invincible_lemon > 0.0f) {
                return COL_VTYPE_INTERNAL;
            }

            if (m_invincible > 0.0f) {
                return COL_VTYPE_NOT_VALID;
            }

            return COL_VTYPE_BLOCKING;
        }

        if (const auto* army = dynamic_cast<const Army*>(obj)) {
            // A newly kicked shell must clear Alex even if he is above it.
            if (army->Is_In_Kick_Cooldown())
                return COL_VTYPE_NOT_VALID;
            if (m_vely >= 0.0f && Is_On_Top(obj))
                return COL_VTYPE_BLOCKING;
            if (army->m_player_counter > 0.0f)
                return COL_VTYPE_NOT_VALID;
            return m_invincible_lemon > 0.0f ? COL_VTYPE_INTERNAL : COL_VTYPE_BLOCKING;
        }

        if (const auto* ball = dynamic_cast<const Ball*>(obj))
            return ball->m_origin_type != TYPE_PLAYER ? COL_VTYPE_INTERNAL : COL_VTYPE_NOT_VALID;

        if (const auto* box = dynamic_cast<const BaseBox*>(obj); box && !dynamic_cast<const TextBox*>(box)) {
            // Only ghost Alex collides with ghost boxes.
            if (box->m_box_invisible == BOX_GHOST && m_alex_type != ALEX_GHOST)
                return COL_VTYPE_NOT_VALID;
            return COL_VTYPE_BLOCKING;
        }

        // temporarily disabled
        // don't collide with ground
        /*if( m_ground_object == obj )
        {
            return COL_VTYPE_NOT_VALID;
        }*/

        return COL_VTYPE_BLOCKING;
    }
    else if (obj->m_massive_type == MASS_HALFMASSIVE) {
        // fall through
        if (Is_Control_Held(INP_DOWN)) {
            return COL_VTYPE_NOT_VALID;
        }

        // if moving downwards and the object is on bottom
        if (m_vely >= 0.0f && Is_On_Top(obj)) {
            // don't collide with ground
            if (m_ground_object == obj) {
                return COL_VTYPE_NOT_VALID;
            }

            return COL_VTYPE_BLOCKING;
        }

        return COL_VTYPE_NOT_VALID;
    }
    // allow climbing
    else if (obj->m_massive_type == MASS_CLIMBABLE) {
        // if flying
        if (m_state == STA_FLY) {
            return COL_VTYPE_NOT_VALID;
        }

        return COL_VTYPE_INTERNAL;
    }
    else if (obj->m_massive_type == MASS_PASSIVE) {
        if (const auto* box = dynamic_cast<const BaseBox*>(obj)) {
            // Invisible semi-massive boxes only block Alex from below.
            if (box->m_box_invisible == BOX_INVISIBLE_SEMI_MASSIVE && m_vely <= 0.0f && obj->Is_On_Top(this))
                return COL_VTYPE_BLOCKING;
            return COL_VTYPE_NOT_VALID;
        }

        if (const auto* levelexit = dynamic_cast<const LevelExit*>(obj)) {
            // Detect held keyboard or controller input as the player reaches the exit.
            switch (levelexit->m_direction) {
            case DIR_UP:
                if (levelexit->m_exit_type == LEVEL_EXIT_WARP &&
                    Is_Control_Held(INP_UP)) {
                    Action_Interact(INP_UP);
                }
                break;
            case DIR_DOWN:
                if (Is_Control_Held(INP_DOWN))
                    Action_Interact(INP_DOWN);
                break;
            case DIR_LEFT:
                if (Is_Control_Held(INP_LEFT))
                    Action_Interact(INP_LEFT);
                break;
            case DIR_RIGHT:
                if (Is_Control_Held(INP_RIGHT))
                    Action_Interact(INP_RIGHT);
                break;
            default:
                break;
            }

            return COL_VTYPE_NOT_VALID;
        }
        if (Is_Player_Contact_Pickup(*obj))
            return obj->m_active ? COL_VTYPE_INTERNAL : COL_VTYPE_NOT_VALID;
    }

    return COL_VTYPE_NOT_VALID;
}

bool LevelPlayer::Try_Lemon_Hit(Enemy& enemy, ObjectDirection direction)
{
    if (m_invincible_lemon <= 0.0f || m_alex_type == ALEX_DEAD || !m_active ||
        enemy.m_dead || direction == DIR_UNDEFINED)
        return false;

    // Forwarded or queued contacts can outlive the transition from held to kicked.
    if (const auto* army = dynamic_cast<const Army*>(&enemy);
        army && (army->m_state == STA_OBJ_LINKED || army->Is_In_Kick_Cooldown()))
        return false;

    if (dynamic_cast<const Rokko*>(&enemy) || dynamic_cast<const ArmyBoss*>(&enemy) ||
        dynamic_cast<const FurballBoss*>(&enemy))
        return false;

    if (direction == DIR_DOWN &&
        (dynamic_cast<const Spika*>(&enemy) || dynamic_cast<const Eato*>(&enemy) ||
         dynamic_cast<const Thromp*>(&enemy) || dynamic_cast<const BeetleBarrage*>(&enemy)))
        return false;

    pAudio->Play_Sound("item/star_kill.ogg");
    gp_hud->Add_Points(static_cast<unsigned int>(enemy.m_kill_points * 1.2f),
                       enemy.m_pos_x, enemy.m_pos_y - 5.0f, "", yellow, true);
    enemy.DownGrade(true);
    Add_Kill_Multiplier();

    if (&enemy == m_ground_object)
        Check_on_Ground();
    return true;
}

void LevelPlayer::Handle_Collision_Enemy(ObjectCollision* collision)
{
    // if invalid
    if (collision->m_direction == DIR_UNDEFINED || m_alex_type == ALEX_DEAD || !m_active) {
        return;
    }

    auto* enemy = dynamic_cast<Enemy*>(collision->m_obj);
    if (!enemy)
        return;

    // if enemy already dead
    if (enemy->m_dead) {
        return;
    }

    if (Try_Lemon_Hit(*enemy, collision->m_direction))
        return;

    if (m_invincible_lemon > 0.0f && dynamic_cast<const Eato*>(enemy) &&
        (collision->m_direction == DIR_LEFT || collision->m_direction == DIR_RIGHT))
        m_velx = 0.0f;

    // enemy is frozen
    if (enemy->m_freeze_counter) {
        // animation
        auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
        anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
        anim->Set_Time_to_Live(0.6f, 0.4f);
        anim->Set_Color(Color(static_cast<uint8_t>(160), 160, 240), Color(static_cast<uint8_t>(Presentation_Random(80)), Presentation_Random(80), Presentation_Random(10), 0));
        anim->Set_Fading_Alpha(true);
        anim->Set_Fading_Size(true);
        anim->Set_Speed(0.5f, 0.2f);
        anim->Set_Blending(BLEND_DRIVE);

        // enemy rect ice particle animation
        for (unsigned int w = 0; w < enemy->m_col_rect.m_w; w += 10) {
            for (unsigned int h = 0; h < enemy->m_col_rect.m_h; h += 10) {
                anim->Set_Pos(enemy->m_pos_x + w, enemy->m_pos_y + h);
                anim->Emit();
            }
        }

        if (m_sprite_manager)
            m_sprite_manager->Add_Animation(std::move(anim));

        // ice sound
        pAudio->Play_Sound("item/ice_kill.wav");

        // get points
        gp_hud->Add_Combo_Points(*this, enemy->m_kill_points, enemy->m_pos_x, enemy->m_pos_y - 10.0f, white);

        // kill enemy
        enemy->DownGrade(true);
        Add_Kill_Multiplier();

        // slow down
        m_velx *= 0.7f;
        m_vely *= 0.7f;

        // if enemy was ground object
        if (enemy == m_ground_object) {
            Reset_On_Ground();
        }

        return;
    }

    if (collision->m_direction == DIR_TOP) {
        m_vely = 0;

        if (m_state != STA_FLY) {
            if (m_state != STA_CLIMB) {
                Set_Moving_State(STA_FALL);
                m_up_key_time = 0;
                m_jump_power = 0;
            }
        }
    }

    // send collision
    Send_Collision(collision);
}

void LevelPlayer::Handle_Collision_Massive(ObjectCollision* collision)
{
    // if invalid
    if (collision->m_direction == DIR_UNDEFINED) {
        return;
    }

    /* fixme: the collision direction is sometimes wrong as left/right if landing on a moving platform which moves upwards
    * this seems to cause alex to hang or to get stuck in it
    * easily reproducible with a low framerate and fast moving platform
    */
    //printf( "direction is %s\n", Get_Direction_Name( collision->m_direction ).c_str() );

    Sprite* col_obj = m_sprite_manager->Get_Pointer(collision->m_number);

    if (Get_Gravity_Direction() != DIR_DOWN) {
        if (collision->m_valid_type == COL_VTYPE_BLOCKING) {
            if (collision->m_direction == DIR_LEFT || collision->m_direction == DIR_RIGHT)
                m_velx = 0.0f;
            else if (collision->m_direction == DIR_UP || collision->m_direction == DIR_DOWN)
                m_vely = 0.0f;
        }
        if (collision->m_array == ARRAY_ACTIVE)
            Send_Collision(collision);
        return;
    }

    // climbable
    if (col_obj->m_massive_type == MASS_CLIMBABLE && m_state != STA_CLIMB && m_state != STA_FLY) {
        // if not climbing and player wants to climb
        if (Is_Control_Held(INP_UP) || (Is_Control_Held(INP_DOWN) && !m_ground_object)) {
            // start climbing
            Start_Climbing();
        }

        return;
    }

    // ignore ball
    if (dynamic_cast<Ball*>(col_obj)) {
        return;
    }

    // send back if crate
    if (dynamic_cast<Crate*>(col_obj)) {
        Send_Collision(collision);
        return;
    }

    if (const auto* pickup = dynamic_cast<const PowerUp*>(col_obj); pickup && pickup->Has_Wings()) {
        Send_Collision(collision);
        return;
    }

    // send back if item
    if (Is_Player_Contact_Pickup(*col_obj)) {
        Send_Collision(collision);
        return;
    }

    if (collision->m_direction == DIR_UP) {
        m_vely = 0;

        if (m_state != STA_FLY) {
            if (m_state != STA_CLIMB) {
                Set_Moving_State(STA_FALL);

                MovingSprite* moving_object = dynamic_cast<MovingSprite*>(col_obj);

                // if valid moving sprite
                if (moving_object) {
                    // add its velocity
                    if (moving_object->m_vely > 0) {
                        m_vely += moving_object->m_vely;
                    }
                }

                if (collision->m_array == ARRAY_MASSIVE) {
                    pAudio->Play_Sound("wall_hit.wav", RID_ALEX_WALL_HIT);

                    // create animation
                    auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
                    anim->Set_Emitter_Rect(m_col_rect.m_x, m_col_rect.m_y + 6, m_col_rect.m_w);
                    anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
                    anim->Set_Quota(4);
                    anim->Set_Pos_Z(m_pos_z - m_pos_z_delta);
                    anim->Set_Time_to_Live(0.3f);
                    anim->Set_Color(Color(static_cast<uint8_t>(150), 150, 150, 200), Color(static_cast<uint8_t>(Presentation_Random(55)), Presentation_Random(55), Presentation_Random(55), 0));
                    anim->Set_Speed(2, 0.6f);
                    anim->Set_Scale(0.6f);
                    anim->Set_Direction_Range(0, 180);
                    anim->Set_Fading_Alpha(true);
                    anim->Set_Fading_Size(true);
                    anim->Emit();
                    if (m_sprite_manager)
                        m_sprite_manager->Add_Animation(std::move(anim));
                }
            }
        }
        // flying
        else {
            m_velx -= m_velx * 0.05f * pFramerate->m_speed_factor;

            // too slow
            if (m_velx > -5.0f && m_velx < 5.0f) {
                Stop_Flying();
            }
        }
    }
    else if (collision->m_direction == DIR_DOWN) {
        // flying
        if (m_state == STA_FLY) {
            m_vely = 0.0f;
            m_velx -= m_velx * 0.05f * pFramerate->m_speed_factor;

            // too slow
            if (m_velx > -5.0f && m_velx < 5.0f) {
                Stop_Flying();
            }
        }
        // not flying
        else {
            // jumping
            if (m_state == STA_JUMP) {
                /* hack : only pick up after some time of jumping because moving objects collide move before the player
                 * also see MovingSprite::Validate_Rider_Collision
                */
                if (m_jump_power < 6.0f) {
                    m_vely = 0.0f;
                }
            }
            // all other states
            else {
                m_vely = 0.0f;
            }
        }
    }
    else if (collision->m_direction == DIR_LEFT) {
        m_velx = 0.0f;
        m_vely -= m_vely * 0.01f * pFramerate->m_speed_factor;

        if (m_state == STA_WALK || m_state == STA_RUN) {
            m_walk_count = 0.0f;
        }
        // flying
        else if (m_state == STA_FLY) {
            // box collision
            if (auto* box = dynamic_cast<BaseBox*>(col_obj); box && !dynamic_cast<TextBox*>(box))
                box->Activate_Collision(collision->m_direction, this);

            Stop_Flying();
        }
    }
    else if (collision->m_direction == DIR_RIGHT) {
        m_velx = 0.0f;
        m_vely -= m_vely * 0.01f * pFramerate->m_speed_factor;

        if (m_state == STA_WALK || m_state == STA_RUN) {
            m_walk_count = 0.0f;
        }
        // flying
        else if (m_state == STA_FLY) {
            // box collision
            if (auto* box = dynamic_cast<BaseBox*>(col_obj); box && !dynamic_cast<TextBox*>(box))
                box->Activate_Collision(collision->m_direction, this);

            Stop_Flying();
        }
    }

    if (collision->m_array == ARRAY_ACTIVE) {
        // send collision
        Send_Collision(collision);
    }
}

void LevelPlayer::Handle_Collision_Passive(ObjectCollision* collision)
{
    // if invalid
    if (collision->m_direction == DIR_UNDEFINED) {
        return;
    }

    //Sprite *col_obj = m_sprite_manager->Get_Pointer( collision->m_number );
    //printf( "passive %s\n", col_obj->name.c_str() );

    // send it
    Send_Collision(collision);
}

void LevelPlayer::Handle_Collision_Lava(ObjectCollision* p_collision)
{
    if (p_collision->m_direction == DIR_UNDEFINED)
        return;

    // Delegate to Lava::Handle_Collision_Player().
    Send_Collision(p_collision);
}

void LevelPlayer::Handle_out_of_Level(ObjectDirection dir)
{
    if (Constrain_To_Level_Side(dir)) {
        m_velx = 0.0f;
        Stop_Flying();
    }
    else if (dir == DIR_TOP) {
        /*if( pActive_Level->limit_top_blocks )
        {
            Set_Pos_Y( pLevel_Manager->m_camera->m_limit_rect.m_y + pLevel_Manager->m_camera->m_limit_rect.m_h + 0.01f );
            m_vely = 0.0f;
        }*/
    }
    else if (dir == DIR_BOTTOM) {
        if (m_omega_mode) {
            m_vely = -35.0f;
        }
        else {
            /*if( pActive_Level->limit_bottom_blocks )
            {
                Set_Pos_Y( pLevel_Manager->m_camera->m_limit_rect.m_y + game_res_h - m_col_pos.m_x - m_col_rect.m_w + 0.01f );
                m_vely = 0.0f;
            }
            // falling below ground
            else
            {*/
            if (!m_is_warping) { // Very low level exits kill the player otherwise.
                DownGrade_Player(true, true, true);
            }
            //}
        }
    }
}

void LevelPlayer::Editor_Activate(void)
{
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // direction
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_player_direction"));

    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("right"), DIR_RIGHT));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("left"), DIR_LEFT));
    combobox->setText(UTF8_(Get_Direction_Name(m_start_direction).c_str()));

    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&LevelPlayer::Editor_Direction_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Initial direction"), combobox);

    // init
    Editor_Init();
}

bool LevelPlayer::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    Set_Direction(static_cast<ObjectDirection>(item->getID()), true);

    return true;
}

void LevelPlayer::Push_Return(const std::string& level, const std::string& entry)
{
    LevelPlayerReturnEntry e;
    e.level = level;
    e.entry = entry;

    m_return_stack.push_back(e);
}

bool LevelPlayer::Pop_Return(std::string& level, std::string& entry)
{
    if (!m_return_stack.empty()) {
        LevelPlayerReturnEntry e = m_return_stack.back();
        m_return_stack.pop_back();

        level = e.level;
        entry = e.entry;
        return true;
    }
    else {
        level = "";
        entry = "";
        return false;
    }
}

void LevelPlayer::Clear_Return(void)
{
    m_return_stack.clear();
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

LevelPlayer* pLevel_Player = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
