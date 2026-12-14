/***************************************************************************
 * army.h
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

#ifndef TSC_ARMY_HPP
#define TSC_ARMY_HPP

#include "../enemies/enemy.hpp"
#include "../objects/ball.hpp"
#include "../scripting/objects/enemies/mrb_armadillo.hpp"

namespace TSC {

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

    enum ArmyState {
        ARMY_DEAD     = 0,
        ARMY_WALK     = 1,
        ARMY_SHELL_STAND  = 2,
        ARMY_SHELL_RUN    = 3,
        ARMY_FLY      = 4 // todo
    };

    /* *** *** *** *** *** *** Army *** *** *** *** *** *** *** *** *** *** *** */
    /* The evolved walking Army
     * Likes to play roller coaster with alex
    */
    class Army : public Enemy {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_ARMY; }

        // constructor
        Army(SpriteManager* sprite_manager);
        // create from stream
        Army(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~Army(void);

        // init defaults
        void Init(void);
        // copy
        Army* Create_Copy() const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Armadillo"), &Scripting::rtTSC_Scriptable, this));
        }


        // load from savegame
        virtual void Load_From_Savegame(SaveLevelObject* save_object);
        // save to savegame
        virtual bool Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const;

        // Set Direction
        virtual void Set_Direction(const ObjectDirection dir, bool new_start_direction = false);
        // set color
        virtual void Set_Color(DefaultColor col);

        /* Move into the opposite Direction
         * if col_dir is given only turns around if the collision direction is in front
         */
        virtual void Turn_Around(ObjectDirection col_dir = DIR_UNDEFINED);

        /* downgrade state ( if already weakest state : dies )
         * force : usually dies or a complete downgrade
        */
        virtual void DownGrade(bool force = false);
        // special dying animations
        virtual void Update_Normal_Dying(void);
        virtual void Update_Instant_Dying(void);

        // set the armadillo moving state
        void Set_Army_Moving_State(ArmyState new_state);

        // update
        virtual void Update(void);
        void Update_Late() override;

        // Change state to walking if it is shell
        virtual void Stand_Up(void);
        /* Hit the given enemy
         * returns true if enemy could get hit
        */
        bool Hit_Enemy(Enemy* enemy);
        void Set_Shell_Player(const LevelPlayer& player);

        // update maximum velocity values
        void Update_Velocity_Max(void);

        // if update is valid for the current state
        virtual bool Is_Update_Valid();

        /* Validate the given collision object
         * returns 0 if not valid
         * returns 1 if an internal collision with this object is valid
         * returns 2 if the given object collides with this object (blocking)
        */
        virtual CollisionValidType Validate_Collision(Sprite* obj);
    protected:
        // Keep kick protection until the shell clears the nearby players.
        void Update_Kick_Cooldown();
        void Drop_Held_Shell();
        Ball::PlayerOwnerRef m_shell_player;
        // collision from player
        virtual void Handle_Collision_Player(ObjectCollision* collision);
        // collision from an enemy
        virtual void Handle_Collision_Enemy(ObjectCollision* collision);
        // collision with massive
        virtual void Handle_Collision_Massive(ObjectCollision* collision);
        virtual void Handle_Collision_Box(ObjectDirection cdirection, GLRect* r2, LevelPlayer* player);

    public:
        // editor activation
        virtual void Editor_Activate(void);
        // editor direction option selected event
        bool Editor_Direction_Select(const CEGUI::EventArgs& event);

        // internal armadillo state
        ArmyState m_army_state;

        bool Is_In_Kick_Cooldown() const { return m_army_state == ARMY_SHELL_RUN && m_player_counter > 0.0f; }

        /* If the player kicked the shell this counter is set.
         * While it is positive the shell has time to clear nearby players.
         */
        float m_player_counter;

        // Color
        DefaultColor m_color_type;

        // Save to XML node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

    protected:

        virtual std::string Get_XML_Type_Name();

        // image indexes
        int m_walk_start;
        int m_shell_start;
        int m_turn_start;
        int m_turn_end;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
