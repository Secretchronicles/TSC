/***************************************************************************
 * bonusbox.h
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

#ifndef TSC_BONUSBOX_HPP
#define TSC_BONUSBOX_HPP

#include <optional>

#include "../core/global_basic.hpp"
#include "../core/xml_attributes.hpp"
#include "../objects/box.hpp"
#include "../objects/powerups/powerup.hpp"
#include "../scripting/objects/boxes/mrb_bonusbox.hpp"

namespace TSC {

    /* *** *** *** *** *** *** *** *** BonusBox *** *** *** *** *** *** *** *** *** */

    class BonusBox : public BaseBox {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_BONUS_BOX; }

        // constructor
        BonusBox(SpriteManager* sprite_manager);
        // create from stream
        BonusBox(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~BonusBox(void);

        // init defaults
        void Init(void);

        // copy
        BonusBox* Create_Copy() const override;

        void Load_From_Savegame(SaveLevelObject* save) override;
        bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "BonusBox"), &Scripting::rtTSC_Scriptable, this));
        }

        // sets the count this object can be activated
        virtual void Set_Useable_Count(int count, bool new_startcount = false);
        /* Set the bonus type
         * TYPE_UNDEFINED           for empty
         * TYPE_BERRY_GROWTH    for Mushroom
         * TYPE_FIREPLANT           for Mushroom or Fireplant
         * TYPE_BERRY_ICE       for Mushroom or Blue Mushroom
         * TYPE_BERRY_GHOST      for Mushroom or Ghost Mushroom
         * TYPE_BERRY_LIFE     for 1-UP Mushroom
         * TYPE_LEMON                for Lemon
         * TYPE_JEWEL           for Jewel
         * TYPE_BERRY_POISON     for Poison Mushroom
        */
        void Set_Bonus_Type(SpriteType bonus_type);
        /* Set if to force the best possible item
         * and not to use lower items automatically
        */
        void Set_Force_Best_Item(bool enable);
        // Change the color of jewel contents.
        void Set_Jewel_Color(DefaultColor new_color);
        std::optional<DefaultColor> Get_Jewel_Color() const;

        // Activates the bonus item
        virtual void Activate(void);
        void Activate_For_Player(LevelPlayer& player) override;

        // update
        virtual void Update(void);
        // draw
        virtual void Draw(SurfaceRequest* request = NULL);

        // if update is valid for the current state
        virtual bool Is_Update_Valid();

        // editor activation
        virtual void Editor_Activate(void);
        // editor deactivation
        virtual void Editor_Deactivate(void);
        // editor state update
        virtual void Editor_State_Update(void);
        // editor animation option selected event
        bool Editor_Animation_Select(const CEGUI::EventArgs& event);
        // editor item option selected event
        bool Editor_Item_Select(const CEGUI::EventArgs& event);
        // editor force best item option selected event
        bool Editor_Force_best_item_Select(const CEGUI::EventArgs& event);
        // editor gold color option selected event
        bool Editor_Jewel_Color_Select(const CEGUI::EventArgs& event);

        CEGUI::Combobox* mp_force_best_item_box;
        CEGUI::Combobox* mp_jewel_color_box;

        // force best possible item
        bool m_force_best_item;

        /* active items
         * list of active item is available
         * and gets added to the level objects if finished
        */
        vector<PowerUp*> m_active_items;

        // Save to node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

    private:
        void Activate_With_Player(LevelPlayer* player);

        // Ruby and the editor can change a box's contents without replacing the box.
        struct JewelContents {
            DefaultColor color = COL_BLUE;

            GLSurface* Image() const;
            const char* Name() const;
            void Spawn(const BonusBox& box, LevelPlayer* player) const;
        };

        std::optional<JewelContents> m_jewel;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
