/***************************************************************************
 * size.h
 *
 * Copyright © 2008 - 2011 Florian Richter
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

#ifndef TSC_SIZE_HPP
#define TSC_SIZE_HPP

#include "../../core/global_game.hpp"

namespace TSC {

    /* *** *** *** *** *** *** *** SizeInt *** *** *** *** *** *** *** *** *** *** */

// class for width and height in int
    class SizeInt {
    public:
        SizeInt(void)
        {
            m_width = 0;
            m_height = 0;
        }

        SizeInt(int width, int height)
            : m_width(width), m_height(height) {}

        inline bool operator == (const SizeInt& other) const
        {
            return (m_width == other.m_width) && (m_height == other.m_height);
        }

        inline bool operator != (const SizeInt& other) const
        {
            return (m_width != other.m_width) || (m_height != other.m_height);
        }

        int m_width, m_height;
    };

    /* *** *** *** *** *** *** *** SizeFloat *** *** *** *** *** *** *** *** *** *** */

// class for width and height in float
    class SizeFloat {
    public:
        SizeFloat(void)
        {
            m_width = 0;
            m_height = 0;
        }

        SizeFloat(float width, float height)
            : m_width(width), m_height(height) {}

        inline bool operator == (const SizeFloat& other) const
        {
            return Is_Float_Equal(m_width, other.m_width) && Is_Float_Equal(m_height, other.m_height);
        }

        inline bool operator != (const SizeFloat& other) const
        {
            return !Is_Float_Equal(m_width, other.m_width) || !Is_Float_Equal(m_height, other.m_height);
        }

        float m_width, m_height;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
