/***************************************************************************
 * crate.hpp - boxes you can move around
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

#ifndef TSC_CRATE_HPP
#define TSC_CRATE_HPP
#include "movingsprite.hpp"
#include "../core/global_basic.hpp"
#include "../core/xml_attributes.hpp"
#include "../scripting/objects/specials/mrb_crate.hpp"

namespace TSC {

    enum CrateState {
        CRATE_DEAD = 0,
        CRATE_STAND = 1,
        CRATE_SLIDE = 2
    };

    /**
     * Box that can be moved around by Alex.
     */
    class Crate: public MovingSprite {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_CRATE; }

        // contructor
        Crate(SpriteManager* p_sprite_manager);
        Crate(XmlAttributes& attributes, SpriteManager* p_sprite_manager);
        virtual ~Crate();

        void Load_From_Savegame(SaveLevelObject* save_object) override;
        bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Crate"), &Scripting::rtTSC_Scriptable, this));
        }

        virtual void Update();
        Crate* Create_Copy() const override;
        /*virtual void Draw(SurfaceRequest* p_request = NULL);*/

        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

    protected:
        virtual void Handle_Collision_Player(ObjectCollision* p_collision);
    public:
        virtual void Handle_out_of_Level(ObjectDirection dir);

        // Destroys the crate with a nice animation.
        void Smash();

    protected:
        virtual std::string Get_XML_Type_Name();

    private:
        void Init();
        void Smash_Animation();

        CrateState m_crate_state;
    };

}

#endif
