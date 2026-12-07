#include "book.hpp"

#include "../core/collision.hpp"
#include "../core/framerate.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../gui/hud.hpp"
#include "../level/level_player.hpp"
#include "../level/object_factory.hpp"

#include <cmath>

namespace TSC {

Book::Book(XmlAttributes& attributes, SpriteManager* manager)
    : Enemy(manager)
{
    m_type = TYPE_BOOK;
    m_name = _("Snapping Book");
    m_kill_points = 100;
    m_gravity_max = 18.0f;
    m_pos_z = 0.088f;
    Add_Image_Set("closed", "enemy/book/closed.imgset");
    Add_Image_Set("open", "enemy/book/open.imgset");
    Set_Image_Set("closed", true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

Book* Book::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    return new Book(attributes, m_sprite_manager);
}

void Book::Update()
{
    Enemy::Update();
    if (m_dead || !m_active || m_freeze_counter > 0.0f || !Can_Update_In_Range())
        return;

    if (m_wait > 0.0f)
        m_wait -= pFramerate->m_speed_factor;

    switch (m_phase) {
    case Phase::Resting: {
        if (m_wait > 0.0f || !m_ground_object || !pLevel_Player || !pLevel_Player->m_active)
            return;
        const float dx = pLevel_Player->m_col_rect.m_x + pLevel_Player->m_col_rect.m_w * 0.5f -
            (m_col_rect.m_x + m_col_rect.m_w * 0.5f);
        const float dy = pLevel_Player->m_col_rect.m_y + pLevel_Player->m_col_rect.m_h -
            (m_col_rect.m_y + m_col_rect.m_h);
        if (std::abs(dx) > 125.0f || std::abs(dy) > 45.0f)
            return;

        Set_Direction(dx < 0.0f ? DIR_LEFT : DIR_RIGHT);
        Update_Rotation_Hor();
        Set_Image_Set("open");
        m_phase = Phase::Opening;
        m_wait = 15.0f;
        break;
    }
    case Phase::Opening:
        if (!m_ground_object) {
            Set_Image_Set("closed");
            m_phase = Phase::Resting;
        }
        else if (m_wait <= 0.0f) {
            Reset_On_Ground();
            m_velx = m_direction == DIR_LEFT ? -4.5f : 4.5f;
            m_vely = -9.0f;
            m_phase = Phase::Lunging;
        }
        break;
    case Phase::Lunging:
        if (m_ground_object) {
            m_velx = 0.0f;
            Set_Image_Set("closed");
            m_phase = Phase::Resting;
            m_wait = 36.0f;
        }
        break;
    }
}

void Book::DownGrade(bool force)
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

void Book::Handle_Collision_Player(ObjectCollision* collision)
{
    if (collision->m_direction == DIR_UNDEFINED)
        return;
    if (pLevel_Player->m_invincible) {
        DownGrade(true);
    }
    else if (collision->m_direction == DIR_TOP && pLevel_Player->m_state != STA_FLY) {
        DownGrade();
        pLevel_Player->Action_Jump(true);
        pAudio->Play_Sound(m_kill_sound);
        gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y, "", white, true);
        pLevel_Player->Add_Kill_Multiplier();
    }
    else if (m_phase == Phase::Lunging) {
        pLevel_Player->DownGrade_Player();
    }
}

namespace {

const bool registered_book = Register_Level_Object<Book>("enemy", "book");

} // namespace
} // namespace TSC
