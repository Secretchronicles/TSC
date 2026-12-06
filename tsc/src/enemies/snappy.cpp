#include "snappy.hpp"

#include "../core/collision.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/level_player.hpp"
#include "../objects/water.hpp"

#include <algorithm>
#include <cmath>

namespace TSC {

cSnappy::cSnappy(XmlAttributes& attributes, cSprite_Manager* manager)
    : cEnemy(manager)
{
    m_type = TYPE_SNAPPY;
    m_name = _("Snappy");
    m_massive_type = MASS_PASSIVE;
    m_can_be_ground = false;
    m_can_be_on_ground = false;
    m_blowable = false;
    m_pos_z = 0.088f;
    m_kill_points = 100;
    const auto direction = attributes.fetch<std::string>("direction", "left") == "right" ? DIR_RIGHT : DIR_LEFT;
    Set_Direction(direction, true);
    Add_Image_Set("swim", "enemy/snappy/swim.imgset");
    Set_Image_Set("swim", true);
    Update_Rotation_Hor(true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

cSnappy* cSnappy::Create_Copy() const
{
    XmlAttributes attrs;
    attrs["posx"] = float_to_string(m_start_pos_x);
    attrs["posy"] = float_to_string(m_start_pos_y);
    attrs["direction"] = Get_Direction_Name(m_start_direction);
    return new cSnappy(attrs, m_sprite_manager);
}

xmlpp::Element* cSnappy::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = cEnemy::Save_To_XML_Node(parent);
    Add_Property(node, "direction", Get_Direction_Name(m_start_direction));
    return node;
}

void cSnappy::Update()
{
    cEnemy::Update();
    if (m_dead || !m_active || !Can_Update_In_Range())
        return;

    cSprite_List nearby;
    m_sprite_manager->Get_Colliding_Objects(nearby, m_col_rect, false, this);
    const float center_x = m_col_rect.m_x + m_col_rect.m_w * 0.5f;
    const float center_y = m_col_rect.m_y + m_col_rect.m_h * 0.5f;
    const cWater* water = nullptr;
    for (const auto* target : nearby) {
        const auto& bounds = target->m_col_rect;
        if (target->m_type == TYPE_WATER && target->m_active &&
            center_x >= bounds.m_x && center_x < bounds.m_x + bounds.m_w &&
            center_y >= bounds.m_y && center_y < bounds.m_y + bounds.m_h) {
            water = static_cast<const cWater*>(target);
            break;
        }
    }

    m_in_water = water != nullptr;
    m_massive_type = water ? MASS_MASSIVE : MASS_PASSIVE;
    if (!water) {
        m_velx = 0.0f;
        m_vely = 0.0f;
        return;
    }

    const float step = pFramerate->m_speed_factor;
    if (step <= 0.0f)
        return;

    const auto& bounds = water->m_col_rect;
    const float min_x = bounds.m_x + std::min(bounds.m_w, m_col_rect.m_w) * 0.5f;
    const float max_x = bounds.m_x + bounds.m_w - (min_x - bounds.m_x);
    const float min_y = bounds.m_y + std::min(bounds.m_h, m_col_rect.m_h) * 0.5f;
    const float max_y = bounds.m_y + bounds.m_h - (min_y - bounds.m_y);

    const float proposed_x = center_x + (m_direction == DIR_LEFT ? -2.35f : 2.35f) * step;
    const float x = std::clamp(proposed_x, min_x, max_x);
    if (x != proposed_x)
        Turn_Around();

    m_swim_phase = std::fmod(m_swim_phase + step * 0.065f, 2.0f * static_cast<float>(M_PI));
    const float home_center_y = m_start_pos_y + m_col_pos.m_y + m_col_rect.m_h * 0.5f;
    const float y = std::clamp(home_center_y + 14.0f * std::sin(m_swim_phase), min_y, max_y);
    m_velx = (x - center_x) / step;
    m_vely = (y - center_y) / step;
    Update_Rotation_Hor();
    Update_Animation();
}

void cSnappy::Draw(cSurface_Request* request)
{
    if (m_in_water || editor_enabled)
        cEnemy::Draw(request);
}

void cSnappy::DownGrade(bool force)
{
    if (m_dead)
        return;
    Set_Dead(true);
    m_massive_type = MASS_PASSIVE;
    m_velx = 0.0f;
    m_vely = 0.0f;
    if (force)
        Set_Rotation_Z(180.0f);
}

Col_Valid_Type cSnappy::Validate_Collision(cSprite* target)
{
    if (target == pLevel_Player)
        return m_in_water && pLevel_Player->Is_Swimming() ? COL_VTYPE_INTERNAL : COL_VTYPE_NOT_VALID;
    return cEnemy::Validate_Collision(target);
}

void cSnappy::Handle_Collision_Massive(cObjectCollision* collision)
{
    if (collision->m_direction == DIR_LEFT || collision->m_direction == DIR_RIGHT)
        Turn_Around(collision->m_direction);
    cEnemy::Handle_Collision_Massive(collision);
}

void cSnappy::Handle_Collision_Player(cObjectCollision* collision)
{
    if (m_in_water && collision->m_direction != DIR_UNDEFINED &&
        pLevel_Player->Is_Swimming() && !pLevel_Player->m_invincible)
        pLevel_Player->DownGrade_Player();
}

} // namespace TSC
