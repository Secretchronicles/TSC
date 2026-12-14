/***************************************************************************
 * rescue_item.hpp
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

#ifndef TSC_RESCUE_ITEM_HPP
#define TSC_RESCUE_ITEM_HPP

#include "movingsprite.hpp"

namespace TSC {

    class RescueItem: public MovingSprite {
    public:
        SpriteType Get_Save_Type() const override { return Get_Item_Type(); }

        RescueItem(SpriteManager* sprite_manager);
        RescueItem(XmlAttributes& attributes, SpriteManager* sprite_manager);
        xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;
        virtual ~RescueItem();

        void Set_Item_Type(SpriteType type);
        SpriteType Get_Item_Type() const { return m_item_type; }

        virtual void Draw(SurfaceRequest* request = NULL);

        virtual bool Is_Update_Valid(void);
        virtual CollisionValidType Validate_Collision(Sprite* obj);
        virtual void Handle_out_of_Level(ObjectDirection dir);
    protected:
        virtual void Handle_Collision_Player(ObjectCollision* collision);

    private:
        SpriteType m_item_type = TYPE_UNDEFINED;
    };

}

#endif /* TSC_RESCUE_ITEM_HPP */
