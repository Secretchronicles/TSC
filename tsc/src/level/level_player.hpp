/***************************************************************************
 * level_player.h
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

#ifndef TSC_LEVEL_PLAYER_HPP
#define TSC_LEVEL_PLAYER_HPP

#include <array>
#include <cstdint>
#include <functional>
#include <optional>

#include "../core/global_basic.hpp"
#include "../objects/ball.hpp"
#include "../objects/movingsprite.hpp"
#include "../scripting/scripting.hpp"
#include "../scripting/objects/misc/mrb_level_player.hpp"

namespace TSC {

    class Enemy;

    /* *** *** *** *** *** *** *** *** Alex states *** *** *** *** *** *** *** *** *** */

    class Army;

    enum AlexType {
        // normal
        ALEX_DEAD = 0,
        ALEX_SMALL = 1,
        ALEX_BIG = 2,
        ALEX_FIRE = 3,
        ALEX_ICE = 4,
        ALEX_CAPE = 5,
        ALEX_GHOST = 6
    };

    /* *** *** *** *** *** *** *** *** Alex image array positions *** *** *** *** *** *** *** *** *** */

    enum AlexImagePosition {
        ALEX_IMG_STAND = 0,
        ALEX_IMG_WALK = 0, // walking also uses the stay image
        ALEX_IMG_RUN = 8,
        ALEX_IMG_FALL = 12,
        ALEX_IMG_JUMP = 14,
        ALEX_IMG_DEAD = 16,
        ALEX_IMG_DUCK = 18,
        ALEX_IMG_CLIMB = 20,
        ALEX_IMG_THROW = 22,
        ALEX_IMG_FLY = 26,
        ALEX_IMG_SPECIAL_1 = 34
    };

    /* *** *** *** *** *** *** *** Level player return stack entry *** *** *** *** *** *** *** *** *** *** */
    class LevelPlayerReturnEntry {
    public:
        std::string level;
        std::string entry;
    };

    /* *** *** *** *** *** *** *** Level player *** *** *** *** *** *** *** *** *** *** */

    class LevelPlayer : public MovingSprite {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_PLAYER; }

        // constructor
        LevelPlayer(SpriteManager* sprite_manager, std::string tag = "sprite");
        virtual bool Is_Local_Partner() const { return false; }
        bool Uses_Local_Controls() const;
        std::int64_t Get_Keys() const;
        void Collect_Key();
        bool Give_Local_Key();
        SpriteType Get_Local_Reserve() const { return m_local_reserve; }
        void Set_Local_Reserve(SpriteType item) { m_local_reserve = item; }

        // destructor
        virtual ~LevelPlayer(void);

        // copy
        LevelPlayer* Create_Copy() const override;

        // Init
        virtual void Init(void);
        // lets the Player hold in
        void Hold(void);

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "LevelPlayer"), &Scripting::rtTSC_Scriptable, this));
        }

        /* Set the direction
         * if new_start_direction is set also set the start/editor direction
        */
        virtual void Set_Direction(const ObjectDirection dir, bool new_start_direction = false);

        // Set the ground object
        virtual bool Set_On_Ground(Sprite* obj, bool set_on_top = true);

        /* downgrade state ( if small alex : dies )
         * force : dies or a complete downgrade
        */
        virtual void DownGrade(bool force = false);
        /* downgrade state ( if small alex : dies )
         * if delayed is set the downgrade is handled on the next game update
         * force : Also kill big/fire/ice/etc Alex
         * ignore_invincible: If Alex was just hurt, he is invicable for a short
         * time and this method immediately returns usually without doing anything
         * (this also applies to the lemon effect). Setting `ignore_invicable' will make
         * this method ignore this restriction. This does *not* affect god mode, which
         * will always be honoured by this method (by doing nothing).
        */
        void DownGrade_Player(bool delayed = true, bool force = false, bool ignore_invincible = false, bool out_of_air = false);

        // moves in the current direction
        void Move_Player(float velocity, float vel_wrongway);
        // generate foot clouds
        void Generate_Feet_Clouds(ParticleEmitter* anim = NULL);
        // Update the walking
        void Update_Walking(void);
        // Update the running
        void Update_Running(void);
        // Update the staying
        void Update_Staying(void);
        // Update the flying
        void Update_Flying(void);
        /* Stop flying
         * parachute : if set fall slowly with a parachute
        */
        void Stop_Flying(bool parachute = true);
        /* Set the parachute for flying
         * doesn't reload images
        */
        void Parachute(bool enable);
        void Reset_Gravity_Tuning();
        // Start falling
        void Start_Falling(void);
        // Update falling
        void Update_Falling();
        void Update_Quicksand(const SpriteList& nearby);
        bool Update_Swimming(float horizontal, float vertical);
        bool Is_Swimming() const { return m_swimming; }
        bool Has_Scuba_Gear() const { return m_scuba_gear; }
        void Set_Scuba_Gear(bool equipped) { m_scuba_gear = equipped; }
        void Refill_Air();
        // Start ducking
        void Start_Ducking(void);
        // Stop ducking
        void Stop_Ducking(void);
        // Update ducking
        void Update_Ducking(void);
        // Start climbing
        void Start_Climbing(void);
        // Update the climbing
        void Update_Climbing(void);
        // Test if colliding with climbable
        bool Is_On_Climbable(float move_y = 0.0f);
        // Set up the m_up_key_time for better jumping detection
        void Start_Jump_Keytime(void);
        // Update the m_up_key_time and start a jump if possible
        void Update_Jump_Keytime(void);
        // Start a jump with the given de-acceleration
        void Start_Jump(float deaccel = 0.08f);
        // Update jump
        void Update_Jump(void);

        // Update the active item
        void Update_Item(void);

        /* Release the Active Item
         * if set_position is set the active item will be set in front of the player
         * if no_action is set the item will just be released
        */
        void Release_Item(bool set_position = true, bool no_action = false);

        /* Set the Type
         * animate : show type change animation
         * sound : if set the upgrade sound is played
         * temp_power : set the temp power item
        */
        void Set_Type(AlexType new_type, bool animation = true, bool sound = true, bool temp_power = false);
        void Set_Type(SpriteType item_type, bool animation = true, bool sound = true, bool temp_power = false);
        // set the moving state
        void Set_Moving_State(MovingSpriteState new_state);

        // default update
        virtual void Update(void);
        bool Set_Gravity_Direction(ObjectDirection direction) override;
        bool Is_Control_Held(InputIdentifier input) const;
        void Set_Replay_Control_Mask(std::optional<unsigned int> mask) { m_control_override = mask; }
        // Update held controls and dispatch their edges for a scene-managed player.
        void Set_Actor_Controls(unsigned int held);

        // Bind input and feedback for an additional player without claiming the primary controller.
        void Set_Actor_Controller(std::function<unsigned int()> read_controls,
                                  std::function<void(std::uint16_t, std::uint16_t, unsigned int)> rumble = {});
        // Bind a separate joystick slot to an additional player.
        bool Set_Actor_Joystick(unsigned int index);
        using ActorKeys = std::array<sf::Keyboard::Key, INP_ACTION - INP_UP + 1>;
        bool Set_Actor_Keyboard(const ActorKeys& keys);

        // Draw
        virtual void Draw(SurfaceRequest* request = NULL);
        /* Draw an animation using the given new type
         * ends with the new type set
        */
        void Draw_Animation(AlexType new_mtype);
        // Returns the current image number without the direction modifier
        unsigned int Get_Image(void) const;

        // Loads the images depending on alex_type
        void Load_Images(void);

        /* Sets the best position to advance in size
         * if only_check is set position is unchanged
        */
        bool Change_Size(float x, float y, bool only_check = false);

        /* Player gets the given Item
         * force : if true the player will use the item immediately
         * and it will not be placed in the itembox
         */
        void Get_Item(SpriteType item_type, bool force = false);
        void Carry_Shell(Army& shell);

        // returns the current velocity modifier
        float Get_Vel_Modifier(void) const;

        // Start a jump
        void Action_Jump(bool enemy_jump = false);
        // General input interact event
        void Action_Interact(InputIdentifier key_type);
        // Remember warp exits overlapping Alex when an entry animation ends.
        void Block_Overlapping_Warp_Exits();
        void Clear_Blocked_Warp_Exits() { m_blocked_warp_exits.clear(); }
        std::vector<int> Capture_Blocked_Warp_Exits();
        void Restore_Blocked_Warp_Exits(const std::vector<int>& uids);
        // Shoot if available
        void Action_Shoot(void);

        // Stop jump
        void Action_Stop_Jump(void);
        // Stop Interacting event
        void Action_Stop_Interact(InputIdentifier key_type);
        // Stop Shoot action
        void Action_Stop_Shoot(void);

        /* Adds a Fire/Ice-ball
         * ball_start_angle : starting angle
         * amount : the amount of balls to add
         * Returns 1 if successful
        */
        bool Ball_Add(BallEffect effect_type = FIREBALL_DEFAULT, float ball_start_angle = -1, unsigned int amount = 0) const;
        // Destroys all Fire/Ice-balls
        void Ball_Clear(void) const;

        // Resets the complete game state
        void Reset_Save(void);
        /* Reset state and status
         * if full is set reset item and camera state
        */
        void Reset(bool full = true);
        // Reset position to start position
        void Reset_Position(void);

        // Add an enemy to the kill multiplier
        void Add_Kill_Multiplier(void);
        // Update the kill multiplier
        void Update_Kill_Multiplier(void);

        /* Validate the given collision object
         * returns 0 if not valid
         * returns 1 if an internal collision with this object is valid
         * returns 2 if the given object collides with this object (blocking)
        */
        virtual CollisionValidType Validate_Collision(Sprite* obj);

        bool Try_Lemon_Hit(Enemy& enemy, ObjectDirection direction);

    protected:
        void Request_Rescue_Item();
        void Update_Oriented_Movement(float horizontal);
        std::optional<unsigned int> m_control_override;
        std::function<unsigned int()> m_actor_controls;
        std::optional<unsigned int> m_actor_joystick;
        SpriteType m_local_reserve = TYPE_UNDEFINED;
        std::optional<ActorKeys> m_actor_keys;
        std::function<void(std::uint16_t, std::uint16_t, unsigned int)> m_actor_rumble;
        void Rumble_Controller(std::uint16_t low, std::uint16_t high, unsigned int milliseconds) const;
        friend class Army;
        friend class ArmyBoss;
        friend class Ball;
        static LevelPlayer* Find_Projectile_Player(const SpriteManager* scene, const Ball::PlayerOwnerRef& owner);
        static void Save_Projectile_Owner(xmlpp::Element* element, const char* property,
                                          const SpriteManager* scene, const Ball::PlayerOwnerRef& owner);
        static Ball::PlayerOwnerRef Load_Projectile_Owner(SaveLevelObject& save_object, const char* property);
        std::shared_ptr<const Ball::PlayerOwner> m_projectile_owner = std::make_shared<Ball::PlayerOwner>();
        void Notify_Type_Change(AlexType previous);
        bool m_notifying_type_change = false;
        bool Try_Activate_Level_Exit(ObjectDirection direction);
        void Update_Blocked_Warp_Exits();
        std::vector<std::pair<int, const Sprite*>> m_blocked_warp_exits;
        // collision from an enemy
        virtual void Handle_Collision_Enemy(ObjectCollision* collision);
        // collision with massive
        virtual void Handle_Collision_Massive(ObjectCollision* collision);
        // collision with passive
        virtual void Handle_Collision_Passive(ObjectCollision* collision);
        // collision with lava
        virtual void Handle_Collision_Lava(ObjectCollision* collision);
    public:
        // handle moved out of Level event
        virtual void Handle_out_of_Level(ObjectDirection dir);

        // editor activation
        virtual void Editor_Activate(void);
        // editor direction option selected event
        bool Editor_Direction_Select(const CEGUI::EventArgs& event);

        // Push a return stack
        void Push_Return(const std::string& level, const std::string& entry);
        // Pop a return item off the stack. False if no more items
        bool Pop_Return(std::string& level, std::string& entry);
        // Clear return items off the stack.
        void Clear_Return(void);

        // current Alex type
        AlexType m_alex_type;
        //  Alex type after the temporary powerup
        AlexType m_alex_type_temp_power;

        // If enabled, prevents the player from dying if he is below the level X axis.
        inline void Set_Warping(bool enable = true){m_is_warping = enable;}
        inline bool Get_Warping(){return m_is_warping;}

        // true if player Omega mode is active
        bool m_omega_mode;

        // Temporaryly forbid the player to die (used by scripting)
        bool m_veto_die;

        // time alex walked
        float m_walk_time;
        // running particle counter
        float m_running_particle_counter;
        // time alex is in ghost mode
        float m_ghost_time;
        float m_quicksand_speed = 0.0f;
        float m_quicksand_submerged = 0.0f;
        bool m_swimming = false;
        bool m_scuba_gear = false;
        float m_water_submerged = 0.0f;
        // ghost mode drawing modifier
        float m_ghost_time_mod;
        // Amount of time left for invincibility (from damage, lemon, or file load). 0 means not invincible.
        float m_invincible;
        // Amount of lemon invincibility remaining
        float m_invincible_lemon;
        // invincible drawing modifier
        float m_invincible_mod;
        // invincibility particle counter
        float m_invincibility_particle_counter;

        // walking animation counter
        float m_walk_count;

        // jumping key time
        float m_up_key_time;
        // force next jump
        bool m_force_jump;
        // next jump with sound
        bool m_next_jump_sound;
        // next jump power
        float m_next_jump_power;
        // next jump acceleration
        float m_next_jump_accel;
        // Acceleration if up key is pressed
        float m_jump_accel_up;
        // vely De-acceleration use 0.05 - 0.08
        float m_jump_vel_deaccel;
        // next jump power
        float m_jump_power;

        // throw animation counter
        float m_throwing_counter;
        // if alex is ducked
        uint32_t m_ducked_counter;
        // ducked animation counter
        float m_ducked_animation_counter;
        // if parachute falling
        bool m_parachute;
        // enemy killed in a row multiplier
        float m_kill_multiplier;
        // time since the last killed enemy
        float m_last_kill_counter;
        // time player didn't move
        float m_no_velx_counter;

        // fire/ice-ball shoot counter
        float m_shoot_counter;
        // active/holding object ( f.e. shell )
        MovingSprite* m_active_object;
        // direction when ducking started ( for the anti stuck under a block test )
        ObjectDirection m_duck_direction;
        // Are we going through a level exit/level entry right now?
        bool m_is_warping;

        // default position
        static const float m_default_pos_x;
        static const float m_default_pos_y;

        // Level return stack
        std::vector<LevelPlayerReturnEntry> m_return_stack;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

// The Player
    extern LevelPlayer* pLevel_Player;

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
