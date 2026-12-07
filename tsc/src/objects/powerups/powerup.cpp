/***************************************************************************
 * powerup.cpp  -  powerup classes
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/

#include "powerup.hpp"
#include "../../core/game_core.hpp"
#include "../../core/i18n.hpp"
#include "../../core/property_helper.hpp"
#include "../../core/xml_attributes.hpp"
#include "../../core/sprite_manager.hpp"
#include "../../level/level_settings.hpp"
#include "../../level/level_editor.hpp"
#include "../../level/level_player.hpp"
#include "../../video/gl_surface.hpp"
#include "../../video/renderer.hpp"
#include "../../level/level.hpp"
#include "../../scripting/events/activate_event.hpp"

namespace TSC {

PowerUp::PowerUp(SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "item")
{
    m_sprite_array = ARRAY_ACTIVE;
    m_massive_type = MASS_PASSIVE;
    m_type = TYPE_POWERUP;
    m_pos_z = 0.05f;
    m_gravity_max = 25.0f;

    m_counter = 0;
}

PowerUp::PowerUp(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : PowerUp(sprite_manager)
{
    Set_Wings(attributes.fetch<bool>("winged", false));
}

void PowerUp::Set_Wings(bool winged)
{
    m_winged = winged;
    if (m_winged) {
        m_vely = 0.0f;
        Reset_On_Ground();
    }
}

xmlpp::Element* PowerUp::Save_To_XML_Node(xmlpp::Element* element)
{
    auto* node = MovingSprite::Save_To_XML_Node(element);
    if (m_winged)
        Add_Property(node, "winged", true);
    return node;
}

void PowerUp::Editor_Activate()
{
    auto& widgets = CEGUI::WindowManager::getSingleton();
    auto* wings = static_cast<CEGUI::ToggleButton*>(widgets.createWindow("TSCLook256/Checkbox", "powerup_wings"));
    wings->setSelected(m_winged);
    wings->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this, wings](const CEGUI::EventArgs&) {
        Set_Wings(wings->isSelected());
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Wings"), UTF8_("Keep this power-up hovering in place."), wings);
}

void PowerUp::Collide_Move()
{
    if (!m_winged) {
        MovingSprite::Collide_Move();
        return;
    }

    // The player handles contact with stationary pickups through its own movement.
}

PowerUp::~PowerUp(void)
{
    //
}

void PowerUp::Load_From_Savegame(SaveLevelObject* save_object)
{
    MovingSprite::Load_From_Savegame(save_object);
}

void PowerUp::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // don't draw in editor mode if spawned
    if (m_spawned && editor_level_enabled) {
        return;
    }

    if (m_winged && m_image) {
        const auto* wings = pVideo->Get_Surface("game/items/powerup_wings.png");
        auto* wings_request = new SurfaceRequest();
        wings_request->m_no_camera = m_no_camera;
        // The gap between the wings spans 32 of the 80 artwork units.
        wings_request->m_scale_x = (m_col_rect.m_w / 32.0f) * (80.0f / wings->m_start_w);
        wings_request->m_scale_y = 28.0f / wings->m_start_h;
        const float width = wings->m_start_w * wings_request->m_scale_x;
        const float x = m_col_rect.m_x + (m_col_rect.m_w - width) * 0.5f;
        const float y = m_col_rect.m_y + (m_col_rect.m_h - 28.0f) * 0.5f;
        wings->Blit(x, y, m_pos_z - m_pos_z_delta, wings_request);
        pRenderer->Add(wings_request);
    }

    MovingSprite::Draw(request);
}

bool PowerUp::Is_Update_Valid(void)
{
    // if not visible
    if (!m_active) {
        return false;
    }

    return true;
}

void PowerUp::Activate()
{
    if (m_sprite_manager) {
        if (auto* player = dynamic_cast<LevelPlayer*>(m_sprite_manager->Get_Scene_Player()))
            Collect(*player);
    }
}

void PowerUp::Collect(LevelPlayer& player)
{
    if (!m_active)
        return;

    Scripting::ActivateEvent evt;
    evt.Fire(*this);
    Apply_To_Player(player);
}

CollisionValidType PowerUp::Validate_Collision(Sprite* obj)
{
    // basic validation checking
    CollisionValidType basic_valid = Validate_Collision_Ghost(obj);

    // found valid collision
    if (basic_valid != COL_VTYPE_NOT_POSSIBLE) {
        return basic_valid;
    }

    switch (obj->m_type) {
    case TYPE_PLAYER: {
        return COL_VTYPE_INTERNAL;
    }
    case TYPE_BALL: {
        return COL_VTYPE_NOT_VALID;
    }
    default: {
        break;
    }
    }

    if (obj->m_massive_type == MASS_MASSIVE) {
        if (obj->m_sprite_array == ARRAY_ENEMY) {
            return COL_VTYPE_NOT_VALID;
        }

        return COL_VTYPE_BLOCKING;
    }
    if (obj->m_massive_type == MASS_HALFMASSIVE) {
        // if moving downwards and the object is on bottom
        if (m_vely >= 0.0f && Is_On_Top(obj)) {
            return COL_VTYPE_BLOCKING;
        }
    }

    return COL_VTYPE_NOT_VALID;
}

void PowerUp::Handle_out_of_Level(ObjectDirection dir)
{
    if (dir == DIR_LEFT) {
        m_pos_x = pActive_Camera->m_limit_rect.m_x;
    }
    else if (dir == DIR_RIGHT) {
        m_pos_x = pActive_Camera->m_limit_rect.m_x + pActive_Camera->m_limit_rect.m_w - m_col_pos.m_x - m_col_rect.m_w - 0.01f;
    }

    Turn_Around(dir);
}

void PowerUp::Handle_Collision_Player(ObjectCollision* collision)
{
    // invalid
    if (collision->m_direction == DIR_UNDEFINED) {
        return;
    }

    if (auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj))
        Collect(*player);
}

} // namespace TSC
