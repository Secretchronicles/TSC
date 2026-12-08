#include "../level/object_factory.hpp"
#include "compactor.hpp"

#include "crate.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../enemies/enemy.hpp"
#include "../level/level_player.hpp"
#include "../user/savegame/save_level.hpp"
#include "../video/renderer.hpp"

#include <algorithm>
#include <cmath>

namespace TSC {

Compactor::Compactor(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "compactor"), m_stroke(attributes.fetch<float>("stroke", 128.0f))
{
    m_stroke = std::isfinite(m_stroke) ? std::clamp(m_stroke, 16.0f, 384.0f) : 128.0f;
    m_type = TYPE_ACTIVE_SPRITE;
    m_sprite_array = ARRAY_ACTIVE;
    m_name = _("Compactor");
    m_pos_z = 0.085f;
    Set_Image(pVideo->Get_Surface("blocks/metal/compactor.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

Compactor* Compactor::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["stroke"] = float_to_string(m_stroke);
    return new Compactor(attributes, m_sprite_manager);
}

xmlpp::Element* Compactor::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "stroke", m_stroke);
    return node;
}

void Compactor::Load_From_Savegame(SaveLevelObject* save)
{
    const float end = m_start_pos_y + m_stroke;
    const auto x = save->Read_Float("new_posx");
    const auto y = save->Read_Float("new_posy");
    const auto offset = save->Read_Float("compactor_offset");
    const float saved_y = y.value_or(offset ? m_start_pos_y + std::clamp(*offset, 0.0f, m_stroke) : m_pos_y);
    Set_Runtime_Pos(x.value_or(m_pos_x), std::clamp(saved_y, m_start_pos_y, end));
    m_extending = save->Get_Value("compactor_retracting") != "1" && m_pos_y < end;
    if (save->Get_Value("active") == "0")
        Set_Active(false);
}

bool Compactor::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    const float offset = m_pos_y - m_start_pos_y;
    const bool moved_horizontally = m_pos_x != m_start_pos_x;
    if (offset == 0.0f && m_extending && !moved_horizontally && m_active)
        return false;

    Sprite::Save_To_Savegame_XML_Node(element);
    // Retain the stroke offset for older save readers. Absolute coordinates avoid cancellation near zero.
    SaveLevelObject::Write_Float(element, "compactor_offset", offset);
    Save_Changed_Position(element);
    if (!m_active)
        Add_Property(element, "active", 0);
    if (!m_extending)
        Add_Property(element, "compactor_retracting", 1);
    return true;
}

void Compactor::Update()
{
    if (!m_active || !Can_Update_In_Range())
        return;

    const float step = pFramerate->m_speed_factor;
    if (!m_extending) {
        Set_Pos_Y(std::max(m_start_pos_y, m_pos_y - 2.0f * step));
        m_extending = m_pos_y <= m_start_pos_y;
        return;
    }

    const float end = m_start_pos_y + m_stroke;
    float travel = std::min(end - m_pos_y, 4.0f * step);
    if (travel <= 0.0f)
        return;

    GLRect sweep = m_col_rect;
    sweep.m_h += travel;
    SpriteList targets;
    m_sprite_manager->Get_Colliding_Objects(targets, sweep, true, this);

    const float bottom = m_col_rect.m_y + m_col_rect.m_h;
    // Solid scenery stops the head. Crates and living targets do not.
    for (const auto* target : targets) {
        if (target->m_active && target->m_massive_type == MASS_MASSIVE &&
            !dynamic_cast<const Crate*>(target) && !dynamic_cast<const LevelPlayer*>(target) &&
            !dynamic_cast<const Enemy*>(target) && target->m_col_rect.m_y > m_col_rect.m_y)
            travel = std::min(travel, std::max(0.0f, target->m_col_rect.m_y - bottom));
    }

    sweep.m_h = m_col_rect.m_h + travel;
    for (auto* target : targets) {
        if (!target->m_active || !sweep.Intersects(target->m_col_rect))
            continue;
        if (auto* crate = dynamic_cast<Crate*>(target))
            crate->Smash();
        else if (auto* player = dynamic_cast<LevelPlayer*>(target))
            player->DownGrade_Player(true, true, true);
        else if (auto* enemy = dynamic_cast<Enemy*>(target))
            enemy->DownGrade(true);
    }

    Set_Pos_Y(m_pos_y + travel);
    if (m_pos_y >= end || travel < 4.0f * step)
        m_extending = false;
}

void Compactor::Draw(SurfaceRequest* request)
{
    if (!m_valid_draw)
        return;
    const float length = m_pos_y - m_start_pos_y;
    if (length > 0) {
        const float center = m_pos_x + m_rect.m_w * 0.5f;
        const GLRect rod(center - 6, m_start_pos_y, 12, length + 4);
        const GLRect highlight(center - 2, m_start_pos_y, 3, length + 4);
        const Color steel(static_cast<uint8_t>(76), 91, 103, 255);
        const Color light(static_cast<uint8_t>(163), 183, 197, 255);
        auto* rod_request = new RectRequest();
        pVideo->Draw_Rect(&rod, m_pos_z - 0.000002f, &steel, rod_request);
        rod_request->m_no_camera = m_no_camera;
        pRenderer->Add(rod_request);
        auto* highlight_request = new RectRequest();
        pVideo->Draw_Rect(&highlight, m_pos_z - 0.000001f, &light, highlight_request);
        highlight_request->m_no_camera = m_no_camera;
        pRenderer->Add(highlight_request);
    }
    Sprite::Draw(request);
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_compactor = Register_Level_Object<Compactor>("compactor");

} // namespace
} // namespace TSC
