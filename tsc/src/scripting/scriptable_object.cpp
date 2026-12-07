/***************************************************************************
 * scriptable_object.cpp - Baseclass for everything that can be scripted.
 *
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "scriptable_object.hpp"

using namespace TSC;
using namespace TSC::Scripting;

/* Sublevels have independent mruby interpreters, but use some of the same
 * C++ objects, such as the player. Keep their callbacks separate and erase
 * each interpreter's callbacks before its mruby objects are destroyed. */

ScriptableObject::ScriptableObject() = default;
ScriptableObject::~ScriptableObject() = default;

void ScriptableObject::clear_event_handlers(mrb_state* state)
{
    m_callbacks.erase(state);
}

void ScriptableObject::register_event_handler(mrb_state* state, const std::string& evtname, mrb_value callback)
{
    m_callbacks[state][evtname].push_back(callback);
}

const std::vector<mrb_value>& ScriptableObject::event_handlers(mrb_state* state, const std::string& evtname) const
{
    static const std::vector<mrb_value> empty;
    const auto interpreter = m_callbacks.find(state);
    if (interpreter == m_callbacks.end())
        return empty;
    const auto event = interpreter->second.find(evtname);
    return event == interpreter->second.end() ? empty : event->second;
}
