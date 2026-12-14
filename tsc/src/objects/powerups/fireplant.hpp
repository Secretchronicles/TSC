/***************************************************************************
 * fireplant.hpp
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/

#ifndef TSC_FIREPLANT_HPP
#define TSC_FIREPLANT_HPP

#include "powerup.hpp"
#include "../../core/xml_attributes.hpp"
#include "../../scripting/objects/powerups/mrb_fireberry.hpp"

namespace TSC {

    class FirePlant : public PowerUp {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_FIREPLANT; }

        // constructor
        FirePlant(SpriteManager* sprite_manager);
        // create from stream
        FirePlant(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~FirePlant(void);

        // init defaults
        void Init(void);
        // copy
        FirePlant* Create_Copy() const override;


        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Fireberry"), &Scripting::rtTSC_Scriptable, this));
        }

        // Apply the item to its collector.
        void Apply_To_Player(LevelPlayer& player) override;

        // update
        virtual void Update(void);

        float m_particle_counter;

        // node saving inherited

    protected:
        virtual std::string Get_XML_Type_Name()
        {
            return "fireplant";
        }
    };

} // namespace TSC

#endif
