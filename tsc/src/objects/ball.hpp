/***************************************************************************
 * ball.h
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

#ifndef TSC_BALL_HPP
#define TSC_BALL_HPP

#include <memory>
#include <optional>

#include "../video/video.hpp"
#include "../objects/movingsprite.hpp"

namespace TSC {

    class LevelPlayer;

    /* *** *** *** *** *** *** *** Ball class *** *** *** *** *** *** *** *** *** *** */

    class Ball : public MovingSprite {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_BALL; }

        // Projectiles can recognize their shooter without holding a player pointer.
        struct PlayerOwner {};
        using PlayerOwnerRef = std::optional<std::weak_ptr<const PlayerOwner>>;

        // constructor
        Ball(SpriteManager* sprite_manager);
        // create from stream
        Ball(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~Ball(void);

        // init defaults
        void Init(void);
        // copy
        Ball* Create_Copy() const override;

        // load from savegame
        void Load_From_Savegame(SaveLevelObject* save_object) override;
        bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Ball"), &Scripting::rtTSC_Scriptable, this));
        }

        // set type
        void Set_Ball_Type(BallEffect type);
        // set origin
        void Set_Origin(ArrayType origin_array, SpriteType origin_type);
        void Set_Player_Origin(const std::shared_ptr<const PlayerOwner>& owner);
        bool Belongs_To_Player(const std::shared_ptr<const PlayerOwner>& owner, bool include_unowned) const;
        LevelPlayer* Get_Player_Origin() const;
        // like Destroy but with sound option
        void Destroy_Ball(bool with_sound = false);

        /* set this sprite to destroyed and completely disable it
         * sprite is still in the sprite manager but only to get possibly replaced
        */
        virtual void Destroy(void);

        // update
        virtual void Update(void);
        // draw
        virtual void Draw(SurfaceRequest* request = NULL);

        // Generate the default animation Particles
        void Generate_Particles(ParticleEmitter* anim = NULL) const;

        /* Validate the given collision object
         * returns 0 if not valid
         * returns 1 if an internal collision with this object is valid
         * returns 2 if the given object collides with this object (blocking)
        */
        virtual CollisionValidType Validate_Collision(Sprite* obj);
        // default collision handler
        virtual void Handle_Collision(ObjectCollision* collision);
    protected:
        // collision from player
        virtual void Handle_Collision_Player(ObjectCollision* collision);
        // collision from an enemy
        virtual void Handle_Collision_Enemy(ObjectCollision* collision);
        // collision with massive
        virtual void Handle_Collision_Massive(ObjectCollision* collision);
        // collision with lava
        virtual void Handle_Collision_Lava(ObjectCollision* collision);
    public:
        // handle moved out of Level event
        virtual void Handle_out_of_Level(ObjectDirection dir);

        // Save below given XML node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

        // origin
        ArrayType m_origin_array;
        SpriteType m_origin_type;
        // ball type
        BallEffect m_ball_type;

        // glim animation modifier
        float m_glim_mod;
        // glim animation counter
        float m_glim_counter;
        // fire particle counter
        float m_fire_counter;

    protected:
        virtual std::string Get_XML_Type_Name();

    private:
        bool Has_Lost_Player_Owner() const;
        PlayerOwnerRef m_player_owner;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
