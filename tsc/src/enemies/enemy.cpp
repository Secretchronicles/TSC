/***************************************************************************
 * enemy.cpp  -  base class for all enemies
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/
/*
   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "../objects/crate.hpp"
#include "../objects/slope.hpp"
#include "../core/math/random.hpp"
#include "../enemies/enemy.hpp"
#include <cmath>
#include "../core/camera.hpp"
#include "../core/xml_attributes.hpp"
#include "../video/animation.hpp"
#include "../video/renderer.hpp"
#include "../user/savegame/save.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../level/level_player.hpp"
#include "../level/level_manager.hpp"
#include "../level/level_settings.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level_editor.hpp"
#include "../scripting/events/die_event.hpp"
#include "../gui/hud.hpp"
#include "../objects/jewel.hpp"
#include "../objects/path.hpp"

#include <algorithm>
#include <limits>
#include <memory>

namespace TSC {

/* *** *** *** *** *** *** Enemy *** *** *** *** *** *** *** *** *** *** *** */

namespace {

std::optional<std::pair<float, float>> Clip_Sight_Line(const GLRect& rect, const GLPoint& from, const GLPoint& to)
{
    if (rect.m_w <= 0.0f || rect.m_h <= 0.0f)
        return std::nullopt;

    float first = 0.0f;
    float last = 1.0f;
    const auto clip_axis = [&](float origin, float delta, float low, float high) {
        if (delta == 0.0f)
            return origin >= low && origin <= high;
        const float low_fraction = (low - origin) / delta;
        const float high_fraction = (high - origin) / delta;
        first = std::max(first, std::min(low_fraction, high_fraction));
        last = std::min(last, std::max(low_fraction, high_fraction));
        return first <= last;
    };
    if (!clip_axis(from.m_x, to.m_x - from.m_x, rect.m_x, rect.m_x + rect.m_w) ||
        !clip_axis(from.m_y, to.m_y - from.m_y, rect.m_y, rect.m_y + rect.m_h))
        return std::nullopt;
    return std::make_pair(first, last);
}

bool Slope_Blocks_Sight(const Slope& slope, const GLPoint& from, const GLPoint& to,
                       float half_width, float half_height)
{
    const auto& rect = slope.m_col_rect;
    const GLRect bounds(rect.m_x - half_width, rect.m_y - half_height,
                        rect.m_w + 2.0f * half_width, rect.m_h + 2.0f * half_height);
    const auto interval = Clip_Sight_Line(bounds, from, to);
    if (!interval)
        return false;

    const float dx = to.m_x - from.m_x;
    const float dy = to.m_y - from.m_y;
    const auto intersects_at = [&](float t) {
        const float x = from.m_x + t * dx;
        const auto surface = slope.Support_Height(x - half_width, x + half_width);
        return surface && from.m_y + t * dy + half_height >= *surface;
    };
    const auto [first, last] = *interval;
    if (intersects_at(first) || intersects_at(last))
        return true;

    // The highest support under a moving footprint changes from the slope
    // to the fixed crest once the footprint reaches a top corner.
    if (dx != 0.0f && half_width > 0.0f) {
        for (const float x : {rect.m_x + half_width, rect.m_x + rect.m_w - half_width}) {
            const float t = (x - from.m_x) / dx;
            if (t > first && t < last && intersects_at(t))
                return true;
        }
    }
    return false;
}

const LevelPlayer* Living_Player_In_Scene(const Sprite* sprite, const SpriteManager& scene)
{
    const auto* player = dynamic_cast<const LevelPlayer*>(sprite);
    if (!player || !player->m_active || player->m_auto_destroy || player->m_alex_type == ALEX_DEAD ||
        player->m_sprite_manager != &scene)
        return nullptr;
    return player;
}

template <typename Visitor>
void Visit_Living_Players(const SpriteManager& scene, Visitor visit)
{
    // Keep the active player first when multiple targets are equally close.
    const auto* active_player = scene.Get_Scene_Player();
    if (const auto* player = Living_Player_In_Scene(active_player, scene))
        visit(*player);
    for (const auto* sprite : scene.objects) {
        if (sprite != active_player && sprite->m_sprite_array == ARRAY_PLAYER) {
            if (const auto* player = Living_Player_In_Scene(sprite, scene))
                visit(*player);
        }
    }
}

template <typename Region>
bool Has_Player_In(const SpriteManager& scene, const Region& region, bool include_ghosts)
{
    const auto overlaps = [&](const Sprite* sprite) {
        const auto* player = Living_Player_In_Scene(sprite, scene);
        return player && (include_ghosts || player->m_alex_type != ALEX_GHOST) &&
            region.Intersects(player->m_col_rect);
    };

    const auto* active_player = scene.Get_Scene_Player();
    return overlaps(active_player) || std::any_of(scene.objects.begin(), scene.objects.end(), [&](const Sprite* sprite) {
        return sprite != active_player && sprite->m_sprite_array == ARRAY_PLAYER && overlaps(sprite);
    });
}

} // namespace

bool Enemy::Has_Player_In_Region(const GLRect& region, bool include_ghosts) const
{
    return m_sprite_manager && m_sprite_manager->Has_Living_Player_In(region, include_ghosts);
}

bool Enemy::Has_Player_In_Region(const GLCircle& region, bool include_ghosts) const
{
    return m_sprite_manager && Has_Player_In(*m_sprite_manager, region, include_ghosts);
}

ObjectDirection Enemy::Player_Direction_In_Regions(const GLRect& left, const GLRect& right) const
{
    if (!m_sprite_manager)
        return DIR_UNDEFINED;

    const auto origin = m_col_rect.Get_pos_middle();
    ObjectDirection direction = DIR_UNDEFINED;
    float best_distance = std::numeric_limits<float>::infinity();
    Visit_Living_Players(*m_sprite_manager, [&](const LevelPlayer& player) {
        if (player.m_alex_type == ALEX_GHOST)
            return;
        auto centerline = player.m_col_rect;
        centerline.m_x += centerline.m_w * 0.5f;
        centerline.m_w = 1.0f;
        const auto side = centerline.Intersects(left) ? DIR_LEFT :
                          centerline.Intersects(right) ? DIR_RIGHT : DIR_UNDEFINED;
        if (side == DIR_UNDEFINED)
            return;

        const auto center = player.m_col_rect.Get_pos_middle();
        const float dx = center.m_x - origin.m_x;
        const float dy = center.m_y - origin.m_y;
        const float distance = dx * dx + dy * dy;
        if (distance < best_distance) {
            best_distance = distance;
            direction = side;
        }
    });
    return direction;
}

std::optional<GLPoint> Enemy::Player_Target(float horizontal_range, float vertical_range, TargetAnchor anchor,
                                           float min_horizontal_range, ObjectDirection facing, TargetVisibility visibility,
                                           std::optional<float> min_vertical_offset) const
{
    if (!m_sprite_manager)
        return std::nullopt;

    const float vertical_anchor = anchor == TargetAnchor::Feet ? 1.0f : 0.5f;
    const auto from = m_col_rect.Get_pos_middle();
    std::optional<GLPoint> target;
    float best_distance = 0.0f;
    SpriteList objects;
    Visit_Living_Players(*m_sprite_manager, [&](const LevelPlayer& player) {
        const auto& rect = player.m_col_rect;
        const float dx = rect.m_x + rect.m_w * 0.5f - from.m_x;
        const float dy = rect.m_y + rect.m_h * vertical_anchor - (m_col_rect.m_y + m_col_rect.m_h * vertical_anchor);
        if (std::abs(dx) < min_horizontal_range || std::abs(dx) > horizontal_range || std::abs(dy) > vertical_range)
            return;
        if (min_vertical_offset && dy < *min_vertical_offset)
            return;
        if ((facing == DIR_LEFT && dx >= 0.0f) || (facing == DIR_RIGHT && dx <= 0.0f))
            return;
        const float distance = dx * dx + dy * dy;
        if (target && distance >= best_distance)
            return;

        if (visibility != TargetVisibility::Ignore) {
            // Range may be measured at the feet, but visibility is checked between the bodies.
            const auto to = rect.Get_pos_middle();
            const bool check_dive_path = visibility == TargetVisibility::Require_Clear_Dive;
            const float half_dive_width = check_dive_path ? m_col_rect.m_w * 0.5f : 0.0f;
            const float half_dive_height = check_dive_path ? m_col_rect.m_h * 0.5f : 0.0f;
            const float dive_start_bottom = m_col_rect.m_y + m_col_rect.m_h;
            const GLRect bounds(std::min(from.m_x, to.m_x) - half_dive_width,
                                std::min(from.m_y, to.m_y) - half_dive_height,
                                std::abs(to.m_x - from.m_x) + 2.0f * half_dive_width,
                                std::abs(to.m_y - from.m_y) + 2.0f * half_dive_height);
            objects.clear();
            m_sprite_manager->Get_Colliding_Objects(objects, bounds, false, this);
            for (const auto* object : objects) {
                if (!object->m_active ||
                    (object->m_sprite_array != ARRAY_MASSIVE && object->m_sprite_array != ARRAY_ACTIVE))
                    continue;
                if (const auto* slope = dynamic_cast<const Slope*>(object)) {
                    if (slope->m_massive_type == MASS_MASSIVE &&
                        Slope_Blocks_Sight(*slope, from, to, half_dive_width, half_dive_height))
                        return;
                    continue;
                }

                const auto& obstacle = object->m_col_rect;
                if (object->m_massive_type == MASS_MASSIVE) {
                    // Expand the obstacle by the diver's body to test its swept rectangle.
                    const GLRect solid(obstacle.m_x - half_dive_width, obstacle.m_y - half_dive_height,
                                       obstacle.m_w + 2.0f * half_dive_width, obstacle.m_h + 2.0f * half_dive_height);
                    if (Clip_Sight_Line(solid, from, to))
                        return;
                }

                // Test where the bottom of the book first crosses the platform's top.
                if (check_dive_path && object->m_massive_type == MASS_HALFMASSIVE &&
                    dive_start_bottom < obstacle.m_y && to.m_y + half_dive_height >= obstacle.m_y) {
                    const float fraction = (obstacle.m_y - dive_start_bottom) / (to.m_y - from.m_y);
                    const float x_at_top = from.m_x + fraction * (to.m_x - from.m_x);
                    if (x_at_top + half_dive_width >= obstacle.m_x &&
                        x_at_top - half_dive_width <= obstacle.m_x + obstacle.m_w)
                        return;
                }
            }
        }

        target = GLPoint(dx, dy);
        best_distance = distance;
    });
    return target;
}

Enemy::Enemy(SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "enemy")
{
    m_sprite_array = ARRAY_ENEMY;
    m_type = TYPE_ENEMY;
    m_blowable = true;

    m_camera_range = 1500;

    m_massive_type = MASS_MASSIVE;
    m_state = STA_FALL;
    m_can_be_ground = true;
    m_dead = false;
    m_counter = 0.0f;
    m_dying_counter = 0.0f;
    m_color = COL_DEFAULT;

    m_kill_sound = "enemy/furball/die.ogg";
    m_kill_points = 10;

    m_velx_max = 0.0f;
    m_velx_gain = 0.0f;

    m_fire_resistant = false;
    m_can_be_hit_from_shell = true;
}

Enemy::~Enemy(void)
{

}

bool Enemy::Set_Custom_Scale(float scale)
{
    if (!std::isfinite(scale) || scale < 0.25f || scale > 4.0f || m_dead)
        return false;

    // Normalize any old visual-only scale before resizing collision bounds.
    if (!m_scale_affects_rect)
        Set_Scale(1.0f);
    Set_Scale_Affects_Rect(true);
    Set_Scale(scale, true);
    Update_Position_Rect();
    m_custom_scale = scale;
    return true;
}

bool Enemy::Set_Ghost_Style(GhostTint tint, float opacity, bool flicker)
{
    if (!std::isfinite(opacity) || opacity < 0.0f || opacity > 1.0f)
        return false;
    m_ghost_style_set = true;
    m_ghost_tint = tint;
    m_ghost_opacity = opacity;
    m_ghost_flicker = flicker;
    return true;
}

void Enemy::Set_Ghost_Motion(bool ignore_gravity, bool pause_animation, bool passthrough_terrain)
{
    m_ghost_motion_set = true;
    m_ignore_gravity = ignore_gravity;
    m_passthrough_terrain = passthrough_terrain;
    if (Ignores_Terrain(m_ground_object))
        Reset_On_Ground();
    Set_Animation_Paused(pause_animation);
}

bool Enemy::Set_Ghost_Path(const std::string& path, float speed)
{
    if (!std::isfinite(speed) || speed <= 0.0f)
        return false;

    m_ghost_path_set = true;
    m_ghost_path_speed = speed;
    if (path.empty()) {
        m_ghost_path.reset();
        m_ghost_path_position_pending = false;
    }
    else if (!m_ghost_path || m_ghost_path->m_path_identifier != path) {
        m_ghost_path = std::make_shared<PathState>(m_sprite_manager);
        m_ghost_path_position_pending = false;
        // Link on movement, after all authored objects have been loaded.
        m_ghost_path->m_path_identifier = path;
    }
    return true;
}

void Enemy::Update_Ghost_Path_Reference(const std::string& previous, const std::string& identifier)
{
    if (m_ghost_path && m_ghost_path->m_path_identifier == previous)
        m_ghost_path->m_path_identifier = identifier;
}

bool Enemy::Set_Ghost_Flight(float speed, bool pursue, float amplitude, float period)
{
    if (!std::isfinite(speed) || speed < 0.0f || !std::isfinite(amplitude) || amplitude < 0.0f ||
        !std::isfinite(period) || period <= 0.0f)
        return false;

    m_ghost_flight_set = true;
    m_ghost_flight_speed = speed;
    m_ghost_pursue = pursue;
    m_ghost_wave_height = amplitude;
    m_ghost_wave_period = period;
    return true;
}

void Enemy::Restore_Ghost_Path_Position(unsigned int segment, float offset, bool forward)
{
    if (!m_ghost_path || !std::isfinite(offset))
        return;

    m_ghost_path->m_current_segment = segment;
    m_ghost_path->m_current_segment_pos = offset;
    m_ghost_path->m_forward = forward;
    m_ghost_path_position_pending = true;
}

void Enemy::Collide_Move()
{
    if (m_dead || m_state == STA_OBJ_LINKED ||
        (!m_ghost_path && m_ghost_flight_speed == 0.0f && m_ghost_wave_height == 0.0f)) {
        MovingSprite::Collide_Move();
        return;
    }
    if (!Can_Update_In_Range() || m_freeze_counter > 0.0f)
        return;

    if (m_ghost_path)
        Collide_Ghost_Path();
    else
        Collide_Ghost_Flight();
}

void Enemy::Collide_Ghost_Flight()
{
    const float step = pFramerate->m_speed_factor;
    float dx = m_velx * step;
    float dy = m_vely * step;
    if (m_ghost_flight_speed > 0.0f) {
        const float distance = m_ghost_flight_speed * step;
        dx = m_direction == DIR_LEFT ? -distance : distance;

        if (m_ghost_pursue) {
            // Ghost pursuit can follow a player even when terrain blocks sight.
            const float unlimited = std::numeric_limits<float>::infinity();
            const auto target = Player_Target(unlimited, unlimited, TargetAnchor::Center,
                                              0.0f, DIR_UNDEFINED, TargetVisibility::Ignore);
            if (target) {
                dx = target->m_x;
                dy = target->m_y;
                const float length = std::hypot(dx, dy);
                if (length > distance) {
                    dx *= distance / length;
                    dy *= distance / length;
                }
                if (dx != 0.0f)
                    Set_Direction(dx < 0.0f ? DIR_LEFT : DIR_RIGHT, false);
            }
        }
    }

    if (m_ghost_wave_height > 0.0f) {
        constexpr float cycle = 6.2831853f;
        const float phase = static_cast<float>(std::fmod(m_ghost_wave_phase +
            static_cast<double>(step) * cycle / (speedfactor_fps * static_cast<double>(m_ghost_wave_period)), cycle));
        dy += m_ghost_wave_height * (std::sin(phase) - std::sin(m_ghost_wave_phase));
        m_ghost_wave_phase = phase;
    }
    Col_Move(dx, dy, true, false, false);
}

void Enemy::Collide_Ghost_Path()
{
    // Keep the route alive if an out-of-level callback reconfigures the enemy.
    const auto current_route = m_ghost_path;
    auto& route = *current_route;
    // Relinking can reset the path cursor before a saved position is applied.
    const auto saved_segment = route.m_current_segment;
    const auto saved_offset = route.m_current_segment_pos;
    const bool saved_forward = route.m_forward;
    if (route.m_sprite_manager != m_sprite_manager || (route.m_path && route.m_path->m_auto_destroy)) {
        const auto identifier = route.m_path_identifier;
        route.Set_Path_Identifier({});
        route.m_path_identifier = identifier;
        route.Set_Sprite_Manager(m_sprite_manager);
    }
    if (!route.m_path || m_ghost_path_position_pending)
        route.Set_Path_Identifier(route.m_path_identifier);
    if (!route.m_path || route.m_path->m_segments.empty()) {
        MovingSprite::Collide_Move();
        return;
    }

    if (m_ghost_path_position_pending) {
        if (saved_segment < route.m_path->m_segments.size()) {
            const auto& line = route.m_path->m_segments[saved_segment];
            route.m_current_segment = saved_segment;
            route.m_current_segment_pos = std::clamp(saved_offset, 0.0f, line.m_distance);
            route.m_forward = saved_forward;
            route.m_pos_x = line.m_x1 + line.m_ux * route.m_current_segment_pos;
            route.m_pos_y = line.m_y1 + line.m_uy * route.m_current_segment_pos;
        }
        m_ghost_path_position_pending = false;
    }

    // Calculate the desired route position, then let normal collision handling move the enemy.
    const auto segment = route.m_current_segment;
    const auto offset = route.m_current_segment_pos;
    const auto position_x = route.m_pos_x;
    const auto position_y = route.m_pos_y;
    const bool forward = route.m_forward;
    const bool can_continue = route.Path_Move(m_ghost_path_speed * pFramerate->m_speed_factor);
    const auto target = route.Get_World_Position();
    Col_Move(target.m_x - m_pos_x, target.m_y - m_pos_y, true, false, false);
    if (m_ghost_path != current_route || !route.m_path)
        return;
    if (!Is_Float_Equal(m_pos_x, target.m_x) || !Is_Float_Equal(m_pos_y, target.m_y)) {
        route.m_current_segment = segment;
        route.m_current_segment_pos = offset;
        route.m_pos_x = position_x;
        route.m_pos_y = position_y;
        route.m_forward = forward;
    }
    else if (!can_continue && !route.m_path->m_rewind) {
        route.Move_Toggle();
    }
}

void Enemy::Load_Ghost_Settings(XmlAttributes& attributes)
{
    if (attributes.exists("ghost_flight_speed")) {
        Set_Ghost_Flight(attributes.fetch<float>("ghost_flight_speed", 0.0f),
            attributes.fetch<bool>("ghost_pursue", false), attributes.fetch<float>("ghost_wave_height", 0.0f),
            attributes.fetch<float>("ghost_wave_period", 1.0f));
        const auto phase = attributes.fetch<float>("ghost_wave_phase", 0.0f);
        if (std::isfinite(phase))
            m_ghost_wave_phase = phase;
    }
    if (attributes.exists("ghost_path")) {
        Set_Ghost_Path(attributes["ghost_path"], attributes.fetch<float>("ghost_path_speed", 2.0f));
        if (attributes.exists("ghost_path_segment"))
            Restore_Ghost_Path_Position(attributes.fetch<unsigned int>("ghost_path_segment", 0),
                attributes.fetch<float>("ghost_path_offset", 0.0f), attributes.fetch<bool>("ghost_path_forward", true));
    }
    if (attributes.exists("ghost_no_gravity") || attributes.exists("ghost_pause_animation") ||
        attributes.exists("ghost_through_terrain"))
        Set_Ghost_Motion(attributes.fetch<bool>("ghost_no_gravity", false),
            attributes.fetch<bool>("ghost_pause_animation", false),
            attributes.fetch<bool>("ghost_through_terrain", false));
    if (!attributes.exists("ghost_style"))
        return;

    const auto& style = attributes["ghost_style"];
    const auto tint = style == "white" ? GhostTint::White
        : style == "blue" ? GhostTint::Blue : GhostTint::Original;
    Set_Ghost_Style(tint, attributes.fetch<float>("ghost_opacity", 0.65f),
        attributes.fetch<bool>("ghost_flicker", true));
}

void Enemy::Copy_Ghost_Settings_To(Enemy& copy) const
{
    if (m_ghost_style_set)
        copy.Set_Ghost_Style(m_ghost_tint, m_ghost_opacity, m_ghost_flicker);
    if (m_ghost_motion_set)
        copy.Set_Ghost_Motion(m_ignore_gravity, Is_Animation_Paused(), m_passthrough_terrain);
    if (m_ghost_path_set)
        copy.Set_Ghost_Path(m_ghost_path ? m_ghost_path->m_path_identifier : std::string(), m_ghost_path_speed);
    if (m_ghost_flight_set)
        copy.Set_Ghost_Flight(m_ghost_flight_speed, m_ghost_pursue, m_ghost_wave_height, m_ghost_wave_period);
}

void Enemy::Add_Ghost_Controls()
{
    auto& manager = CEGUI::WindowManager::getSingleton();
    auto* tint = static_cast<CEGUI::Combobox*>(manager.createWindow("TSCLook256/Combobox", "editor_enemy_ghost_tint"));
    tint->setReadOnly(true);
    const auto add_tint = [this, tint](const CEGUI::String& label, GhostTint value) {
        auto* entry = new CEGUI::ListboxTextItem(label, static_cast<unsigned int>(value));
        tint->addItem(entry);
        if (m_ghost_tint == value) {
            tint->setItemSelectState(entry, true);
            tint->setText(label);
        }
    };
    add_tint(UTF8_("Original"), GhostTint::Original);
    add_tint(UTF8_("White"), GhostTint::White);
    add_tint(UTF8_("Blue"), GhostTint::Blue);
    tint->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, [this, tint](const CEGUI::EventArgs&) {
        const auto* entry = tint->getSelectedItem();
        if (entry)
            Set_Ghost_Style(static_cast<GhostTint>(entry->getID()), m_ghost_opacity, m_ghost_flicker);
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Ghost tint"), UTF8_("Color tint for this enemy."), tint);

    auto* opacity = static_cast<CEGUI::Spinner*>(manager.createWindow("TSCLook256/Spinner", "editor_enemy_ghost_opacity"));
    opacity->setTextInputMode(CEGUI::Spinner::FloatingPoint);
    opacity->setMinimumValue(0.0);
    opacity->setMaximumValue(1.0);
    opacity->setStepSize(0.05);
    opacity->setCurrentValue(m_ghost_opacity);
    opacity->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this, opacity](const CEGUI::EventArgs&) {
        return Set_Ghost_Style(m_ghost_tint, static_cast<float>(opacity->getCurrentValue()), m_ghost_flicker);
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Opacity"), UTF8_("Zero is invisible, one is fully opaque."), opacity);

    auto* flicker = static_cast<CEGUI::ToggleButton*>(manager.createWindow("TSCLook256/Checkbox", "editor_enemy_ghost_flicker"));
    flicker->setSelected(m_ghost_flicker);
    flicker->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this, flicker](const CEGUI::EventArgs&) {
        return Set_Ghost_Style(m_ghost_tint, m_ghost_opacity, flicker->isSelected());
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Ghost flicker"), UTF8_("Vary the opacity while the enemy moves."), flicker);

    auto* no_gravity = static_cast<CEGUI::ToggleButton*>(manager.createWindow("TSCLook256/Checkbox", "editor_enemy_ghost_no_gravity"));
    no_gravity->setSelected(m_ignore_gravity);
    no_gravity->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this, no_gravity](const CEGUI::EventArgs&) {
        Set_Ghost_Motion(no_gravity->isSelected(), Is_Animation_Paused(), m_passthrough_terrain);
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Ignore gravity"), UTF8_("Move without falling acceleration."), no_gravity);

    auto* pause = static_cast<CEGUI::ToggleButton*>(manager.createWindow("TSCLook256/Checkbox", "editor_enemy_ghost_pause_animation"));
    pause->setSelected(Is_Animation_Paused());
    pause->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this, pause](const CEGUI::EventArgs&) {
        Set_Ghost_Motion(m_ignore_gravity, pause->isSelected(), m_passthrough_terrain);
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Pause frame animation"), UTF8_("Keep the current frame of an animation."), pause);

    auto* through_terrain = static_cast<CEGUI::ToggleButton*>(manager.createWindow("TSCLook256/Checkbox", "editor_enemy_ghost_through_terrain"));
    through_terrain->setSelected(m_passthrough_terrain);
    through_terrain->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this, through_terrain](const CEGUI::EventArgs&) {
        Set_Ghost_Motion(m_ignore_gravity, Is_Animation_Paused(), through_terrain->isSelected());
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Pass through terrain"), UTF8_("Ignore walls and floors made from level terrain tiles."), through_terrain);

    auto* path = static_cast<CEGUI::Editbox*>(manager.createWindow("TSCLook256/Editbox", "editor_enemy_ghost_path"));
    if (m_ghost_path)
        path->setText(reinterpret_cast<const CEGUI::utf8*>(m_ghost_path->m_path_identifier.c_str()));
    path->subscribeEvent(CEGUI::Editbox::EventTextChanged, [this, path](const CEGUI::EventArgs&) {
        return Set_Ghost_Path(path->getText().c_str(), m_ghost_path_speed);
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Ghost path"), UTF8_("Path identifier. Leave empty for normal enemy movement."), path);

    auto* speed = static_cast<CEGUI::Spinner*>(manager.createWindow("TSCLook256/Spinner", "editor_enemy_ghost_path_speed"));
    speed->setTextInputMode(CEGUI::Spinner::FloatingPoint);
    speed->setMinimumValue(0.1);
    speed->setMaximumValue(100);
    speed->setStepSize(0.1);
    speed->setCurrentValue(m_ghost_path_speed);
    speed->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this, speed](const CEGUI::EventArgs&) {
        return Set_Ghost_Path(m_ghost_path ? m_ghost_path->m_path_identifier : std::string(),
            static_cast<float>(speed->getCurrentValue()));
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Ghost path speed"), UTF8_("Speed along the path."), speed);

    const auto add_flight_value = [&](const char* id, const CEGUI::String& label, float Enemy::*setting,
                                     float minimum, float maximum) {
        auto* field = static_cast<CEGUI::Spinner*>(manager.createWindow("TSCLook256/Spinner", id));
        field->setTextInputMode(CEGUI::Spinner::FloatingPoint);
        field->setMinimumValue(minimum);
        field->setMaximumValue(maximum);
        field->setStepSize(0.1);
        field->setCurrentValue(this->*setting);
        field->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this, field, setting](const CEGUI::EventArgs&) {
            this->*setting = static_cast<float>(field->getCurrentValue());
            m_ghost_flight_set = true;
            return true;
        });
        pLevel_Editor->Add_Config_Widget(label, "", field);
    };
    add_flight_value("editor_enemy_ghost_flight_speed", UTF8_("Ghost flight speed"), &Enemy::m_ghost_flight_speed, 0.0f, 100.0f);
    add_flight_value("editor_enemy_ghost_wave_height", UTF8_("Ghost wave amplitude"), &Enemy::m_ghost_wave_height, 0.0f, 1000.0f);
    add_flight_value("editor_enemy_ghost_wave_period", UTF8_("Ghost wave period (seconds)"), &Enemy::m_ghost_wave_period, 0.1f, 100.0f);

    auto* pursue = static_cast<CEGUI::ToggleButton*>(manager.createWindow("TSCLook256/Checkbox", "editor_enemy_ghost_pursue"));
    pursue->setSelected(m_ghost_pursue);
    pursue->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this, pursue](const CEGUI::EventArgs&) {
        return Set_Ghost_Flight(m_ghost_flight_speed, pursue->isSelected(), m_ghost_wave_height, m_ghost_wave_period);
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Pursue Alex"), UTF8_("Follow Alex when a positive ghost flight speed is set."), pursue);
}

void Enemy::Editor_Activate()
{
    if (pLevel_Editor->m_enabled)
        Editor_Init();
}

void Enemy::Draw(SurfaceRequest* request)
{
    if (m_ghost_tint == GhostTint::Original && m_ghost_opacity == 1.0f && !m_ghost_flicker) {
        MovingSprite::Draw(request);
        return;
    }
    if (!m_valid_draw)
        return;

    std::unique_ptr<SurfaceRequest> owned;
    if (!request) {
        owned = std::make_unique<SurfaceRequest>();
        request = owned.get();
    }

    MovingSprite::Draw(request);
    if (request->m_combine_type == 0 && m_ghost_tint != GhostTint::Original) {
        request->m_combine_type = GL_ADD;
        const float warmth = m_ghost_tint == GhostTint::Blue ? 0.12f : 0.56f;
        request->m_combine_color[0] = warmth;
        request->m_combine_color[1] = m_ghost_tint == GhostTint::Blue ? 0.35f : warmth;
        request->m_combine_color[2] = 0.56f;
    }
    const float flicker = m_ghost_flicker ? 0.88f + 0.12f * std::sin(m_ghost_phase) : 1.0f;
    request->m_color.alpha = static_cast<uint8_t>(std::lround(request->m_color.alpha * m_ghost_opacity * flicker));
    if (owned)
        pRenderer->Add(owned.release());
}

void Enemy::Load_From_Savegame(SaveLevelObject* save_object)
{
    MovingSprite::Load_From_Savegame(save_object);
    if (const auto scale = save_object->Read_Float("custom_scale"))
        Set_Custom_Scale(*scale);

    Load_Ghost_Settings(save_object->m_properties);
    if (m_ghost_flicker) {
        if (const auto phase = save_object->Read_Float("ghost_flicker_phase"))
            m_ghost_phase = *phase;
    }

    if (save_object->Read_Int("dead").value_or(0) <= 0)
        return;

    // Restoring an existing death must not fire the gameplay event again.
    m_dead = true;
    m_can_be_ground = false;
    m_massive_type = MASS_PASSIVE;
    Update_Valid_Update();

    m_dying_counter = std::max(0.0f, save_object->Read_Float("dying_elapsed").value_or(0.0f));
    if (const auto rotation = save_object->Read_Float("dying_rotation"))
        Set_Rotation_Z(*rotation);
    if (const auto scale = save_object->Read_Float("dying_scale_x"); scale && *scale > 0.0f)
        Set_Scale_X(*scale);
    if (const auto scale = save_object->Read_Float("dying_scale_y"); scale && *scale > 0.0f)
        Set_Scale_Y(*scale);
}

bool Enemy::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    MovingSprite::Save_To_Savegame_XML_Node(p_element);
    if (m_custom_scale != 1.0f)
        SaveLevelObject::Write_Float(p_element, "custom_scale", m_custom_scale);
    Save_Ghost_Settings(p_element, true);


    // Inactive corpses only need the death flag.
    if (m_dead) {
        Add_Property(p_element, "dead", 1);
        if (m_active) {
            SaveLevelObject::Write_Float(p_element, "dying_elapsed", m_dying_counter);
            SaveLevelObject::Write_Float(p_element, "dying_rotation", m_rotation);
            SaveLevelObject::Write_Float(p_element, "dying_scale_x", m_scale_x);
            SaveLevelObject::Write_Float(p_element, "dying_scale_y", m_scale_y);
        }
    }

    return true;
}

void Enemy::Set_Dead(bool enable /* = true */)
{
    m_dead = enable;
    m_can_be_ground = false; // Once dead can’t stand on it anymore

    if (m_dead) {
        // Issue the die event
        Scripting::DieEvent evt;
        evt.Fire(*this);
    }

    Update_Valid_Update();
}

void Enemy::Update(void)
{
    MovingSprite::Update();
    if (m_ghost_flicker)
        m_ghost_phase = std::fmod(m_ghost_phase + 0.2f * pFramerate->m_speed_factor, 6.2831853f);

    // dying animation
    if (m_dead && m_active) {
        Update_Dying();
    }
}

void Enemy::Update_Dying()
{
    // Increase dying animation counter
    m_dying_counter += pFramerate->m_speed_factor;

    // By convention, enemies’ DownGrade(true) implementation
    // turns them upside down.
    // FIXME: Use a proper boolean for this.
    if (Is_Float_Equal(m_rotation, 180.0f))
        Update_Instant_Dying();
    else
        Update_Normal_Dying();
}

void Enemy::Update_Normal_Dying()
{
    float speed = pFramerate->m_speed_factor * 0.05f;

    Add_Scale_X(-speed * 0.5f);
    Add_Scale_Y(-speed);

    if (m_scale_y < 0.01f) {
        Set_Scale(1.0f);
        Set_Active(false);
    }
}

void Enemy::Update_Instant_Dying()
{
    // a little bit upwards first
    if (m_dying_counter < 5.0f)
        Move(0.0f, -5.0f);
    // Let the dying enemy fall until it reaches its scene's lower boundary.
    else if (const auto* bounds = Get_Movement_Bounds(); bounds && m_col_rect.m_y < bounds->m_y)
        Move(0.0f, 20.0f);
    // if below disable
    else {
        m_rotation = 0.0f;
        Set_Active(false);
    }
}

void Enemy::Update_Velocity(void)
{
    // note: this is currently only useful for walker enemy types
    if (m_direction == DIR_RIGHT) {
        if (m_velx < m_velx_max) {
            Add_Velocity_X_Max(m_velx_gain, m_velx_max);
            Set_Animation_Speed(m_velx / m_velx_max);
        }
        else if (m_velx > m_velx_max) {
            Add_Velocity_X_Min(-m_velx_gain, m_velx_max);
            Set_Animation_Speed(m_velx / m_velx_max);
        }
    }
    else if (m_direction == DIR_LEFT) {
        if (m_velx > -m_velx_max) {
            Add_Velocity_X_Min(-m_velx_gain, -m_velx_max);
            Set_Animation_Speed(m_velx / -m_velx_max);
        }
        else if (m_velx < -m_velx_max) {
            Add_Velocity_X_Max(m_velx_gain, -m_velx_max);
            Set_Animation_Speed(m_velx / -m_velx_max);
        }
    }
}

void Enemy::Generate_Hit_Animation(ParticleEmitter* anim /* = NULL */) const
{
    std::unique_ptr<ParticleEmitter> hit_effect;
    if (!anim) {
        if (!m_sprite_manager)
            return;
        // Create an emitter when the caller has not supplied one.
        hit_effect = std::make_unique<ParticleEmitter>(m_sprite_manager);
        anim = hit_effect.get();
    }

    anim->Set_Emitter_Rect(m_col_rect.m_x, m_pos_y + (m_col_rect.m_h / 3), m_col_rect.m_w);
    anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
    anim->Set_Quota(4);
    anim->Set_Pos_Z(m_pos_z - m_pos_z_delta);
    anim->Set_Time_to_Live(0.3f);
    Color col_rand = Color(static_cast<uint8_t>(Presentation_Random(5)), Presentation_Random(5), Presentation_Random(100), 0);
    // not bright enough
    /*if( col_rand.red + col_rand.green + col_rand.blue < 250 )
    {
        // boost a random color
        unsigned int rand_color = ( Presentation_Random(3) );

        // yellow
        if( rand_color == 0 )
        {
            col_rand.red = 175;
            col_rand.green = 175;
        }
        // green
        else if( rand_color == 1 )
        {
            col_rand.green = 175;
        }
        // blue
        else
        {
            col_rand.blue = 175;
        }
    }*/
    anim->Set_Color(Color(static_cast<uint8_t>(250), 250, 150, 255), col_rand);
    anim->Set_Speed(0.5f, 2.6f);
    anim->Set_Scale(0.2f, 0.6f);
    anim->Set_Direction_Range(220, 100);
    anim->Set_Fading_Alpha(true);
    //anim->Set_Fading_Size( 1 );
    anim->Set_Blending(BLEND_ADD);

    if (hit_effect) {
        hit_effect->Emit();
        m_sprite_manager->Add_Animation(std::move(hit_effect));
    }
}

void Enemy::Handle_Collision(ObjectCollision* collision)
{
    if (m_dead) {
        return;
    }

    if (collision->m_array == ARRAY_PLAYER) {
        if (auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
            player && player->Try_Lemon_Hit(*this, Get_Opposite_Direction(collision->m_direction)))
            return;
    }

    MovingSprite::Handle_Collision(collision);
}

void Enemy::Handle_Collision_Lava(ObjectCollision* p_collision)
{
    if (p_collision->m_direction == DIR_UNDEFINED)
        return;

    // Delegate to Lava::Handle_Collision_Enemy()
    Send_Collision(p_collision);
}

void Enemy::Handle_Overhead_Crate(const ObjectCollision& collision)
{
    if (collision.m_direction != DIR_TOP)
        return;

    if (auto* crate = dynamic_cast<Crate*>(collision.m_obj)) {
        // A crate from above damages the enemy and loses its support.
        DownGrade(true);
        crate->Reset_On_Ground();
    }
}

void Enemy::Handle_Collision_Massive(ObjectCollision* p_collision)
{
    if (dynamic_cast<const Crate*>(p_collision->m_obj))
        Send_Collision(p_collision);
    else
        MovingSprite::Handle_Collision_Massive(p_collision);
}

void Enemy::Handle_out_of_Level(ObjectDirection dir)
{
    // abyss
    if (dir == DIR_BOTTOM) {
        DownGrade(true);
    }

    if (Constrain_To_Level_Side(dir))
        Turn_Around(dir);
}

// Note that, depending on the ball type, this hook is only called
// if the enemy is vulnerable to the given type of ball (m_fire_reistant
// and m_ice_resistance).
void Enemy::Handle_Ball_Hit(const Ball& ball, const ObjectCollision* p_collision)
{
    Ball_Destroy_Animation(ball);

    // play enemy kill sound
    pAudio->Play_Sound(m_kill_sound);

    if (ball.m_ball_type == FIREBALL_DEFAULT) {
        if (const auto* player = ball.Get_Player_Origin())
            gp_hud->Add_Combo_Points(*player, m_kill_points, ball.m_pos_x, ball.m_pos_y, white);
        else
            gp_hud->Add_Points(m_kill_points, ball.m_pos_x, ball.m_pos_y);

        // Generate jewel
        Ball_Generate_Jewel(p_collision);

        Set_Active(false);
        DownGrade(true);
        if (auto* player = ball.Get_Player_Origin())
            player->Add_Kill_Multiplier();
    }
    else if (ball.m_ball_type == ICEBALL_DEFAULT) {
        Freeze();
    }
}

xmlpp::Element* Enemy::Save_To_XML_Node(xmlpp::Element* p_element)
{
    auto* node = MovingSprite::Save_To_XML_Node(p_element);
    Save_Ghost_Settings(node, m_spawned);
    return node;
}

void Enemy::Save_Ghost_Settings(xmlpp::Element* element, bool save_progress) const
{
    if (m_ghost_flight_set) {
        Add_Property(element, "ghost_flight_speed", float_to_roundtrip_string(m_ghost_flight_speed));
        Add_Property(element, "ghost_pursue", static_cast<int>(m_ghost_pursue));
        Add_Property(element, "ghost_wave_height", float_to_roundtrip_string(m_ghost_wave_height));
        Add_Property(element, "ghost_wave_period", float_to_roundtrip_string(m_ghost_wave_period));
        if (save_progress)
            Add_Property(element, "ghost_wave_phase", float_to_roundtrip_string(m_ghost_wave_phase));
    }
    if (m_ghost_path_set) {
        Add_Property(element, "ghost_path", m_ghost_path ? m_ghost_path->m_path_identifier : std::string());
        Add_Property(element, "ghost_path_speed", float_to_roundtrip_string(m_ghost_path_speed));
        if (save_progress && m_ghost_path && (m_ghost_path->m_path || m_ghost_path_position_pending)) {
            Add_Property(element, "ghost_path_segment", m_ghost_path->m_current_segment);
            Add_Property(element, "ghost_path_offset", float_to_roundtrip_string(m_ghost_path->m_current_segment_pos));
            Add_Property(element, "ghost_path_forward", static_cast<int>(m_ghost_path->m_forward));
        }
    }
    if (m_ghost_motion_set) {
        Add_Property(element, "ghost_no_gravity", static_cast<int>(m_ignore_gravity));
        Add_Property(element, "ghost_pause_animation", static_cast<int>(Is_Animation_Paused()));
        Add_Property(element, "ghost_through_terrain", static_cast<int>(m_passthrough_terrain));
    }
    if (!m_ghost_style_set)
        return;

    const char* style = m_ghost_tint == GhostTint::White ? "white"
        : m_ghost_tint == GhostTint::Blue ? "blue" : "original";
    Add_Property(element, "ghost_style", std::string(style));
    Add_Property(element, "ghost_opacity", float_to_roundtrip_string(m_ghost_opacity));
    Add_Property(element, "ghost_flicker", static_cast<int>(m_ghost_flicker));
    if (save_progress && m_ghost_flicker)
        SaveLevelObject::Write_Float(element, "ghost_flicker_phase", m_ghost_phase);
}

std::string Enemy::Create_Name() const
{
    std::stringstream ss;
    ss << m_name;
    if (m_ghost_tint != GhostTint::Original)
        ss << " (" << _("Ghost") << ")";
    ss << " " << _(Get_Direction_Name(m_start_direction).c_str());

    return ss.str();
}

bool Enemy::Is_Update_Valid()
{
    if (m_dead || m_freeze_counter)
        return false;

    return true;
}

void Enemy::Ball_Destroy_Animation(const Ball& ball)
{
    // animation
    auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
    anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
    anim->Set_Time_to_Live(0.2f, 0.4f);
    anim->Set_Fading_Alpha(true);
    anim->Set_Fading_Size(true);
    anim->Set_Speed(0.5f, 2.2f);
    anim->Set_Blending(BLEND_DRIVE);

    // Keep normal particle spacing, but spread out bursts on oversized enemies.
    constexpr unsigned int samples_per_axis = 16;
    constexpr float spacing = 15.0f;
    const float step_x = std::max(spacing, m_col_rect.m_w / samples_per_axis);
    const float step_y = std::max(spacing, m_col_rect.m_h / samples_per_axis);
    for (unsigned int x = 0; x < samples_per_axis && x * step_x < m_col_rect.m_w; ++x) {
        for (unsigned int y = 0; y < samples_per_axis && y * step_y < m_col_rect.m_h; ++y) {
            anim->Set_Pos(m_pos_x + x * step_x, m_pos_y + y * step_y);

            Color anim_color, anim_color_rand;
            if (ball.m_ball_type == FIREBALL_DEFAULT) {
                anim_color = Color(static_cast<uint8_t>(250), 170, 150);
                anim_color_rand = Color(static_cast<uint8_t>(Presentation_Random(5)), Presentation_Random(85), Presentation_Random(25), 0);
            }
            else {
                anim_color = Color(static_cast<uint8_t>(150), 150, 240);
                anim_color_rand = Color(static_cast<uint8_t>(Presentation_Random(80)), Presentation_Random(80), Presentation_Random(10), 0);
            }
            anim->Set_Color(anim_color, anim_color_rand);
            anim->Emit();
        }
    }

    if (m_sprite_manager)
        m_sprite_manager->Add_Animation(std::move(anim));
}

void Enemy::Ball_Generate_Jewel(const ObjectCollision* p_collision)
{
    // create jewel
    MovingSprite* jewel = new FallingJewel(m_sprite_manager, p_collision->m_direction);
    jewel->Set_Spawned(true);
    // set optimal position
    jewel->Set_Pos(m_rect.m_x + ((m_rect.m_w / 2) - (jewel->m_rect.m_w / 2)), m_rect.m_y + ((m_rect.m_h / 2) - (jewel->m_rect.m_h / 2)), true);
    // add jewel
    m_sprite_manager->Add(jewel);
}

void Enemy::Set_Massive_Type(MassiveType type)
{
    // Ignore to prevent "m" toggling in editor
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
