/***************************************************************************
 * mrb_uids.hpp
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

#ifndef TSC_SCRIPTING_UIDS_HPP
#define TSC_SCRIPTING_UIDS_HPP
#include "../scripting.hpp"

namespace TSC {
    class Sprite;
    class SpriteManager;

    namespace Scripting {
        void Init_UIDS(mrb_state* p_state);
        SpriteManager* Get_Script_Sprite_Manager(mrb_state* p_state);
        void Add_Script_Sprite(mrb_state* p_state, mrb_value wrapper, Sprite* sprite);
        void Invalidate_Cached_Scene_Player(mrb_state* p_state);
        void Invalidate_Cached_Sprite(mrb_state* p_state, const Sprite* sprite);
    }
}

#endif
