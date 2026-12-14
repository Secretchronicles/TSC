/***************************************************************************
 * enemy.h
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

#ifndef TSC_ENEMY_HPP
#define TSC_ENEMY_HPP

#include "../objects/movingsprite.hpp"
#include "../core/framerate.hpp"
#include "../audio/audio.hpp"
#include "../scripting/objects/enemies/mrb_enemy.hpp"
#include "../objects/ball.hpp"
#include <memory>
#include <optional>

namespace TSC {

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

    class PathState;

    class Enemy : public MovingSprite {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_ENEMY; }

        // constructor
        Enemy(SpriteManager* sprite_manager);
        // destructor
        virtual ~Enemy(void);

        // load from savegame
        virtual void Load_From_Savegame(SaveLevelObject* save_object);
        // save to savegame
        virtual bool Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Enemy"), &Scripting::rtTSC_Scriptable, this));
        }

        // Set Dead
        virtual void Set_Dead(bool enable = true);

        virtual void Set_Massive_Type(MassiveType type);

        // dying animation update
        void Update_Dying(void);
        // Animation update for an enemy killed regularlyly.
        // Default animation squishes the enemy.
        virtual void Update_Normal_Dying();
        // Animation update for an enemy killed with DownGrade(true),
        // e.g. abyss or lava.
        // Default animation makes the enemy move upwards a bit, then immediately
        // fall off the screen quickly.
        virtual void Update_Instant_Dying();
        // handle basic enemy updates
        virtual void Update(void);
        /* late update
         * use if it is needed that other objects are already updated
        */
        // update current velocity if needed
        void Update_Velocity(void);

        // Generates the default Hit Animation Particles
        void Generate_Hit_Animation(ParticleEmitter* anim = NULL) const;

        // default collision handler
        virtual void Handle_Collision(ObjectCollision* collision);
    protected:
        enum class TargetAnchor { Center, Feet };
        enum class TargetVisibility { Require, Require_Clear_Dive, Ignore };

        // Find the nearest player in this scene within the inclusive ranges, normally with clear sight.
        std::optional<GLPoint> Player_Target(float horizontal_range, float vertical_range, TargetAnchor anchor,
                                            float min_horizontal_range = 0.0f,
                                            ObjectDirection facing = DIR_UNDEFINED,
                                            TargetVisibility visibility = TargetVisibility::Require,
                                            std::optional<float> min_vertical_offset = std::nullopt) const;

        // Find the closest non-ghost player's vertical centerline in the approach regions.
        ObjectDirection Player_Direction_In_Regions(const GLRect& left, const GLRect& right) const;

        // Test an attack region against living players in this scene.
        bool Has_Player_In_Region(const GLRect& region, bool include_ghosts = false) const;
        bool Has_Player_In_Region(const GLCircle& region, bool include_ghosts = false) const;

        // collision with massive
        virtual void Handle_Collision_Massive(ObjectCollision* collision);
        void Handle_Overhead_Crate(const ObjectCollision& collision);
        // collision with lava
        virtual void Handle_Collision_Lava(ObjectCollision* collision);
    public:
        // handle moved out of Level event
        virtual void Handle_out_of_Level(ObjectDirection dir);
        // Handle hit by ball
        virtual void Handle_Ball_Hit(const Ball& ball, const ObjectCollision* p_collision);

        // Save to XML node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

        virtual std::string Create_Name() const;

        bool Set_Custom_Scale(float scale);
        float Get_Custom_Scale() const { return m_custom_scale; }

        enum class GhostTint { Original, White, Blue };
        bool Set_Ghost_Style(GhostTint tint, float opacity, bool flicker);
        void Set_Ghost_Motion(bool ignore_gravity, bool pause_animation, bool passthrough_terrain = false);
        bool Set_Ghost_Path(const std::string& path, float speed);
        void Update_Ghost_Path_Reference(const std::string& previous, const std::string& identifier);
        bool Set_Ghost_Flight(float speed, bool pursue, float amplitude, float period);
        void Load_Ghost_Settings(XmlAttributes& attributes);
        void Collide_Move() override;
        void Copy_Ghost_Settings_To(Enemy& copy) const;
        void Add_Ghost_Controls();
        void Editor_Activate() override;
        void Draw(SurfaceRequest* request = nullptr) override;

        // if dead
        bool m_dead;

        // default counter for animations
        float m_counter;

        // sound filename if got killed
        std::string m_kill_sound;
        // points if enemy got killed
        unsigned int m_kill_points;

        // maximum velocity for the current state
        float m_velx_max;
        // velocity gain speed
        float m_velx_gain;

        // is fire able to kill this enemy
        bool m_fire_resistant;
        // if this can be hit from the top
        //bool m_can_be_hit_from_top;
        // if this can be hit from a shell
        bool m_can_be_hit_from_shell;
        // if this moves into an abyss
        //bool m_moves_into_abyss;

    protected:
        // Counter for dying animation
        float m_dying_counter;

        // Will not execute update if this returns true. By default
        // this checks for m_dead and m_freeze_counter.
        virtual bool Is_Update_Valid();

        void Ball_Destroy_Animation(const Ball& ball);
        void Ball_Generate_Jewel(const ObjectCollision* p_collision);
    private:
        void Save_Ghost_Settings(xmlpp::Element* element, bool save_progress) const;
        void Restore_Ghost_Path_Position(unsigned int segment, float offset, bool forward);
        void Collide_Ghost_Flight();
        void Collide_Ghost_Path();
        float m_custom_scale = 1.0f;
        GhostTint m_ghost_tint = GhostTint::Original;
        float m_ghost_opacity = 1.0f;
        bool m_ghost_flicker = false;
        bool m_ghost_style_set = false;
        bool m_ghost_motion_set = false;
        float m_ghost_phase = 0.0f;
        bool m_ghost_path_set = false;
        bool m_ghost_path_position_pending = false;
        float m_ghost_path_speed = 2.0f;
        std::shared_ptr<PathState> m_ghost_path;
        bool m_ghost_flight_set = false;
        bool m_ghost_pursue = false;
        float m_ghost_flight_speed = 0.0f;
        float m_ghost_wave_height = 0.0f;
        float m_ghost_wave_period = 1.0f;
        float m_ghost_wave_phase = 0.0f;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
