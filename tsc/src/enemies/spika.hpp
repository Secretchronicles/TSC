/***************************************************************************
 * spika.h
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

#ifndef TSC_SPIKA_HPP
#define TSC_SPIKA_HPP

#include "../enemies/enemy.hpp"
#include "../scripting/objects/enemies/mrb_spika.hpp"

namespace TSC {

    /* *** *** *** *** *** *** Spika *** *** *** *** *** *** *** *** *** *** *** */
    /* Waits for you and wheel you if you can't run fast enough :D
     *
     * Colors : Orange, Green and Grey
     */
    class Spika : public Enemy {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_SPIKA; }

        // constructor
        Spika(SpriteManager* sprite_manager);
        // create from stream
        Spika(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~Spika(void);

        // init defaults
        void Init(void);
        // copy
        Spika* Create_Copy() const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Spika"), &Scripting::rtTSC_Scriptable, this));
        }


        // set color
        void Set_Color(DefaultColor col);

        /* downgrade state ( if already weakest state : dies )
         * force : usually dies or a complete downgrade
        */
        virtual void DownGrade(bool force = false);

        // update
        virtual void Update(void);

        /* Validate the given collision object
         * returns 0 if not valid
         * returns 1 if an internal collision with this object is valid
         * returns 2 if the given object collides with this object (blocking)
        */
        virtual CollisionValidType Validate_Collision(Sprite* obj);
    protected:
        // collision from player
        virtual void Handle_Collision_Player(ObjectCollision* collision);
        // collision from an enemy
        virtual void Handle_Collision_Enemy(ObjectCollision* collision);
        // collision with massive
        virtual void Handle_Collision_Massive(ObjectCollision* collision);
        // collision from a box
        virtual void Handle_Collision_Box(ObjectDirection cdirection, GLRect* r2, LevelPlayer* player);

    public:
        // Color
        DefaultColor m_color_type;
        // default speed
        float m_speed;
        // default detection size
        float m_detection_size;

        // counter for walking
        float m_walk_count;

        // Save to XML node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

    protected:

        virtual std::string Get_XML_Type_Name();
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
