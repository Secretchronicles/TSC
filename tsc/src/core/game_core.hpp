/***************************************************************************
 * game_core.h
 *
 * Copyright © 2005 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/
/*
 *   This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef TSC_GAME_CORE_HPP
#define TSC_GAME_CORE_HPP

#include "../core/property_helper.hpp"
#include "../objects/sprite.hpp"
#include "../core/camera.hpp"
#include <unordered_map>

namespace TSC {

    /* *** *** *** *** *** *** *** *** Variables *** *** *** *** *** *** *** *** *** */

// quit game if true
    extern bool game_exit;
// reset game if true
    extern bool game_reset;
// current Game Mode
    extern GameMode Game_Mode;
// current Game Mode Type
    extern GameModeType Game_Mode_Type;
// next global Game Action
    extern GameAction Game_Action;
// In-memory arguments for each stage of a game action.
    class GameActionData {
    public:
        void add(std::string key, std::string value);
        bool exists(const std::string& key) const;
        std::string getValueAsString(const std::string& key) const;
        bool getValueAsBool(const std::string& key, bool fallback = false) const;
        int getValueAsInteger(const std::string& key, int fallback = 0) const;
        float getValueAsFloat(const std::string& key, float fallback = 0.0f) const;

    private:
        std::unordered_map<std::string, std::string> m_values;
    };

    extern GameActionData Game_Action_Data_Start;
    extern GameActionData Game_Action_Data_Middle;
    extern GameActionData Game_Action_Data_End;
// Game Action pointer
    extern void* Game_Action_ptr;

// internal game resolution and is used for global scaling
    extern const int game_res_w;
    extern const int game_res_h;

// global debugging
    extern bool game_debug;
    extern bool game_debug_performance;

// global up scale ( f.e. default image scale )
    extern float global_upscalex;
    extern float global_upscaley;

// The global editor enabled variables prevent including additional editor header files
// if editor is enabled for the current game mode
    extern bool editor_enabled;
// if level editor is active
    extern bool editor_level_enabled;
// if world editor is active
    extern bool editor_world_enabled;

// Active camera class
    extern cCamera* pActive_Camera;
// Active player
    extern cSprite* pActive_Player;


    /* *** *** *** *** *** *** *** Functions *** *** *** *** *** *** *** *** *** *** */

    /// Return the number of milliseconds since the start of TSC.
    uint32_t TSC_GetTicks();

// Handle game events
    void Handle_Game_Events(void);
// Handle generic game events
    void Handle_Generic_Game_Events(const GameActionData& Current_Game_Action_Data);
    /* Leave the current game mode state
     * mostly to prepare for a new game mode
    */
    void Leave_Game_Mode(const GameMode next_mode);
    /* Enter the given game mode
     * handles/changes game mode specific managers and objects
    */
    void Enter_Game_Mode(const GameMode new_mode);

// Clear the complete input event queue
    void Clear_Input_Events(void);

    /* Preload the common images into the image manager
     * draw_gui : if set use the loading screen gui for drawing
     */
    void Preload_Images(bool draw_gui = false);

    /* Preload the common sounds into the sound manager
     * draw_gui : if set use the loading screen gui for drawing
     */
    void Preload_Sounds(bool draw_gui = false);

/// Add a <property> node below the given XML node.
    void Add_Property(xmlpp::Element* p_element, const Glib::ustring& name, const Glib::ustring& value);

    inline void Add_Property(xmlpp::Element* p_element, const Glib::ustring& name, int value)
    {
        Add_Property(p_element, name, int_to_string(value));
    }
    inline void Add_Property(xmlpp::Element* p_element, const Glib::ustring& name, uint64_t value)
    {
        Add_Property(p_element, name, int64_to_string(value));
    }
    inline void Add_Property(xmlpp::Element* p_element, const Glib::ustring& name, long value)
    {
        Add_Property(p_element, name, long_to_string(value));
    }
    inline void Add_Property(xmlpp::Element* p_element, const Glib::ustring& name, float value)
    {
        Add_Property(p_element, name, float_to_string(value));
    }
    inline void Add_Property(xmlpp::Element* p_element, const Glib::ustring& name, bool value)
    {
        Add_Property(p_element, name, bool_to_string(value));
    }
    inline void Add_Property(xmlpp::Element* p_element, const Glib::ustring& name, unsigned int value)
    {
        Add_Property(p_element, name, uint_to_string(value));
    }
    inline void Add_Property(xmlpp::Element* p_element, const Glib::ustring& name, sf::Keyboard::Key value)
    {
        Add_Property(p_element, name, int_to_string(static_cast<int>(value)));
    }
    inline void Add_Property(xmlpp::Element* p_element, const Glib::ustring& name, sf::Joystick::Axis value)
    {
        Add_Property(p_element, name, int_to_string(static_cast<int>(value)));
    }

// Replace a property if it exists (or add it if it does not exist)
    void Replace_Property(xmlpp::Element* p_element, const Glib::ustring& name, const Glib::ustring& value);

    inline void Replace_Property(xmlpp::Element* p_element, const Glib::ustring& name, int value)
    {
        Replace_Property(p_element, name, int_to_string(value));
    }
    inline void Replace_Property(xmlpp::Element* p_element, const Glib::ustring& name, uint64_t value)
    {
        Replace_Property(p_element, name, int64_to_string(value));
    }
    inline void Replace_Property(xmlpp::Element* p_element, const Glib::ustring& name, long value)
    {
        Replace_Property(p_element, name, long_to_string(value));
    }
    inline void Replace_Property(xmlpp::Element* p_element, const Glib::ustring& name, float value)
    {
        Replace_Property(p_element, name, float_to_string(value));
    }
    inline void Replace_Property(xmlpp::Element* p_element, const Glib::ustring& name, bool value)
    {
        Replace_Property(p_element, name, bool_to_string(value));
    }
    inline void Replace_Property(xmlpp::Element* p_element, const Glib::ustring& name, unsigned int value)
    {
        Replace_Property(p_element, name, uint_to_string(value));
    }
    inline void Replace_Property(xmlpp::Element* p_element, const Glib::ustring& name, sf::Keyboard::Key value)
    {
        Replace_Property(p_element, name, int_to_string(static_cast<int>(value)));
    }
    inline void Replace_Property(xmlpp::Element* p_element, const Glib::ustring& name, sf::Joystick::Axis value)
    {
        Replace_Property(p_element, name, int_to_string(static_cast<int>(value)));
    }

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
