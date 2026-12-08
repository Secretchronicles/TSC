#include "flying_book.hpp"

#include "../core/collision.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/property_helper.hpp"
#include "../core/xml_attributes.hpp"
#include "../gui/hud.hpp"
#include "../level/level_player.hpp"
#include "../level/object_factory.hpp"
#include "../user/savegame/save_level.hpp"

#include <algorithm>
#include <cmath>

namespace TSC {

FlyingBook::FlyingBook(XmlAttributes& attributes, SpriteManager* manager)
    : Enemy(manager)
{
    m_type = TYPE_FLYING_BOOK;
    m_name = _("Flying Book");
    m_kill_points = 150;
    m_can_be_on_ground = false;
    m_pos_z = 0.088f;
    Add_Image_Set("hover", "enemy/flying_book/hover.imgset");
    Add_Image_Set("dive", "enemy/flying_book/dive.imgset");
    Set_Image_Set("hover", true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

FlyingBook* FlyingBook::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    return new FlyingBook(attributes, m_sprite_manager);
}

void FlyingBook::Hover()
{
    m_phase = Phase::Hovering;
    m_velx = m_vely = 0.0f;
    m_wait = 35.0f;
    Set_Image_Set("hover");
}

void FlyingBook::Return_To_Perch()
{
    m_phase = Phase::Returning;
    m_velx = m_vely = 0.0f;
    Set_Image_Set("hover");
}

void FlyingBook::Load_From_Savegame(SaveLevelObject* save_object)
{
    Enemy::Load_From_Savegame(save_object);
    if (m_dead) {
        m_massive_type = MASS_PASSIVE;
        return;
    }
    if (!save_object->exists("book_phase"))
        return;

    const int phase = string_to_int(save_object->Get_Value("book_phase"));
    if (phase < 0 || phase > static_cast<int>(Phase::Returning))
        return;
    m_phase = static_cast<Phase>(phase);
    m_wait = string_to_float(save_object->Get_Value("book_wait"));
    if (m_phase != Phase::Hovering) {
        const float x = save_object->m_properties.fetch<float>("book_perch_x", m_start_pos_x);
        const float y = save_object->m_properties.fetch<float>("book_perch_y", m_start_pos_y);
        m_perch = GLPoint(std::isfinite(x) ? x : m_start_pos_x,
                          std::isfinite(y) ? y : m_start_pos_y);
    }
    const bool attacking = m_phase == Phase::Warning || m_phase == Phase::Diving;
    Set_Image_Set(attacking ? "dive" : "hover");
}

bool FlyingBook::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    Enemy::Save_To_Savegame_XML_Node(element);
    Add_Property(element, "book_phase", static_cast<int>(m_phase));
    Add_Property(element, "book_wait", m_wait);
    if (m_phase != Phase::Hovering) {
        Add_Property(element, "book_perch_x", m_perch.m_x);
        Add_Property(element, "book_perch_y", m_perch.m_y);
    }
    return true;
}

void FlyingBook::Update()
{
    Enemy::Update();
    if (m_dead || !m_active || m_freeze_counter > 0.0f || !Can_Update_In_Range())
        return;

    Update_Animation();
    const float step = pFramerate->m_speed_factor;
    m_wait -= step;
    switch (m_phase) {
    case Phase::Hovering:
    case Phase::Warning: {
        if (m_wait > 0.0f)
            return;
        const auto target = Player_Target(170.0f, 160.0f, TargetAnchor::Center, 0.0f,
                                          DIR_UNDEFINED, TargetVisibility::Require, 22.0f);
        if (!target) {
            if (m_phase == Phase::Warning)
                Hover();
            return;
        }
        if (m_phase == Phase::Hovering) {
            m_perch = GLPoint(m_pos_x, m_pos_y);
            m_wait = 19.0f;
            m_phase = Phase::Warning;
            Set_Image_Set("dive");
        }
        else {
            // Aim along the clear line at takeoff, then commit to the dive.
            const float distance = std::hypot(target->m_x, target->m_y);
            m_velx = target->m_x * 5.25f / distance;
            m_vely = target->m_y * 5.25f / distance;
            m_wait = 37.0f;
            m_phase = Phase::Diving;
        }
        break;
    }
    case Phase::Diving:
        if (m_wait <= 0.0f)
            Return_To_Perch();
        break;
    case Phase::Returning: {
        const float dx = m_perch.m_x - m_pos_x;
        const float dy = m_perch.m_y - m_pos_y;
        const float distance = std::hypot(dx, dy);
        if (distance < 0.1f) {
            Hover();
        }
        else if (step > 0.0f) {
            const float scale = std::min(3.0f / distance, 1.0f / step);
            m_velx = dx * scale;
            m_vely = dy * scale;
        }
        break;
    }
    }
}

void FlyingBook::Collide_Move()
{
    if (m_freeze_counter <= 0.0f)
        Enemy::Collide_Move();
}

void FlyingBook::DownGrade(bool force)
{
    if (m_dead)
        return;

    Set_Dead(true);
    m_massive_type = MASS_PASSIVE;
    m_velx = m_vely = 0.0f;
    if (force)
        Set_Rotation_Z(180.0f);
}

void FlyingBook::Handle_out_of_Level(ObjectDirection direction)
{
    // A dive into an open edge ends the attack just as a dive into a wall does.
    if (!m_dead && m_phase == Phase::Diving)
        Return_To_Perch();
    else
        Enemy::Handle_out_of_Level(direction);
}

void FlyingBook::Handle_Collision_Player(ObjectCollision* collision)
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
    else if (m_phase == Phase::Diving) {
        player->DownGrade_Player(player == pLevel_Player);
        Return_To_Perch();
    }
}

void FlyingBook::Handle_Collision_Massive(ObjectCollision* collision)
{
    Enemy::Handle_Collision_Massive(collision);
    if (collision->m_valid_type != COL_VTYPE_BLOCKING)
        return;
    if (m_phase == Phase::Diving) {
        Return_To_Perch();
    }
    else if (m_phase == Phase::Returning) {
        // Moving terrain may block the way back. Hover where the book stopped.
        m_perch = GLPoint(m_pos_x, m_pos_y);
        Hover();
    }
}

namespace {

const bool registered_flying_book = Register_Level_Object<FlyingBook>("enemy", "flying_book");

} // namespace
} // namespace TSC
