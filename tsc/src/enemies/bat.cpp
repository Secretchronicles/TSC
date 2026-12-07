#include "../level/object_factory.hpp"
#include "bat.hpp"

#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../gui/hud.hpp"
#include "../level/level_player.hpp"

#include "../user/savegame/save_level.hpp"

#include <algorithm>
#include <cmath>

namespace TSC {

Bat::Bat(XmlAttributes& attributes, SpriteManager* manager)
    : Enemy(manager)
{
    m_type = TYPE_BAT;
    m_name = _("Bat");
    m_gravity_max = 0.0f;
    m_can_be_on_ground = false;
    m_kill_points = 35;
    m_kill_sound = "enemy/gee/die.ogg";
    m_wake_range = std::clamp(attributes.fetch<float>("wake_range", 200.0f), 32.0f, 600.0f);
    Add_Image_Set("hang", "enemy/bat/hang.imgset");
    Add_Image_Set("flight", "enemy/bat/flight.imgset");
    Set_Image_Set("hang", true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

Bat* Bat::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["wake_range"] = float_to_string(m_wake_range);
    return new Bat(attributes, m_sprite_manager);
}

std::string Bat::Get_XML_Type_Name()
{
    return "bat";
}

xmlpp::Element* Bat::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Enemy::Save_To_XML_Node(parent);
    Add_Property(node, "wake_range", m_wake_range);
    return node;
}

bool Bat::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    Enemy::Save_To_Savegame_XML_Node(element);
    if (!m_dead) {
        Add_Property(element, "bat_flight", static_cast<int>(m_flight));
        if (m_flight == Flight::Swooping)
            Add_Property(element, "bat_swoop_left", m_swoop_left);
        if (m_light_stun > 0.0f)
            Add_Property(element, "bat_light_stun", m_light_stun);
        if (m_in_flashlight)
            Add_Property(element, "bat_in_flashlight", true);
    }
    return true;
}

void Bat::Load_From_Savegame(SaveLevelObject* save_object)
{
    Enemy::Load_From_Savegame(save_object);
    if (m_dead) {
        m_massive_type = MASS_PASSIVE;
        return;
    }

    const auto phase = string_to_int(save_object->Get_Value("bat_flight"));
    m_flight = phase >= static_cast<int>(Flight::Hanging) && phase <= static_cast<int>(Flight::Patrolling)
        ? static_cast<Flight>(phase) : Flight::Hanging;
    const auto distance = string_to_float(save_object->Get_Value("bat_swoop_left"));
    m_swoop_left = m_flight == Flight::Swooping && std::isfinite(distance) && distance > 0.0f
        ? distance : 0.0f;
    const auto stun = string_to_float(save_object->Get_Value("bat_light_stun"));
    m_light_stun = std::isfinite(stun) && stun > 0.0f ? stun : 0.0f;
    m_in_flashlight = save_object->Get_Value("bat_in_flashlight") == "1";
    Set_Image_Set(m_flight == Flight::Hanging ? "hang" : "flight");
}

void Bat::Set_Flashlight_Exposure(bool illuminated)
{
    if (illuminated && !m_in_flashlight && !m_dead && m_active)
        m_light_stun = speedfactor_fps * 0.65f;
    m_in_flashlight = illuminated;
}

void Bat::Collide_Move()
{
    if (m_light_stun <= 0.0f || m_dead)
        Enemy::Collide_Move();
}

void Bat::Update()
{
    Enemy::Update();
    if (m_dead || !m_active || !Can_Update_In_Range())
        return;

    if (m_light_stun > 0.0f) {
        m_light_stun -= pFramerate->m_speed_factor;
        return;
    }

    constexpr float swoop_speed = 5.2f;
    constexpr float patrol_speed = 2.8f;
    if (m_flight == Flight::Hanging) {
        const auto target = Player_Target(m_wake_range, m_wake_range, TargetAnchor::Center);
        if (!target)
            return;
        const float dx = target->m_x;
        const float dy = target->m_y;

        const float distance = std::hypot(dx, dy);
        m_velx = distance > 0.0f ? dx * swoop_speed / distance : swoop_speed;
        m_vely = distance > 0.0f ? dy * swoop_speed / distance : 0.0f;
        m_swoop_left = distance + 36.0f;
        m_flight = Flight::Swooping;
        Set_Image_Set("flight");
    }

    Update_Animation();
    const float old_x = m_pos_x;
    const float old_y = m_pos_y;
    const float old_vx = m_velx;
    const float step = pFramerate->m_speed_factor;
    Col_Move(m_velx, m_vely, false, false, false);
    if (m_flight == Flight::Swooping) {
        const float moved = std::hypot(m_pos_x - old_x, m_pos_y - old_y);
        m_swoop_left -= swoop_speed * step;
        if (m_swoop_left <= 0.0f || moved < swoop_speed * step * 0.5f) {
            m_flight = Flight::Patrolling;
            m_velx = old_vx < 0.0f ? -patrol_speed : patrol_speed;
            m_vely = 0.0f;
        }
    }
    else if (std::abs(m_pos_x - old_x) < patrol_speed * step * 0.5f ||
             (old_vx > 0 && m_pos_x >= m_start_pos_x + m_wake_range) ||
             (old_vx < 0 && m_pos_x <= m_start_pos_x - m_wake_range)) {
        m_velx = old_vx < 0.0f ? patrol_speed : -patrol_speed;
    }
}

void Bat::DownGrade(bool force)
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

void Bat::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (!player || collision->m_direction == DIR_UNDEFINED)
        return;
    if (collision->m_direction == DIR_TOP && player->m_state != STA_FLY) {
        pAudio->Play_Sound(m_kill_sound);
        DownGrade();
        player->Action_Jump(true);
        gp_hud->Add_Points(m_kill_points, m_pos_x + m_rect.m_w * 0.5f, m_pos_y, "", white, true);
        player->Add_Kill_Multiplier();
    }
    else if (!player->m_invincible) {
        player->DownGrade_Player(player == pLevel_Player);
    }
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_bat = Register_Level_Object<Bat>("enemy", "bat");

} // namespace
} // namespace TSC
