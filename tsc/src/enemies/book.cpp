#include "book.hpp"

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

void Book::Load_From_Savegame(SaveLevelObject* save_object)
{
    Enemy::Load_From_Savegame(save_object);
    if (m_dead) {
        m_massive_type = MASS_PASSIVE;
        return;
    }
    if (!save_object->exists("book_phase"))
        return;

    const int phase = string_to_int(save_object->Get_Value("book_phase"));
    if (phase < 0 || phase > static_cast<int>(Phase::Lunging))
        return;
    m_phase = static_cast<Phase>(phase);
    m_wait = string_to_float(save_object->Get_Value("book_wait"));
    Update_Rotation_Hor();
    Set_Image_Set(m_phase == Phase::Resting ? "closed" : "open");
}

bool Book::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    Enemy::Save_To_Savegame_XML_Node(element);
    Add_Property(element, "book_phase", static_cast<int>(m_phase));
    Add_Property(element, "book_wait", m_wait);
    return true;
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
        if (m_wait > 0.0f || !m_ground_object)
            return;
        const auto target = Player_Target(125.0f, 45.0f, TargetAnchor::Feet);
        if (!target)
            return;

        Set_Direction(target->m_x < 0.0f ? DIR_LEFT : DIR_RIGHT);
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
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (!player || collision->m_direction == DIR_UNDEFINED)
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
    else if (m_phase == Phase::Lunging) {
        player->DownGrade_Player(player == pLevel_Player);
    }
}

namespace {

const bool registered_book = Register_Level_Object<Book>("enemy", "book");

} // namespace
} // namespace TSC
