/***************************************************************************
 * errors.cpp - Exceptions used in TSC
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

#include "errors.hpp"

using namespace TSC;

TSCError::TSCError()
    : std::runtime_error("Unknown TSC exception.")
{
}

XmlKeyDoesNotExist::XmlKeyDoesNotExist(std::string key)
    : TSCError("XML key '" + key + "' does not exist!"), m_key(std::move(key))
{
}

std::string XmlKeyDoesNotExist::Get_Key()
{
    return m_key;
}

InvalidSavegameError::InvalidSavegameError(unsigned int slot, std::string message)
    : TSCError(message), m_slot(slot)
{
}

RestartedXmlParserError::RestartedXmlParserError()
    : TSCError("Restarted a one-time XML parser!")
{
}

InvalidMovingStateError::InvalidMovingStateError(MovingSpriteState state)
    : TSCError("Invalid moving state '" + std::to_string(state) + "' for this object!")
{
}

EditorSpriteCopyFailedError::EditorSpriteCopyFailedError(Sprite* p_sprite)
    : EditorError("Editor sprite '" + p_sprite->Create_Name() + "' copy failed!"),
      mp_sprite(p_sprite)
{
}

Sprite* EditorSpriteCopyFailedError::Get_Sprite()
{
    return mp_sprite;
}
