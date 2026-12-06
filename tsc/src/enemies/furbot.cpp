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

cFurbot::cFurbot(XmlAttributes& attributes, cSprite_Manager* manager)
    : cEnemy(manager)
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

cFurbot* cFurbot::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["direction"] = Get_Direction_Name(m_start_direction);
    return new cFurbot(attributes, m_sprite_manager);
}

xmlpp::Element* cFurbot::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = cEnemy::Save_To_XML_Node(parent);
    Add_Property(node, "direction", Get_Direction_Name(m_start_direction));
    return node;
}

bool cFurbot::Save_To_Savegame_XML_Node(xmlpp::Element* node) const
{
    cEnemy::Save_To_Savegame_XML_Node(node);
    Add_Property(node, "hits_left", m_hits_left);
    return true;
}

void cFurbot::Load_From_Savegame(cSave_Level_Object* saved)
{
    cEnemy::Load_From_Savegame(saved);
    if (saved->exists("hits_left"))
        m_hits_left = std::clamp(string_to_int(saved->Get_Value("hits_left")), 0, 3);
}

void cFurbot::Update()
{
    cEnemy::Update();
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

void cFurbot::DownGrade(bool force)
{
    if (m_dead || (!force && m_hit_recovery > 0))
        return;

    if (!force && --m_hits_left > 0) {
        m_hit_recovery = 12.0f;
        Set_Color(Color(static_cast<uint8_t>(255), 155, 110));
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

Col_Valid_Type cFurbot::Validate_Collision(cSprite* target)
{
    if (target->m_type == TYPE_ENEMY_STOPPER)
        return COL_VTYPE_BLOCKING;
    return cEnemy::Validate_Collision(target);
}

void cFurbot::Handle_Collision_Massive(cObjectCollision* collision)
{
    if (collision->m_direction == DIR_LEFT || collision->m_direction == DIR_RIGHT)
        Turn_Around(collision->m_direction);
    cEnemy::Handle_Collision_Massive(collision);
}

void cFurbot::Handle_Collision_Player(cObjectCollision* collision)
{
    if (collision->m_direction == DIR_UNDEFINED)
        return;
    if (collision->m_direction == DIR_TOP && pLevel_Player->m_state != STA_FLY) {
        DownGrade();
        pLevel_Player->Action_Jump(true);
        if (m_dead) {
            pAudio->Play_Sound(m_kill_sound);
            gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y, "", white, true);
            pLevel_Player->Add_Kill_Multiplier();
        }
    }
    else if (pLevel_Player->m_invincible) {
        DownGrade(true);
    }
    else {
        pLevel_Player->DownGrade_Player();
    }
}

void cFurbot::Handle_Ball_Hit(const cBall& ball, const cObjectCollision* collision)
{
    if (ball.m_ball_type != FIREBALL_DEFAULT || (m_hits_left == 1 && m_hit_recovery == 0)) {
        cEnemy::Handle_Ball_Hit(ball, collision);
        return;
    }
    DownGrade();
}

} // namespace TSC
