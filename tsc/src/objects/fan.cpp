#include "../level/object_factory.hpp"
#include "fan.hpp"

#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/property_helper.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/level.hpp"
#include "../level/level_player.hpp"

namespace TSC {

Fan::Fan(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "fan")
{
    m_type = TYPE_ACTIVE_SPRITE;
    m_sprite_array = ARRAY_ACTIVE;
    m_can_be_ground = true;
    Set_Massive_Type(MASS_MASSIVE);
    Set_Image(pVideo->Get_Surface("blocks/metal/fan.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
    float rotation = 0.0f;
    switch (Get_Direction_Id(attributes.fetch<std::string>("direction", "right"))) {
    case DIR_DOWN:  m_direction = DIR_DOWN; rotation = 90; break;
    case DIR_LEFT:  m_direction = DIR_LEFT; rotation = 180; break;
    case DIR_UP:    m_direction = DIR_UP; rotation = 270; break;
    default: break;
    }
    Set_Rotation(0, 0, rotation, true);
    m_name = _("Fan") + std::string(" (") + Get_Direction_Name(m_direction) + ")";
}

Fan* Fan::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["direction"] = Get_Direction_Name(m_direction);
    return new Fan(attributes, m_sprite_manager);
}

xmlpp::Element* Fan::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "direction", Get_Direction_Name(m_direction));
    return node;
}

void Fan::Update()
{
    if (!m_active || !Can_Update_In_Range())
        return;

    constexpr float reach = 160.0f;
    constexpr float push = 7.5f;
    GLRect air = m_col_rect;
    float dx = 0.0f;
    float dy = 0.0f;
    switch (m_direction) {
    case DIR_LEFT:
        air.m_x -= reach;
        air.m_w = reach;
        dx = -push;
        break;
    case DIR_UP:
        air.m_y -= reach;
        air.m_h = reach;
        dy = -push;
        break;
    case DIR_DOWN:
        air.m_y += air.m_h;
        air.m_h = reach;
        dy = push;
        break;
    default:
        air.m_x += air.m_w;
        air.m_w = reach;
        dx = push;
        break;
    }

    const auto apply = [&](Sprite* target) {
        if (!target || target == this || !target->m_active || !target->m_blowable ||
            !air.Intersects(target->m_col_rect))
            return;
        if (auto* moving = dynamic_cast<MovingSprite*>(target))
            moving->Col_Move(dx, dy);
        else
            target->Move(dx, dy);
    };

    for (auto* target : m_sprite_manager->objects) {
        if (target != pLevel_Player)
            apply(target);
    }
    if (pActive_Level && pActive_Level->m_sprite_manager == m_sprite_manager)
        apply(pLevel_Player);
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_fan = Register_Level_Object<Fan>("fan");

} // namespace
} // namespace TSC
