/***************************************************************************
 * jewel.hpp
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

#ifndef TSC_JEWEL_HPP
#define TSC_JEWEL_HPP

#include "../core/collision.hpp"
#include "../core/global_basic.hpp"
#include "../core/xml_attributes.hpp"
#include "../objects/movingsprite.hpp"
#include "../scripting/objects/specials/mrb_jewel.hpp"
#include "../scripting/objects/specials/mrb_jumping_jewel.hpp"
#include "../scripting/objects/specials/mrb_falling_jewel.hpp"

namespace TSC {

    /* *** *** *** *** *** Jewel *** *** *** *** *** *** *** *** *** *** *** *** */

    class Jewel : public MovingSprite {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_JEWEL; }

        // constructor
        Jewel(SpriteManager* sprite_manager, DefaultColor jewel_color = COL_BLUE);
        // create from stream
        Jewel(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~Jewel(void);

        // init defaults
        void Init(DefaultColor color = COL_BLUE);

        // copy
        Jewel* Create_Copy() const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Jewel"), &Scripting::rtTSC_Scriptable, this));
        }

        // load from savegame
        virtual void Load_From_Savegame(SaveLevelObject* save_object);

        // Set the jewel color
        virtual void Set_Jewel_Color(DefaultColor color);

        // activate the jewel
        void Activate();
        void Activate(LevelPlayer* player);

        // update
        virtual void Update(void);
        // draw
        virtual void Draw(SurfaceRequest* request = NULL);

        // if update is valid for the current state
        virtual bool Is_Update_Valid();

    protected:
        // collision from player
        virtual void Handle_Collision_Player(ObjectCollision* collision);
        // collision with lava
        virtual void Handle_Collision_Lava(ObjectCollision* collision);

    public:
        // jewel color
        DefaultColor m_color_type;

        // Save to node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

    protected:
        // save to stream
        virtual std::string Get_XML_Type_Name();
    };

    /* *** *** *** *** *** JumpingJewel *** *** *** *** *** *** *** *** *** *** *** *** */

    /* Jumping Jewel
     * used by Goldbox
    */
    class JumpingJewel : public Jewel {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_JUMPING_JEWEL; }

        JumpingJewel(SpriteManager* sprite_manager, DefaultColor color = COL_BLUE, LevelPlayer* player = nullptr);
        JumpingJewel(XmlAttributes& attributes, SpriteManager* sprite_manager);
        virtual ~JumpingJewel(void);
        std::string Get_XML_Type_Name() override;

        // update
        virtual void Update(void);

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "JumpingJewel"), &Scripting::rtTSC_Scriptable, this));
        }

        /* Validate the given collision object
         * returns 0 if not valid
         * returns 1 if an internal collision with this object is valid
         * returns 2 if the given object collides with this object (blocking)
        */
        virtual CollisionValidType Validate_Collision(Sprite* obj);

    private:
        ObjectCollision m_credit;
    };

    /* *** *** *** *** *** FallingJewel *** *** *** *** *** *** *** *** *** *** *** *** */

// Falling Jewel
    class FallingJewel : public Jewel {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_FALLING_JEWEL; }

        // if direction is undefined it moves into a random direction
        FallingJewel(SpriteManager* sprite_manager, ObjectDirection dir = DIR_UNDEFINED, DefaultColor color = COL_BLUE);
        FallingJewel(XmlAttributes& attributes, SpriteManager* sprite_manager);
        virtual ~FallingJewel(void);
        std::string Get_XML_Type_Name() override;

        // update
        virtual void Update(void);

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "FallingJewel"), &Scripting::rtTSC_Scriptable, this));
        }

        /* Validate the given collision object
         * returns 0 if not valid
         * returns 1 if an internal collision with this object is valid
         * returns 2 if the given object collides with this object (blocking)
        */
        virtual CollisionValidType Validate_Collision(Sprite* obj);
    protected:
        // collision with massive
        virtual void Handle_Collision_Massive(ObjectCollision* collision);
        // collision from a box
        virtual void Handle_Collision_Box(ObjectDirection cdirection, GLRect* r2, LevelPlayer* player);
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
