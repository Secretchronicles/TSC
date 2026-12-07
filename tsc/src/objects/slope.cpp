#include "slope.hpp"

#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/object_factory.hpp"

#include <algorithm>

namespace TSC {

Slope::Slope(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "slope"),
      m_ascending_right(attributes.fetch<std::string>("rise", "right") != "left")
{
    m_type = TYPE_SLOPE;
    m_sprite_array = ARRAY_MASSIVE;
    m_massive_type = MASS_MASSIVE;
    m_can_be_ground = true;
    m_pos_z = m_pos_z_massive_start;
    m_name = m_ascending_right ? _("Slope rising right") : _("Slope rising left");
    Set_Image(pVideo->Get_Surface(m_ascending_right ? "ground/slope/right.png" : "ground/slope/left.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

std::optional<float> Slope::Height_At(float x) const
{
    const auto& rect = m_col_rect;
    if (rect.m_w <= 0.0f || x < rect.m_x || x > rect.m_x + rect.m_w)
        return std::nullopt;

    const float ratio = (x - rect.m_x) / rect.m_w;
    return rect.m_y + rect.m_h * (m_ascending_right ? 1.0f - ratio : ratio);
}

std::optional<float> Slope::Support_Height(float left, float right) const
{
    const auto& rect = m_col_rect;
    if (right < rect.m_x || left > rect.m_x + rect.m_w)
        return std::nullopt;

    // Use the higher edge under the mover's footprint so it can join a
    // horizontal platform at the crest without first hitting its side.
    return Height_At(std::clamp(m_ascending_right ? right : left, rect.m_x, rect.m_x + rect.m_w));
}

Slope* Slope::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["rise"] = m_ascending_right ? "right" : "left";
    return new Slope(attributes, m_sprite_manager);
}

xmlpp::Element* Slope::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "rise", Glib::ustring(m_ascending_right ? "right" : "left"));
    return node;
}

namespace {

const bool registered_slope = Register_Level_Object<Slope>("slope");

} // namespace
} // namespace TSC
