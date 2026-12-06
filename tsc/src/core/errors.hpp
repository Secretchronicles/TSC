/***************************************************************************
 * errors.hpp - Exceptions used in TSC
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

#ifndef TSC_ERRORS_HPP
#define TSC_ERRORS_HPP
#include "global_game.hpp"
#include "../objects/movingsprite.hpp"
#include <stdexcept>

namespace TSC {

    /** Base class of all TSC-related exceptions. */
    class TSCError : public std::runtime_error {
    public:
        TSCError();
        using std::runtime_error::runtime_error;
    };

    class ConfigurationError : public TSCError {
    public:
        using TSCError::TSCError;
    };

    /** An expected XML key is missing. */
    class XmlKeyDoesNotExist : public TSCError {
    public:
        explicit XmlKeyDoesNotExist(std::string key);
        std::string Get_Key();

    private:
        std::string m_key;
    };

    class NotImplementedError : public TSCError {
    public:
        using TSCError::TSCError;
    };

    class InvalidLevelError : public TSCError {
    public:
        using TSCError::TSCError;
    };

    class InvalidSavegameError : public TSCError {
    public:
        InvalidSavegameError(unsigned int slot, std::string message);
        unsigned int Get_Slot() const { return m_slot; }

    private:
        unsigned int m_slot;
    };

    class RestartedXmlParserError : public TSCError {
    public:
        RestartedXmlParserError();
    };

    class InvalidMovingStateError : public TSCError {
    public:
        explicit InvalidMovingStateError(MovingSpriteState state);
    };

    class EditorError : public TSCError {
    public:
        using TSCError::TSCError;
    };

    class EditorSpriteCopyFailedError : public EditorError {
    public:
        explicit EditorSpriteCopyFailedError(Sprite* p_sprite);
        Sprite* Get_Sprite();

    private:
        Sprite* mp_sprite;
    };

}

#endif
