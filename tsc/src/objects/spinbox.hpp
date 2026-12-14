/***************************************************************************
 * spinbox.h
 *
 * Copyright © 2003 - 2011 Florian Richter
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

#ifndef TSC_SPINBOX_HPP
#define TSC_SPINBOX_HPP

#include "../core/global_basic.hpp"
#include "../objects/box.hpp"
#include "../scripting/objects/boxes/mrb_spinbox.hpp"

namespace TSC {

    /* *** *** *** *** *** *** *** *** SpinBox *** *** *** *** *** *** *** *** *** */

    class SpinBox : public BaseBox {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_SPIN_BOX; }

        // constructor
        SpinBox(SpriteManager* sprite_manager);
        // create from stream
        SpinBox(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~SpinBox(void);

        // init defaults
        void Init(void);

        // copy
        SpinBox* Create_Copy() const override;

        // load from stream

        // load from savegame
        virtual void Load_From_Savegame(SaveLevelObject* save_object);
        // save to savegame
        virtual bool Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "SpinBox"), &Scripting::rtTSC_Scriptable, this));
        }

        // Activate the Spinning
        virtual void Activate(void);
        // Stop the Spinning
        void Stop(void);
        // update
        virtual void Update(void);

        // if update is valid for the current state
        virtual bool Is_Update_Valid(void);

        // spin counter
        float m_spin_counter;

        // if spinning
        bool m_spin;

        // Save below given XML node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

    private:
        void Set_Breakable(bool enabled);
        void Set_Broken();
        void Start_Spinning();
        bool m_breakable = false;
        bool m_broken = false;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
