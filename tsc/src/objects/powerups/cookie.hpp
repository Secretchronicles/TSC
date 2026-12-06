/***************************************************************************
 * cookie.hpp
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/

#ifndef TSC_COOKIE_HPP
#define TSC_COOKIE_HPP

#include "powerup.hpp"
#include "../../core/xml_attributes.hpp"
#include "../../scripting/objects/powerups/mrb_cookie.hpp"

namespace TSC {

    class cCookie : public cPowerUp {
    public:
        // constructor
        cCookie(cSprite_Manager* sprite_manager);
        // create from stream
        cCookie(XmlAttributes& attributes, cSprite_Manager* sprite_manager);
        // destructor
        virtual ~cCookie(void);

        // init defaults
        void Init(void);
        // copy
        cCookie* Create_Copy() const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Cookie"), &Scripting::rtTSC_Scriptable, this));
        }

        // Activates the item
        virtual void Activate(void);

        // update
        virtual void Update(void);

        float m_particle_counter;

        // node saving inherited

    protected:
        // save to stream
        // stream saving inherited
        virtual std::string Get_XML_Type_Name()
        {
            return "cookie";
        }
    };

} // namespace TSC

#endif
