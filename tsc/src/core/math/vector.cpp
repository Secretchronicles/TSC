/***************************************************************************
 * vector.cpp  -  vector class
 *
 * Copyright © 2006 - 2011 Florian Richter
 * Copyright (C) 2007 Clanlib Team ( original Vector class )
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

#include "../../core/global_basic.hpp"
#include "../../core/math/vector.hpp"

namespace TSC {

/* *** *** *** *** *** *** *** GLVector *** *** *** *** *** *** *** *** *** *** */

GLVector::GLVector(float pos_x /* = 0 */, float pos_y /* = 0 */, float pos_z /* = 0 */, float pos_w /* = 1 */)
{
    x = pos_x;
    y = pos_y;
    z = pos_z;
    w = pos_w;
}

GLVector::GLVector(const GLVector& v)
{
    x = v.x;
    y = v.y;
    z = v.z;
    w = v.w;
}

float GLVector::norm(void) const
{
    return static_cast<float>(sqrt(x * x + y * y + z * z));
}

void GLVector::normalize(void)
{
    float val = norm();

    if (val != 0) {
        x /= val;
        y /= val;
        z /= val;
    }
}

float GLVector::dot(const GLVector& v) const
{
    return x * v.x + y * v.y + z * v.z;
}

float GLVector::angle(const GLVector& v) const
{
    return acos(dot(v) / (norm() * v.norm()));
}

GLVector GLVector::cross(const GLVector& v) const
{
    GLVector tmp = GLVector(y * v.z - z * v.y, z * v.x - x * v.z, x * v.y - y * v.x);
    return tmp;
}

// quick hack, same as glRotatef(angle, a);
GLVector GLVector::rotate(float angle, const GLVector& a) const
{
    GLVector tmp = GLVector();

    float s = static_cast<float>(sin(angle));
    float c = static_cast<float>(cos(angle));

    tmp.x = x*(a.x*a.x*(1-c)+c)     + y*(a.x*a.y*(1-c)-a.z*s) + z*(a.x*a.z*(1-c)+a.y*s);
    tmp.y = x*(a.y*a.x*(1-c)+a.z*s) + y*(a.y*a.y*(1-c)+c)     + z*(a.y*a.z*(1-c)-a.x*s);
    tmp.z = x*(a.x*a.z*(1-c)-a.y*s) + y*(a.y*a.z*(1-c)+a.x*s) + z*(a.z*a.z*(1-c)+c);

    return tmp;
}

void GLVector::round(void)
{
    x = static_cast<float>(int(x + 0.5f));
    y = static_cast<float>(int(y + 0.5f));
    z = static_cast<float>(int(z + 0.5f));
    w = static_cast<float>(int(w + 0.5f));
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
