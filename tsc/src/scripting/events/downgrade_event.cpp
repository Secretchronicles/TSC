/***************************************************************************
 * downgrade_event.cpp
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

#include "downgrade_event.hpp"

using namespace TSC;
using namespace TSC::Scripting;

DowngradeEvent::DowngradeEvent(int downgrades, int max_downgrades)
{
    m_downgrades = downgrades;
    m_max_downgrades = max_downgrades;
}

std::string DowngradeEvent::Event_Name()
{
    return "downgrade";
}

int DowngradeEvent::Get_Downgrades()
{
    return m_downgrades;
}

int DowngradeEvent::Get_Max_Downgrades()
{
    return m_max_downgrades;
}

void DowngradeEvent::Run_MRuby_Callback(MRubyInterpreter* p_mruby, mrb_value callback)
{
    mrb_funcall(p_mruby->Get_MRuby_State(),
                callback,
                "call",
                2,
                mrb_fixnum_value(m_downgrades),
                mrb_fixnum_value(m_max_downgrades));
}
