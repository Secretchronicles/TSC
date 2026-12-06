/***************************************************************************
 * lemon.hpp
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

#ifndef TSC_LEMON_HPP
#define TSC_LEMON_HPP

#include "../../core/global_basic.hpp"
#include "powerup.hpp"
#include "../../scripting/objects/powerups/mrb_lemon.hpp"

namespace TSC {

    /* *** *** *** *** *** Star *** *** *** *** *** *** *** *** *** *** *** *** */

    class cLemon : public cPowerUp {
    public:
        // constructor
        cLemon(cSprite_Manager* sprite_manager);
        // create from stream
        cLemon(XmlAttributes& attributes, cSprite_Manager* sprite_manager);
        // destructor
        virtual ~cLemon(void);

        // init defaults
        void Init(void);
        // copy
        cLemon* Create_Copy() const override;


        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Lemon"), &Scripting::rtTSC_Scriptable, this));
        }

        // Activate the lemon
        void Activate(void);

        // update the Star
        virtual void Update(void);
        // draw the Star
        virtual void Draw(cSurface_Request* request = NULL);

        // Adds Star Particles
        void Generate_Particles(float x = 0.0f, float y = 0.0f, bool random = true, unsigned int quota = 2) const;

    protected:
        // collision with massive
        virtual void Handle_Collision_Massive(cObjectCollision* collision);

    public:
        // small stars animation counter
        float m_anim_counter;

        // glim animation modifier
        bool m_glim_mod;
        // glim animation counter
        float m_glim_counter;

        // node saving inherited

    protected:
        virtual std::string Get_XML_Type_Name()
        {
            return "lemon";
        }
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
