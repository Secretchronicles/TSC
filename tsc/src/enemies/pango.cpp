#include "pango.hpp"
#include "../objects/enemystopper.hpp"

#include "../core/collision.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../gui/hud.hpp"
#include "../level/level_player.hpp"
#include "../level/object_factory.hpp"
#include "../objects/ball.hpp"
#include "../user/savegame/save_level.hpp"

#include <cmath>

namespace TSC {

Pango::Pango(XmlAttributes& attributes, SpriteManager* manager)
    : Enemy(manager)
{
    m_type = TYPE_PANGO;
    m_name = _("Pango");
    m_kill_points = 150;
    m_gravity_max = 18.0f;
    m_pos_z = 0.088f;
    const auto direction = attributes.fetch<std::string>("direction", "left") == "right" ? DIR_RIGHT : DIR_LEFT;
    Set_Direction(direction, true);
    Add_Image_Set("walk", "enemy/pango/walk.imgset");
    Add_Image_Set("curl", "enemy/pango/curl.imgset");
    Set_Image_Set("walk", true);
    Update_Rotation_Hor(true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

Pango* Pango::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["direction"] = Get_Direction_Name(m_start_direction);
    return new Pango(attributes, m_sprite_manager);
}

xmlpp::Element* Pango::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Enemy::Save_To_XML_Node(parent);
    Add_Property(node, "direction", Get_Direction_Name(m_start_direction));
    return node;
}

void Pango::Load_From_Savegame(SaveLevelObject* save_object)
{
    Enemy::Load_From_Savegame(save_object);
    if (m_dead)
        return;

    auto& properties = save_object->m_properties;
    const int phase = properties.fetch<int>("pango_phase", -1);
    if (phase < static_cast<int>(Phase::Patrol) || phase > static_cast<int>(Phase::Recover))
        return;

    // Changing artwork can shift the sprite origin. Keep the saved position.
    const GLPoint saved_position(m_pos_x, m_pos_y);
    Enter_Phase(static_cast<Phase>(phase));
    Set_Pos(saved_position.m_x, saved_position.m_y);
    Update_Rotation_Hor();

    const float ticks = properties.fetch<float>("pango_phase_ticks", 0.0f);
    m_phase_ticks = std::isfinite(ticks) && ticks > 0.0f ? ticks : 0.0f;
    if (m_phase == Phase::Roll) {
        const float rotation = properties.fetch<float>("pango_roll_rotation", 0.0f);
        if (std::isfinite(rotation))
            Set_Rotation_Z(rotation);
    }
}

bool Pango::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    Enemy::Save_To_Savegame_XML_Node(element);
    if (!m_dead) {
        Add_Property(element, "pango_phase", static_cast<int>(m_phase));
        Add_Property(element, "pango_phase_ticks", m_phase_ticks);
        if (m_phase == Phase::Roll)
            Add_Property(element, "pango_roll_rotation", m_rotation);
    }
    return true;
}

bool Pango::Sees_Player() const
{
    return m_ground_object && Player_Target(180.0f, 30.0f, TargetAnchor::Feet, 20.0f, m_direction).has_value();
}

bool Pango::Is_Curled() const
{
    return m_phase == Phase::Windup || m_phase == Phase::Roll;
}

void Pango::Enter_Phase(Phase phase)
{
    m_phase = phase;
    m_phase_ticks = 0.0f;
    Set_Image_Set(Is_Curled() ? "curl" : "walk", false);
    Set_Rotation_Z(0.0f);
}

void Pango::Update()
{
    Enemy::Update();
    if (m_dead || !m_active || m_freeze_counter > 0.0f || !Can_Update_In_Range())
        return;

    const float ticks = pFramerate->m_speed_factor;
    m_phase_ticks += ticks;
    switch (m_phase) {
    case Phase::Patrol:
        if (Sees_Player())
            Enter_Phase(Phase::Windup);
        break;
    case Phase::Windup:
        if (m_phase_ticks >= 18.0f)
            Enter_Phase(Sees_Player() ? Phase::Roll : Phase::Patrol);
        break;
    case Phase::Roll:
        if (m_phase_ticks >= 35.0f)
            Enter_Phase(Phase::Recover);
        break;
    case Phase::Recover:
        if (m_phase_ticks >= 28.0f)
            Enter_Phase(Phase::Patrol);
        break;
    }

    const float direction = m_direction == DIR_LEFT ? -1.0f : 1.0f;
    switch (m_phase) {
    case Phase::Patrol:
        m_velx = direction * 1.5f;
        Update_Animation();
        break;
    case Phase::Windup:
    case Phase::Recover:
        m_velx = 0.0f;
        break;
    case Phase::Roll:
        m_velx = direction * 6.0f;
        Add_Rotation_Z(direction * 15.0f * ticks);
        break;
    }
    Update_Rotation_Hor();
}

void Pango::DownGrade(bool force)
{
    if (m_dead || (!force && Is_Curled()))
        return;
    Set_Dead(true);
    m_massive_type = MASS_PASSIVE;
    m_velx = 0.0f;
    m_vely = 0.0f;
    Set_Rotation_Z(force ? 180.0f : 0.0f);
}

CollisionValidType Pango::Validate_Collision(Sprite* target)
{
    if (dynamic_cast<const EnemyStopper*>(target))
        return COL_VTYPE_BLOCKING;
    return Enemy::Validate_Collision(target);
}

void Pango::Handle_Collision_Massive(ObjectCollision* collision)
{
    if (collision->m_direction == DIR_LEFT || collision->m_direction == DIR_RIGHT) {
        Turn_Around(collision->m_direction);
        if (Is_Curled())
            Enter_Phase(Phase::Recover);
    }
    Enemy::Handle_Collision_Massive(collision);
}

void Pango::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (!player || collision->m_direction == DIR_UNDEFINED)
        return;
    if (player->m_invincible) {
        DownGrade(true);
    }
    else if (collision->m_direction == DIR_TOP && player->m_state != STA_FLY) {
        DownGrade();
        player->Action_Jump(true);
        if (m_dead) {
            pAudio->Play_Sound(m_kill_sound);
            gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y, "", white, true);
            player->Add_Kill_Multiplier();
        }
    }
    else {
        player->DownGrade_Player();
    }
}

void Pango::Handle_Ball_Hit(const Ball& ball, const ObjectCollision* collision)
{
    if (!Is_Curled() || ball.m_ball_type != FIREBALL_DEFAULT)
        Enemy::Handle_Ball_Hit(ball, collision);
}

namespace {

const bool registered_pango = Register_Level_Object<Pango>("enemy", "pango");

} // namespace
} // namespace TSC
