/*
 * Copyright © 2026 The TSC Contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "sprite.hpp"
#include "../audio/audio.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/collection_records.hpp"
#include "../level/level_manager.hpp"
#include "../level/level_player.hpp"
#include "../level/object_factory.hpp"

namespace TSC {
namespace {

class LevelKey final : public Sprite {
public:
    LevelKey(XmlAttributes& attributes, SpriteManager* manager)
        : Sprite(manager, "item")
    {
        m_sprite_array = ARRAY_ACTIVE;
        m_massive_type = MASS_PASSIVE;
        m_pos_z = 0.041f;
        m_name = _("Level Key");
        Set_Image(pVideo->Get_Surface("game/items/level_key.png"), true);
        Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
    }

    SpriteType Get_Save_Type() const override { return TYPE_KEY; }

    void Update() override
    {
        if (!m_active || !m_sprite_manager || !pLevel_Manager ||
            Game_Mode != MODE_LEVEL || editor_enabled)
            return;

        SpriteList contacts;
        m_sprite_manager->Get_Colliding_Objects(contacts, m_col_rect, true, this);
        for (auto* object : contacts) {
            auto* player = dynamic_cast<LevelPlayer*>(object);
            if (!player || !player->m_active || player->m_alex_type == ALEX_DEAD ||
                player->m_sprite_manager != m_sprite_manager ||
                (player != pLevel_Player && !player->Is_Local_Partner() && player->Uses_Local_Controls()))
                continue;

            player->Collect_Key();
            if (m_spawned)
                Destroy();
            else
                Set_Active(false);
            pAudio->Play_Sound("item/jewel_1.ogg");
            break;
        }
    }

    LevelKey* Create_Copy() const override
    {
        XmlAttributes attributes;
        auto* key = new LevelKey(attributes, m_sprite_manager);
        key->Set_Pos(m_start_pos_x, m_start_pos_y, true);
        return key;
    }

protected:
    bool Saves_Position_And_Active_State() const override { return true; }
    std::string Get_XML_Type_Name() override { return "key"; }
};

const bool registered_level_key = Register_Level_Object<LevelKey>("item", "key");

} // namespace
} // namespace TSC
