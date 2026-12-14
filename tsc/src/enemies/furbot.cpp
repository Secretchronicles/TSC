#include "../level/object_factory.hpp"
#include "../objects/enemystopper.hpp"
#include "furbot.hpp"

#include "../core/collision.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../gui/hud.hpp"
#include "../level/level_player.hpp"
#include "../objects/ball.hpp"
#include "../user/savegame/save_level.hpp"

#include <algorithm>

namespace TSC {

static const Color hit_recovery_color(static_cast<uint8_t>(255), 155, 110);

Furbot::Furbot(XmlAttributes& attributes, SpriteManager* manager)
    : Enemy(manager)
{
    m_type = TYPE_FURBOT;
    m_name = _("Furbot");
    m_kill_points = 150;
    m_gravity_max = 18.0f;
    m_pos_z = 0.088f;
    const auto direction = attributes.fetch<std::string>("direction", "left") == "right" ? DIR_RIGHT : DIR_LEFT;
    Set_Direction(direction, true);
    Add_Image_Set("walk", "enemy/furbot/walk.imgset");
    Set_Image_Set("walk", true);
    Update_Rotation_Hor(true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

Furbot* Furbot::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["direction"] = Get_Direction_Name(m_start_direction);
    return new Furbot(attributes, m_sprite_manager);
}

xmlpp::Element* Furbot::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Enemy::Save_To_XML_Node(parent);
    Add_Property(node, "direction", Get_Direction_Name(m_start_direction));
    return node;
}

bool Furbot::Save_To_Savegame_XML_Node(xmlpp::Element* node) const
{
    Enemy::Save_To_Savegame_XML_Node(node);
    Add_Property(node, "hits_left", m_hits_left);
    if (!m_dead && m_hit_recovery > 0.0f)
        SaveLevelObject::Write_Float(node, "furbot_hit_recovery", m_hit_recovery);
    return true;
}

void Furbot::Load_From_Savegame(SaveLevelObject* saved)
{
    Enemy::Load_From_Savegame(saved);
    if (const auto hits = saved->Read_Int("hits_left"))
        m_hits_left = std::clamp(*hits, 0, 3);
    m_hit_recovery = m_dead ? 0.0f
        : std::clamp(saved->Read_Float("furbot_hit_recovery").value_or(0.0f), 0.0f, 12.0f);
    if (m_hit_recovery > 0.0f)
        Set_Color(hit_recovery_color);
}

void Furbot::Update()
{
    Enemy::Update();
    if (m_dead || !m_active || !Can_Update_In_Range())
        return;

    if (m_hit_recovery > 0) {
        m_hit_recovery = std::max(0.0f, m_hit_recovery - pFramerate->m_speed_factor);
        if (m_hit_recovery == 0)
            Set_Color(white);
    }

    m_velx = m_hit_recovery > 0 ? 0.0f : (m_direction == DIR_LEFT ? -2.0f : 2.0f);
    Update_Rotation_Hor();
    if (m_velx != 0.0f)
        Update_Animation();
}

void Furbot::DownGrade(bool force)
{
    if (m_dead || (!force && m_hit_recovery > 0))
        return;

    if (!force && --m_hits_left > 0) {
        m_hit_recovery = 12.0f;
        Set_Color(hit_recovery_color);
        return;
    }

    m_hits_left = 0;
    Set_Color(white);
    Set_Dead(true);
    m_massive_type = MASS_PASSIVE;
    m_velx = 0.0f;
    m_vely = 0.0f;
    if (force)
        Set_Rotation_Z(180.0f);
}

CollisionValidType Furbot::Validate_Collision(Sprite* target)
{
    if (dynamic_cast<const EnemyStopper*>(target))
        return COL_VTYPE_BLOCKING;
    return Enemy::Validate_Collision(target);
}

void Furbot::Handle_Collision_Massive(ObjectCollision* collision)
{
    if (collision->m_direction == DIR_LEFT || collision->m_direction == DIR_RIGHT)
        Turn_Around(collision->m_direction);
    Enemy::Handle_Collision_Massive(collision);
}

void Furbot::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (!player || collision->m_direction == DIR_UNDEFINED)
        return;
    if (collision->m_direction == DIR_TOP && player->m_state != STA_FLY) {
        DownGrade();
        player->Action_Jump(true);
        if (m_dead) {
            pAudio->Play_Sound(m_kill_sound);
            gp_hud->Add_Combo_Points(*player, m_kill_points, m_pos_x, m_pos_y, white);
            player->Add_Kill_Multiplier();
        }
    }
    else if (player->m_invincible) {
        DownGrade(true);
    }
    else {
        player->DownGrade_Player();
    }
}

void Furbot::Handle_Ball_Hit(const Ball& ball, const ObjectCollision* collision)
{
    if (ball.m_ball_type != FIREBALL_DEFAULT || (m_hits_left == 1 && m_hit_recovery == 0)) {
        Enemy::Handle_Ball_Hit(ball, collision);
        return;
    }
    DownGrade();
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_furbot = Register_Level_Object<Furbot>("enemy", "furbot");

} // namespace
} // namespace TSC
