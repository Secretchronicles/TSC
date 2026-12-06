/***************************************************************************
 * berry.hpp
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/

#ifndef TSC_BERRY_HPP
#define TSC_BERRY_HPP

#include "powerup.hpp"
#include "../../core/xml_attributes.hpp"
#include "../../scripting/objects/powerups/mrb_berry.hpp"

namespace TSC {

    class Berry_Variant;

    class cBerry : public cPowerUp {
    public:
        // constructor
        cBerry(cSprite_Manager* sprite_manager);
        // create from stream
        cBerry(XmlAttributes& attributes, cSprite_Manager* sprite_manager);
        // destructor
        virtual ~cBerry(void);

        // init defaults
        void Init(void);
        // copy
        cBerry* Create_Copy() const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Berry"), &Scripting::rtTSC_Scriptable, this));
        }

        // Switch variants without replacing the sprite or its Ruby wrapper
        void Set_Type(SpriteType new_type);

        // Activates the item
        virtual void Activate(void);

        // update
        virtual void Update(void);
        void Col_Move(float move_x, float move_y, bool real = false, bool force = false, bool check_on_ground = true) override;
        void Draw(cSurface_Request* request = nullptr) override;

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

    private:
        const Berry_Variant* m_variant = nullptr;
        float m_roll_angle = 0.0f;
    };

} // namespace TSC

#endif
