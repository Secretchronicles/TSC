#include "../../level/object_factory.hpp"
#include "wind_charm.hpp"

#include "../../audio/audio.hpp"
#include "../../core/i18n.hpp"
#include "../../core/xml_attributes.hpp"
#include "../../level/level_player.hpp"

namespace TSC {

WindCharm::WindCharm(XmlAttributes& attributes, SpriteManager* manager)
    : PowerUp(attributes, manager)
{
    m_type = TYPE_WIND_CHARM;
    m_name = _("Wind charm");
    Set_Image(pVideo->Get_Surface("animation/particles/cloud.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

WindCharm* WindCharm::Create_Copy() const
{
    XmlAttributes attrs;
    attrs["posx"] = float_to_string(m_start_pos_x);
    attrs["posy"] = float_to_string(m_start_pos_y);
    attrs["winged"] = bool_to_string(Has_Wings());
    return new WindCharm(attrs, m_sprite_manager);
}

std::string WindCharm::Get_XML_Type_Name()
{
    return "wind_charm";
}

void WindCharm::Activate()
{
    if (!m_active)
        return;

    PowerUp::Activate();
    pLevel_Player->Set_Type(ALEX_CAPE);
    if (m_spawned)
        Destroy();
    else
        Set_Active(false);
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_wind_charm = Register_Level_Object<WindCharm>("item", "wind_charm");

} // namespace
} // namespace TSC
