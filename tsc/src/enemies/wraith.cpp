#include "../level/object_factory.hpp"
#include "wraith.hpp"

#include "../core/collision.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../gui/hud.hpp"
#include "../level/level_player.hpp"
#include "../user/savegame/save_level.hpp"

#include <algorithm>
#include <cmath>

namespace TSC {

namespace {
constexpr float flight_cycle = 2.0f * static_cast<float>(M_PI);
}

Wraith::Wraith(XmlAttributes& attributes, SpriteManager* manager)
    : Enemy(manager), m_ghost_only(attributes.fetch<bool>("ghost_only", false))
{
    m_type = TYPE_WRAITH;
    m_name = m_ghost_only ? _("Hidden wraith") : _("Wraith");
    m_massive_type = MASS_PASSIVE;
    m_can_be_ground = false;
    m_can_be_on_ground = false;
    m_can_be_hit_from_shell = false;
    m_blowable = false;
    m_fire_resistant = true;
    m_ice_resistance = 1.0f;
    m_pos_z = 0.089f;
    m_kill_points = 85;
    Add_Image_Set("float", "enemy/wraith/float.imgset");
    Set_Image_Set("float", true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
    Set_Color(255, 255, 255, 205);
}

Wraith* Wraith::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["ghost_only"] = bool_to_string(m_ghost_only);
    return new Wraith(attributes, m_sprite_manager);
}

xmlpp::Element* Wraith::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Enemy::Save_To_XML_Node(parent);
    Add_Property(node, "ghost_only", m_ghost_only);
    return node;
}

void Wraith::Load_From_Savegame(SaveLevelObject* save)
{
    Enemy::Load_From_Savegame(save);
    if (m_dead)
        return;

    Update_Rotation_Hor();
    if (save->exists("wraith_flight_phase")) {
        const float phase = string_to_float(save->Get_Value("wraith_flight_phase"));
        if (std::isfinite(phase) && phase >= 0.0f) {
            m_phase = std::fmod(phase, flight_cycle);
            Update_Flight_Color();
        }
    }
}

bool Wraith::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    if (!Enemy::Save_To_Savegame_XML_Node(element))
        return false;
    if (!m_dead)
        Add_Property(element, "wraith_flight_phase", m_phase);
    return true;
}

bool Wraith::Can_Interact(const LevelPlayer& player) const
{
    return m_active && !m_dead && player.m_active && player.m_alex_type != ALEX_DEAD &&
        (!m_ghost_only || player.m_alex_type == ALEX_GHOST);
}

CollisionValidType Wraith::Validate_Collision(Sprite* target)
{
    if (auto* player = dynamic_cast<LevelPlayer*>(target); player && Can_Interact(*player))
        return COL_VTYPE_INTERNAL;
    return COL_VTYPE_NOT_VALID;
}

void Wraith::Update()
{
    Enemy::Update();
    if (!m_active || m_dead || !Can_Update_In_Range())
        return;

    const float step = pFramerate->m_speed_factor;
    if (step <= 0.0f)
        return;

    const float phase = std::fmod(m_phase + step * 0.028f, flight_cycle);
    m_velx = (m_start_pos_x + 110.0f * std::sin(phase) - m_pos_x) / step;
    m_vely = (m_start_pos_y + 24.0f * std::sin(phase * 2.0f) - m_pos_y) / step;
    m_phase = phase;
    m_direction = m_velx < 0.0f ? DIR_LEFT : DIR_RIGHT;
    Update_Rotation_Hor();
    Update_Animation();
    Update_Flight_Color();
}

void Wraith::Update_Flight_Color()
{
    const auto alpha = static_cast<uint8_t>(190.0f + 32.0f * std::sin(m_phase * 3.0f));
    Set_Color(255, 255, 255, alpha);
}

void Wraith::Draw(SurfaceRequest* request)
{
    if (m_ghost_only && !editor_enabled) {
        const auto is_ghost_player = [this](const Sprite* sprite) {
            const auto* player = dynamic_cast<const LevelPlayer*>(sprite);
            return player && player->m_sprite_manager == m_sprite_manager && player->m_active &&
                !player->m_auto_destroy && player->m_alex_type == ALEX_GHOST;
        };
        if (!m_sprite_manager || (!is_ghost_player(m_sprite_manager->Get_Scene_Player()) &&
            !std::any_of(m_sprite_manager->objects.begin(), m_sprite_manager->objects.end(), is_ghost_player)))
            return;
    }
    Enemy::Draw(request);
}

void Wraith::DownGrade(bool force)
{
    if (m_dead)
        return;
    Set_Dead(true);
    m_velx = 0.0f;
    m_vely = 0.0f;
    if (force)
        Set_Rotation_Z(180.0f);
}

void Wraith::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (!player || !Can_Interact(*player) || collision->m_direction == DIR_UNDEFINED)
        return;
    if (collision->m_direction == DIR_TOP && player->m_state != STA_FLY) {
        DownGrade();
        pAudio->Play_Sound(m_kill_sound);
        player->Action_Jump(true);
        gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y, "", white, true);
        player->Add_Kill_Multiplier();
    }
    else if (!player->m_invincible) {
        player->DownGrade_Player();
    }
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_wraith = Register_Level_Object<Wraith>("enemy", "wraith");

} // namespace
} // namespace TSC
