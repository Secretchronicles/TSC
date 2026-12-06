/***************************************************************************
 * mushroom.hpp
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/

#ifndef TSC_MUSHROOM_HPP
#define TSC_MUSHROOM_HPP

#include "powerup.hpp"
#include "../../core/xml_attributes.hpp"
#include "../../scripting/objects/powerups/mrb_berry.hpp"

namespace TSC {

    class cMushroom : public cPowerUp {
    public:
        // constructor
        cMushroom(cSprite_Manager* sprite_manager);
        // create from stream
        cMushroom(XmlAttributes& attributes, cSprite_Manager* sprite_manager);
        // destructor
        virtual ~cMushroom(void);

        // init defaults
        void Init(void);
        // copy
        cMushroom* Create_Copy() const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Berry"), &Scripting::rtTSC_Scriptable, this));
        }

        // Set the Mushroom Type
        void Set_Type(SpriteType new_type);

        // Activates the item
        virtual void Activate(void);

        // update
        virtual void Update(void);

    protected:
        // collision with massive
        virtual void Handle_Collision_Massive(cObjectCollision* collision);
        // collision from a box
        virtual void Handle_Collision_Box(ObjectDirection cdirection, GL_rect* r2);

    public:
        // glim animation modifier
        bool m_glim_mod;

        // Save to XML node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

    protected:
        virtual std::string Get_XML_Type_Name();
    };

} // namespace TSC

#endif
