/***************************************************************************
 * level_save_load_event.cpp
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

#include "level_save_load_event.hpp"

#include <algorithm>

using namespace TSC;
using namespace TSC::Scripting;


namespace {

constexpr char handler_name_key[] = "__tsc_save_handler";

}

/**
 * `is_save' specifies if this is a save operation (true) or
 * a load operation (false).
 */
LevelSaveLoadEvent::LevelSaveLoadEvent(bool is_save)
{
    m_is_save = is_save;
}

std::string LevelSaveLoadEvent::Event_Name()
{
    return "save_load";
}

void LevelSaveLoadEvent::Run_MRuby_Callback(MRubyInterpreter* p_mruby, mrb_value callback)
{
    // For each handler registered, create one instance of ScriptData
    // and store it in the m_cpp_storage vector. Script developers
    // interact with `storage' (type Level::SaveSerializer) as the
    // mruby interface.
    mrb_state* p_state = p_mruby->Get_MRuby_State();
    const auto* name = p_mruby->Get_Save_Handler_Name(callback);
    mrb_value storage  = mrb_obj_new(p_state, mrb_class_get(p_state, "SaveSerializer"), 0, nullptr);
    mrb_int key        = p_mruby->Protect_From_GC(storage); // Ensure `storage' is not garbage-collected during callback run

    if (m_is_save) {
        mrb_funcall(p_state, callback, "call", 2, storage, mrb_true_value());
        // Keep the handler's slot even if it failed, so later unnamed records still match.
        auto& record = m_cpp_storage.emplace_back();
        if (!p_state->exc)
            record = std::move(*Get_Data_Ptr<ScriptData>(p_state, storage));
        if (name)
            record[handler_name_key] = {"string", *name};
    }
    else {
        const auto found = std::find_if(m_cpp_storage.begin(), m_cpp_storage.end(), [name](const auto& data) {
            const auto marker = data.find(handler_name_key);
            if (!name)
                return marker == data.end();
            return marker != data.end() && marker->second.second == *name;
        });
        if (found != m_cpp_storage.end()) {
            auto* data = Get_Data_Ptr<ScriptData>(p_state, storage);
            *data = std::move(*found);
            data->erase(handler_name_key);
            m_cpp_storage.erase(found);
        }

        mrb_funcall(p_state, callback, "call", 2, storage, mrb_false_value());
    }

    // rtTSC_Scriptable, which is used for Level::SaveSerializer,
    // has no free function defined, so manual deletion is required.
    delete Get_Data_Ptr<ScriptData>(p_state, storage);
    DATA_PTR(storage) = nullptr;
    p_mruby->Unprotect_From_GC(key); // GC can collect it now
}

/**
 * Returns the accumulated stored script data. Each event handler
 * for the SaveLoad event causes one entry in this vector.
 * Only useful for a save action after the event was fired.
 */
std::vector<ScriptData> LevelSaveLoadEvent::Get_Storage()
{
    return m_cpp_storage;
}

/**
 * Set the accumulated stored script data. Each event handler for the
 * SaveLoad event receives one entry from this vector. Only useful for
 * a load action before the event was fired.
 */
void LevelSaveLoadEvent::Set_Storage(const std::vector<ScriptData>& storage)
{
    m_cpp_storage = storage;
}
