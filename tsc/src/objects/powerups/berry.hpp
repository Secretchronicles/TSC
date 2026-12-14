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

    class BerryVariant;

    class Berry : public PowerUp {
    public:
        SpriteType Get_Save_Type() const override { return Variant_Type(); }

        // constructor
        Berry(SpriteManager* sprite_manager);
        // create from stream
        Berry(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~Berry(void);

        // init defaults
        void Init(void);
        // copy
        Berry* Create_Copy() const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Berry"), &Scripting::rtTSC_Scriptable, this));
        }

        // Switch variants without replacing the sprite or its Ruby wrapper
        void Set_Type(SpriteType new_type);
        SpriteType Variant_Type() const;

        // Apply the item to its collector.
        void Apply_To_Player(LevelPlayer& player) override;

        // update
        virtual void Update(void);
        void Col_Move(float move_x, float move_y, bool real = false, bool force = false, bool check_on_ground = true) override;
        void Draw(SurfaceRequest* request = nullptr) override;

    protected:
        // collision with massive
        virtual void Handle_Collision_Massive(ObjectCollision* collision);
        // collision from a box
        virtual void Handle_Collision_Box(ObjectDirection cdirection, GLRect* r2, LevelPlayer* player);

    public:
        // glim animation modifier
        bool m_glim_mod;

        // Save to XML node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

    protected:
        virtual std::string Get_XML_Type_Name();

    private:
        const BerryVariant* m_variant = nullptr;
        float m_roll_angle = 0.0f;
    };

} // namespace TSC

#endif
