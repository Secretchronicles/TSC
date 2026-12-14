/***************************************************************************
 * lava.hpp  -  class for lava blocks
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

#ifndef TSC_LAVA_HPP
#define TSC_LAVA_HPP
#include "movingsprite.hpp"

namespace TSC {

    class Lava: public MovingSprite {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_ACTIVE_SPRITE; }

        Lava(SpriteManager* p_sprite_manager, bool full_tile = false);
        Lava(XmlAttributes& attributes, SpriteManager* p_sprite_manager);
        virtual ~Lava();

        Lava* Create_Copy() const override;
        virtual void Update();
        void Set_Image(GLSurface* image, bool new_start_image = false, bool delete_image = false) override;
        virtual void Draw(SurfaceRequest* p_request = NULL);

        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

        void Set_Massive_Type(MassiveType type);

    protected:
        virtual void Handle_Collision_Player(ObjectCollision* p_collision);
        virtual void Handle_Collision_Enemy(ObjectCollision* p_collision);

    protected:
        virtual std::string Get_XML_Type_Name();

    private:
        void Init();
        const bool m_full_tile;
        const std::string m_layer;
    };

}

#endif
