/***************************************************************************
 * powerup.cpp  -  powerup classes
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/

#include "powerup.hpp"
#include "../../core/game_core.hpp"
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

void PowerUp::Activate(void)
{
    if (!m_active)
        return;

    Scripting::ActivateEvent evt;
    evt.Fire(pActive_Level->m_mruby, this);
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

    Activate();
}

} // namespace TSC
