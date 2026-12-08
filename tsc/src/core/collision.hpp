/***************************************************************************
 * collision.h
 *
 * Copyright © 2005 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 * Copyright (C) 2005 Amir Taaki ( Circle Collision tests ) - MIT License
 * Copyright (C) 2005 Magnus Norddahl ( Line Collision tests ) - BSD License
 ***************************************************************************/
/*
   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#ifndef TSC_COLLISION_HPP
#define TSC_COLLISION_HPP

#include <cstdint>

#include "../core/global_basic.hpp"
#include "../core/global_game.hpp"
#include "../core/obj_manager.hpp"
#include "../core/math/rect.hpp"
#include "math/circle.hpp"

namespace TSC {

    /* *** *** *** *** *** *** *** ObjectCollision *** *** *** *** *** *** *** *** *** *** */

// Object collision data
    class ObjectCollision {
    public:
        ObjectCollision(void);
        ~ObjectCollision(void);

        /* Set the collision direction
         * base - the base sprite
         * col - the colliding sprite
        */
        void Set_Direction(const Sprite* base, const Sprite* col);

        void Set_Target(Sprite& target, int index);

        // Refresh the cached array index and reject a contact whose target is gone.
        bool Resolve_Target(SpriteManager* manager);

        // valid type
        CollisionValidType m_valid_type;

        /* if true this is a receiving collision
         * and not a normal self detected collision
        */
        bool m_received;

        // Both objects have already been notified through the Ruby touch event.
        bool m_touch_notified = false;

        // the object colliding with (only use it in the same frame for now !)
        Sprite* m_obj;
        // colliding object number
        int m_number;
        // Runtime identity changes when the target leaves its scene, changes active state, or is replaced.
        std::uint64_t m_target_id = 0;

        // direction
        ObjectDirection m_direction;
        // Colliding object array type
        ArrayType m_array;
    };

    typedef vector<ObjectCollision*> ObjectCollisionList;

    /* *** *** *** *** *** *** *** ObjectCollisionType *** *** *** *** *** *** *** *** *** *** */

// collision type class
    class ObjectCollisionType : public ObjectManager<ObjectCollision> {
    public:
        ObjectCollisionType(void);
        virtual ~ObjectCollisionType(void);

        // Add an object collision
        virtual void Add(ObjectCollision* obj);

        // returns true if the given object was found in the list
        bool Is_Included(const Sprite* obj);
        // returns true if the given array type was found in the list
        bool Is_Included(const ArrayType type);
        // returns true if the sprite type was found in the list
        bool Is_Included(const SpriteType type);
        // returns true if the validation type was found in the list
        bool Is_Included(const CollisionValidType type);

        // returns the first found sprite if the given array type was found
        ObjectCollision* Find_First(const ArrayType type);
        // returns the first found sprite if the given sprite type was found
        ObjectCollision* Find_First(const SpriteType type);
    };

    /* *** *** *** *** *** *** *** functions *** *** *** *** *** *** *** *** *** *** */

    /* Returns the collision direction
     * base - the base sprite
     * col - the colliding sprite
    */
    ObjectDirection Get_Collision_Direction(const Sprite* base, const Sprite* col);

// returns true if a collision is on the top
    inline bool Is_Collision_Top(const GLRect& base_rect, const GLRect& col_rect)
    {
        if (base_rect.m_y + 1 >= col_rect.m_y + col_rect.m_h && base_rect.m_x < col_rect.m_x + col_rect.m_w && base_rect.m_x + base_rect.m_w > col_rect.m_x) {
            return true;
        }

        return false;
    };
// returns true if a collision is on the bottom
    inline bool Is_Collision_Bottom(const GLRect& base_rect, const GLRect& col_rect)
    {
        if (base_rect.m_y + base_rect.m_h - 1 <= col_rect.m_y && base_rect.m_x < col_rect.m_x + col_rect.m_w && base_rect.m_x + base_rect.m_w > col_rect.m_x) {
            return true;
        }

        return false;
    };
// returns true if a collision is on the left
    inline bool Is_Collision_Left(const GLRect& base_rect, const GLRect& col_rect)
    {
        if (base_rect.m_x + 1 >= col_rect.m_x + col_rect.m_w && base_rect.m_y < col_rect.m_y + col_rect.m_h && base_rect.m_y + base_rect.m_h > col_rect.m_y) {
            return true;
        }

        return false;
    };
// returns true if a collision is on the right
    inline bool Is_Collision_Right(const GLRect& base_rect, const GLRect& col_rect)
    {
        if (base_rect.m_x + base_rect.m_w - 1 <= col_rect.m_x && base_rect.m_y < col_rect.m_y + col_rect.m_h && base_rect.m_y + base_rect.m_h > col_rect.m_y) {
            return true;
        }

        return false;
    };

    /*
     * Bounding box collision test
     * Checks if the first rect intersects with the second
    */
    inline bool Col_Box(const sf::IntRect& a, const GLRect& b)
    {
        // check if their bounding boxes touch
        if (b.m_x + b.m_w < a.position.x) {
            return false;
        }
        if (b.m_x > a.position.x + a.size.x) {
            return false;
        }

        if (b.m_y + b.m_h < a.position.y) {
            return false;
        }
        if (b.m_y > a.position.y + a.size.y) {
            return false;
        }

        // bounding boxes intersect
        return true;
    };

    /*
     * Bounding box collision test (sf::IntRect)
     * Checks if the first rect intersects completely with the second
    */
    inline bool Col_Box_full(const sf::IntRect& a, const sf::IntRect& b)
    {
        if (a.position.x <= b.position.x) {
            return false;
        }
        if (a.position.x + a.size.x >= b.position.x + b.size.x) {
            return false;
        }
        if (a.position.y <= b.position.y) {
            return false;
        }
        if (a.position.y + a.size.y >= b.position.y + b.size.y) {
            return false;
        }

        return true;
    };

    /*
     * tests whether 2 circles intersect
     *
     * Parameters:
     * circle1 - center (x1,y1) with radius r1
     * circle2 - center (x2,y2) with radius r2
     * (allow distance between circles of offset)
    */
    bool Col_Circle(float x1, float y1, float r1, float x2, float y2, float r2, int offset = 1);
    /*
     * a circle intersection detection algorithm that will use
     * the position of the center of the surface as the center of
     * the circle and approximate the radius using the width and height
     * of the surface (for example a rect of 4x6 would have r = 2.5).
    */

    bool Col_Circle(GLSurface* a, float x1, float y1, GLSurface* b, float x2, float y2, int offset);
    bool Col_Circle(const GLCircle& c, const GLRect& r, int offset = 1);

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
