#include "shooterplant.hpp"

#include "../core/collision.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/property_helper.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../gui/hud.hpp"
#include "../level/level_player.hpp"
#include "../level/object_factory.hpp"
#include "../user/savegame/save_level.hpp"

#include <cmath>

namespace TSC {

Shooterplant::Shooterplant(XmlAttributes& attributes, SpriteManager* manager)
    : Enemy(manager)
{
    m_type = TYPE_SHOOTERPLANT;
    m_name = _("Shooterplant");
    m_kill_points = 150;
    m_gravity_max = 18.0f;
    m_pos_z = 0.088f;
    Add_Image_Set("rest", "enemy/shooterplant/rest.imgset");
    Add_Image_Set("aim", "enemy/shooterplant/aim.imgset");
    Set_Image_Set("rest", true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

Shooterplant* Shooterplant::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    return new Shooterplant(attributes, m_sprite_manager);
}

bool Shooterplant::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    Enemy::Save_To_Savegame_XML_Node(element);
    if (!m_dead) {
        if (m_aiming)
            Add_Property(element, "shooterplant_aiming", true);
        if (m_wait > 0.0f)
            Add_Property(element, "shooterplant_wait", m_wait);
    }
    return true;
}

void Shooterplant::Load_From_Savegame(SaveLevelObject* save_object)
{
    Enemy::Load_From_Savegame(save_object);
    if (m_dead) {
        m_massive_type = MASS_PASSIVE;
        return;
    }

    m_aiming = save_object->Get_Value("shooterplant_aiming") == "1";
    const auto wait = string_to_float(save_object->Get_Value("shooterplant_wait"));
    m_wait = std::isfinite(wait) && wait > 0.0f ? wait : 0.0f;
    Update_Rotation_Hor();
    Set_Image_Set(m_aiming ? "aim" : "rest");
}

void Shooterplant::Update()
{
    Enemy::Update();
    if (m_dead || !m_active || m_freeze_counter > 0.0f || !Can_Update_In_Range())
        return;

    if (!m_ground_object) {
        if (m_aiming) {
            m_aiming = false;
            m_wait = 0.0f;
            Set_Image_Set("rest");
        }
        return;
    }

    m_wait -= pFramerate->m_speed_factor;
    if (m_wait > 0.0f)
        return;

    // During the windup, only look for players on the side the plant aimed at.
    const auto target = Player_Target(210.0f, 35.0f, TargetAnchor::Feet, 35.0f,
                                      m_aiming ? m_direction : DIR_UNDEFINED);
    const auto direction = target ? (target->m_x < 0.0f ? DIR_LEFT : DIR_RIGHT) : DIR_UNDEFINED;
    if (m_aiming) {
        // Only release the shot if the player is still visible on the aimed side.
        if (direction == m_direction) {
            Shoot();
            m_wait = 70.0f;
        }
        else {
            m_wait = 0.0f;
        }
        Set_Image_Set("rest");
        m_aiming = false;
        return;
    }

    if (direction == DIR_UNDEFINED)
        return;

    Set_Direction(direction);
    Update_Rotation_Hor();
    Set_Image_Set("aim");
    m_aiming = true;
    m_wait = 24.0f;
}

void Shooterplant::Shoot()
{
    auto* ball = new Ball(m_sprite_manager);
    const bool left = m_direction == DIR_LEFT;
    ball->Set_Origin(m_sprite_array, m_type);
    ball->Set_Ball_Type(FIREBALL_DEFAULT);
    const float mouth_x = m_col_rect.m_x + (left ? 3.0f : m_col_rect.m_w - 3.0f);
    const float mouth_y = m_col_rect.m_y + 12.0f;
    ball->Set_Pos(mouth_x - ball->m_col_pos.m_x - ball->m_col_rect.m_w * 0.5f,
                  mouth_y - ball->m_col_pos.m_y - ball->m_col_rect.m_h * 0.5f, true);
    ball->m_direction = m_direction;
    ball->m_velx = left ? -5.0f : 5.0f;
    ball->m_gravity_max = 0.0f;
    m_sprite_manager->Add(ball);
}

void Shooterplant::DownGrade(bool force)
{
    if (m_dead)
        return;
    Set_Dead(true);
    m_massive_type = MASS_PASSIVE;
    m_velx = m_vely = 0.0f;
    Set_Image_Set("rest");
    if (force)
        Set_Rotation_Z(180.0f);
}

void Shooterplant::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (!player || collision->m_direction == DIR_UNDEFINED || m_dead)
        return;
    if (player->m_invincible) {
        DownGrade(true);
    }
    else if (collision->m_direction == DIR_TOP && player->m_state != STA_FLY) {
        DownGrade();
        player->Action_Jump(true);
        pAudio->Play_Sound(m_kill_sound);
        gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y, "", white, true);
        player->Add_Kill_Multiplier();
    }
    else {
        player->DownGrade_Player(player == pLevel_Player);
    }
}

namespace {

const bool registered_shooterplant = Register_Level_Object<Shooterplant>("enemy", "shooterplant");

} // namespace
} // namespace TSC
