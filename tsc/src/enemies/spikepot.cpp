#include "spikepot.hpp"

#include "../core/collision.hpp"
#include "../core/framerate.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../gui/hud.hpp"
#include "../level/level_player.hpp"
#include "../level/object_factory.hpp"

#include <cmath>

namespace TSC {

Spikepot::Spikepot(XmlAttributes& attributes, SpriteManager* manager)
    : Enemy(manager)
{
    m_type = TYPE_SPIKEPOT;
    m_name = _("Spikepot");
    m_kill_points = 100;
    m_gravity_max = 18.0f;
    m_pos_z = 0.088f;
    Add_Image_Set("resting", "enemy/spikepot/resting.imgset");
    Add_Image_Set("warning", "enemy/spikepot/warning.imgset");
    Add_Image_Set("raised", "enemy/spikepot/raised.imgset");
    Set_Image_Set("resting", true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

Spikepot* Spikepot::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    return new Spikepot(attributes, m_sprite_manager);
}

void Spikepot::Update()
{
    Enemy::Update();
    if (m_dead || !m_active || m_freeze_counter > 0.0f || !Can_Update_In_Range())
        return;

    m_wait -= pFramerate->m_speed_factor;
    if (m_wait > 0.0f)
        return;

    switch (m_phase) {
    case Phase::Resting: {
        if (!Player_Target(100.0f, 65.0f, TargetAnchor::Feet))
            return;
        m_phase = Phase::Warning;
        m_wait = 18.0f;
        Set_Image_Set("warning");
        break;
    }
    case Phase::Warning:
        m_phase = Phase::Raised;
        m_wait = 42.0f;
        Set_Image_Set("raised");
        break;
    case Phase::Raised:
        m_phase = Phase::Resting;
        m_wait = 35.0f;
        Set_Image_Set("resting");
        break;
    }
}

void Spikepot::DownGrade(bool force)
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

void Spikepot::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (!player || collision->m_direction == DIR_UNDEFINED)
        return;
    if (player->m_invincible) {
        DownGrade(true);
    }
    else if (m_phase == Phase::Raised) {
        player->DownGrade_Player(player == pLevel_Player);
    }
    else if (collision->m_direction == DIR_TOP && player->m_state != STA_FLY) {
        DownGrade();
        player->Action_Jump(true);
        pAudio->Play_Sound(m_kill_sound);
        gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y, "", white, true);
        player->Add_Kill_Multiplier();
    }
}

namespace {

const bool registered_spikepot = Register_Level_Object<Spikepot>("enemy", "spikepot");

} // namespace
} // namespace TSC
