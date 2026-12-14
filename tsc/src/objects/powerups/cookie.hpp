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

    class Cookie : public PowerUp {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_COOKIE; }

        // constructor
        Cookie(SpriteManager* sprite_manager);
        // create from stream
        Cookie(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~Cookie(void);

        // init defaults
        void Init(void);
        // copy
        Cookie* Create_Copy() const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Cookie"), &Scripting::rtTSC_Scriptable, this));
        }

        // Apply the item to its collector.
        void Apply_To_Player(LevelPlayer& player) override;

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
