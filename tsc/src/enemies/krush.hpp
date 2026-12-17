/***************************************************************************
 * krush.h
 *
 * Copyright © 2004 - 2011 Florian Richter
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

#ifndef TSC_KRUSH_HPP
#define TSC_KRUSH_HPP

#include "../enemies/enemy.hpp"
#include "../scripting/objects/enemies/mrb_krush.hpp"

namespace TSC {

    /* *** *** *** *** *** Krush *** *** *** *** *** *** *** *** *** *** *** *** */
    /* Walking all Day and doesn't stop even if you hit him the first time :O
     * but the second time he's out.
     * Colors : Red
     */
    class Krush : public Enemy {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_KRUSH; }

        // constructor
        Krush(SpriteManager* sprite_manager);
        // create from stream
        Krush(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~Krush(void);

        // init defaults
        void Init(void);
        // copy
        Krush* Create_Copy() const override;

        // load from savegame
        virtual void Load_From_Savegame(SaveLevelObject* save_object);

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Krush"), &Scripting::rtTSC_Scriptable, this));
        }

        // Set Direction
        virtual void Set_Direction(const ObjectDirection dir);

        /* Move into the opposite Direction
         * if col_dir is given only turns around if the collision direction is in front
         */
        virtual void Turn_Around(ObjectDirection col_dir = DIR_UNDEFINED);

        /* downgrade state ( if already weakest state : dies )
         * force : usually dies or a complete downgrade
        */
        virtual void DownGrade(bool force = false);

        // set the moving state
        void Set_Moving_State(MovingSpriteState new_state, bool new_start_image = false);

        // update
        virtual void Update(void);

        // update maximum velocity values
        void Update_Velocity_Max(void);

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
        virtual void Handle_Collision_Box(ObjectDirection cdirection, GLRect* r2, LevelPlayer* player);

    public:
        // editor activation
        virtual void Editor_Activate(void);
        // editor direction option selected event
        bool Editor_Direction_Select(const CEGUI::EventArgs& event);
        bool Editor_Start_Small_Changed(const CEGUI::EventArgs& event);

        // Save to XML node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

    private:
        void Set_Start_Small(bool start_small);
        bool m_start_small = false;

    protected:

        virtual std::string Get_XML_Type_Name();

        // image indexes
        int m_big_end;
        int m_small_start;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
