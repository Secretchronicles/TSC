#include "../../level/object_factory.hpp"
#include "scuba_supply.hpp"
#include "../../audio/audio.hpp"

#include "../../core/game_core.hpp"
#include "../../core/i18n.hpp"
#include "../../core/xml_attributes.hpp"
#include "../../level/level_player.hpp"

namespace TSC {

ScubaSupply::ScubaSupply(XmlAttributes& attributes, SpriteManager* manager)
    : PowerUp(attributes, manager), m_bottle(attributes.fetch<std::string>("type", "") == "air_bottle")
{
    m_type = m_bottle ? TYPE_AIR_BOTTLE : TYPE_SCUBA_GEAR;
    m_name = m_bottle ? _("Air bottle") : _("Scuba gear");
    Set_Image(pVideo->Get_Surface(m_bottle ? "game/items/air_bottle.png" : "game/items/scuba_gear.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

ScubaSupply* ScubaSupply::Create_Copy() const
{
    XmlAttributes attrs;
    attrs["type"] = m_bottle ? "air_bottle" : "scuba_gear";
    attrs["posx"] = float_to_string(m_start_pos_x);
    attrs["posy"] = float_to_string(m_start_pos_y);
    attrs["winged"] = bool_to_string(Has_Wings());
    return new ScubaSupply(attrs, m_sprite_manager);
}

std::string ScubaSupply::Get_XML_Type_Name()
{
    return m_bottle ? "air_bottle" : "scuba_gear";
}

void ScubaSupply::Activate()
{
    if (!m_active)
        return;

    PowerUp::Activate();
    if (!m_bottle)
        pLevel_Player->Set_Scuba_Gear(true);
    pLevel_Player->Refill_Air();
    pAudio->Play_Sound("item/mushroom_blue.wav");

    if (m_spawned)
        Destroy();
    else
        Set_Active(false);
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_scuba_gear = Register_Level_Object<ScubaSupply>("item", "scuba_gear");

const bool registered_air_bottle = Register_Level_Object<ScubaSupply>("item", "air_bottle");

} // namespace
} // namespace TSC
