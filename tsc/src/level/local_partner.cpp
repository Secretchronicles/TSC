/*
 * Copyright © 2026 The TSC Contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "level_player.hpp"
#include "level.hpp"
#include "../input/joystick.hpp"
#include "object_factory.hpp"
#include "../core/i18n.hpp"
#include "../core/game_core.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../user/savegame/save_level.hpp"

namespace TSC {
namespace {

class LocalPartner final : public LevelPlayer {
public:
    LocalPartner(XmlAttributes& attributes, SpriteManager* manager)
        : LevelPlayer(manager, "coop_player"),
          m_gamepad(attributes.fetch<unsigned int>("gamepad", 0))
    {
        Init();
        m_name = _("Local co-op player");
        Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
        Set_Actor_Joystick(m_gamepad);
    }

    bool Is_Local_Partner() const override { return true; }
    bool Is_Sprite_Managed() const override { return true; }

    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override
    {
        auto* node = MovingSprite::Save_To_XML_Node(parent);
        Add_Property(node, "gamepad", m_gamepad);
        return node;
    }

    bool Save_To_Savegame_XML_Node(xmlpp::Element* node) const override
    {
        MovingSprite::Save_To_Savegame_XML_Node(node);
        Add_Property(node, "coop_form", static_cast<int>(m_alex_type));
        Add_Property(node, "coop_temp_form", static_cast<int>(m_alex_type_temp_power));
        Add_Property(node, "coop_reserve", static_cast<int>(Get_Local_Reserve()));
        Add_Property(node, "coop_scuba", Has_Scuba_Gear());
        SaveLevelObject::Write_Float(node, "coop_invincible", m_invincible);
        SaveLevelObject::Write_Float(node, "coop_lemon", m_invincible_lemon);
        SaveLevelObject::Write_Float(node, "coop_ghost_time", m_ghost_time);
        SaveLevelObject::Write_Float(node, "coop_ghost_time_mod", m_ghost_time_mod);
        SaveLevelObject::Write_Float(node, "coop_invincible_mod", m_invincible_mod);
        SaveLevelObject::Write_Float(node, "coop_jump_power", m_jump_power);
        SaveLevelObject::Write_Float(node, "coop_shoot_counter", m_shoot_counter);
        Add_Property(node, "coop_parachute", m_parachute);
        SaveLevelObject::Write_Float(node, "coop_air", m_water_submerged);
        SaveLevelObject::Write_Float(node, "coop_quicksand", m_quicksand_submerged);
        return true;
    }

    void Load_From_Savegame(SaveLevelObject* state) override
    {
        const auto form = state->Read_Int("coop_form").value_or(ALEX_SMALL);
        if (form >= ALEX_DEAD && form <= ALEX_GHOST)
            Set_Type(static_cast<AlexType>(form), false, false);
        const auto temp = state->Read_Int("coop_temp_form").value_or(ALEX_DEAD);
        if (temp >= ALEX_DEAD && temp <= ALEX_GHOST)
            m_alex_type_temp_power = static_cast<AlexType>(temp);
        const auto reserve = state->Read_Int("coop_reserve").value_or(TYPE_UNDEFINED);
        if (reserve == TYPE_BERRY_GROWTH || reserve == TYPE_BERRY_ICE ||
            reserve == TYPE_FIREPLANT || reserve == TYPE_BERRY_GHOST)
            Set_Local_Reserve(static_cast<SpriteType>(reserve));
        Set_Scuba_Gear(state->Read_Int("coop_scuba") == 1);
        m_invincible = state->Read_Float("coop_invincible").value_or(0.0f);
        m_invincible_lemon = state->Read_Float("coop_lemon").value_or(0.0f);
        m_ghost_time = state->Read_Float("coop_ghost_time").value_or(0.0f);
        m_ghost_time_mod = state->Read_Float("coop_ghost_time_mod").value_or(0.0f);
        m_invincible_mod = state->Read_Float("coop_invincible_mod").value_or(0.0f);
        m_jump_power = state->Read_Float("coop_jump_power").value_or(0.0f);
        m_shoot_counter = state->Read_Float("coop_shoot_counter").value_or(0.0f);
        m_parachute = state->Read_Int("coop_parachute") == 1;
        m_water_submerged = state->Read_Float("coop_air").value_or(0.0f);
        m_quicksand_submerged = state->Read_Float("coop_quicksand").value_or(0.0f);
        MovingSprite::Load_From_Savegame(state);
        if (m_alex_type == ALEX_DEAD) {
            Set_Image_Num(ALEX_IMG_DEAD);
            Set_Massive_Type(MASS_PASSIVE);
        }
        else {
            Set_Image_Num(Get_Image() + m_direction);
        }
    }

protected:
    LocalPartner* Create_Copy() const override
    {
        XmlAttributes attributes;
        attributes["gamepad"] = std::to_string(m_gamepad);
        auto* partner = new LocalPartner(attributes, m_sprite_manager);
        partner->Set_Pos(m_start_pos_x, m_start_pos_y, true);
        return partner;
    }

    std::string Get_XML_Type_Name() override { return "local_partner"; }

private:
    unsigned int m_gamepad;
};

const bool registered_local_partner = Register_Level_Object("coop_player", "",
    [](XmlAttributes& attributes, int, SpriteManager* manager) -> std::vector<Sprite*> {
        if (manager && manager->Get_Local_Partner())
            return {};
        return {new LocalPartner(attributes, manager)};
    });

} // namespace

void Level::Add_Local_Partner()
{
    // Keep an authored start or the partner restored from a saved game.
    if (m_sprite_manager->Get_Local_Partner())
        return;

    unsigned int slot = pJoystick->m_current_joystick;
    if (slot >= sf::Joystick::Count || !sf::Joystick::isConnected(slot)) {
        slot = 0;
        while (slot < sf::Joystick::Count && !sf::Joystick::isConnected(slot))
            ++slot;
        if (slot == sf::Joystick::Count)
            slot = 0; // A gamepad may be plugged in after the level starts.
    }
    XmlAttributes attributes;
    attributes["gamepad"] = std::to_string(slot);
    auto partner = std::make_unique<LocalPartner>(attributes, m_sprite_manager);
    partner->Set_Spawned(true);
    partner->Set_Pos(pLevel_Player->m_pos_x, pLevel_Player->m_pos_y, true);
    partner->Set_Direction(pLevel_Player->m_direction, true);
    m_sprite_manager->Add(partner.get());
    partner.release();
}

} // namespace TSC
