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

cPowerUp::cPowerUp(cSprite_Manager* sprite_manager)
    : cMovingSprite(sprite_manager, "item")
{
    m_sprite_array = ARRAY_ACTIVE;
    m_massive_type = MASS_PASSIVE;
    m_type = TYPE_POWERUP;
    m_pos_z = 0.05f;
    m_gravity_max = 25.0f;

    m_counter = 0;
}

cPowerUp::~cPowerUp(void)
{
    //
}

void cPowerUp::Load_From_Savegame(cSave_Level_Object* save_object)
{
    cMovingSprite::Load_From_Savegame(save_object);
}

void cPowerUp::Draw(cSurface_Request* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // don't draw in editor mode if spawned
    if (m_spawned && editor_level_enabled) {
        return;
    }

    cMovingSprite::Draw(request);
}

bool cPowerUp::Is_Update_Valid(void)
{
    // if not visible
    if (!m_active) {
        return false;
    }

    return true;
}

void cPowerUp::Activate(void)
{
    if (!m_active)
        return;

    Scripting::cActivate_Event evt;
    evt.Fire(pActive_Level->m_mruby, this);
}

Col_Valid_Type cPowerUp::Validate_Collision(cSprite* obj)
{
    // basic validation checking
    Col_Valid_Type basic_valid = Validate_Collision_Ghost(obj);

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

void cPowerUp::Handle_out_of_Level(ObjectDirection dir)
{
    if (dir == DIR_LEFT) {
        m_pos_x = pActive_Camera->m_limit_rect.m_x;
    }
    else if (dir == DIR_RIGHT) {
        m_pos_x = pActive_Camera->m_limit_rect.m_x + pActive_Camera->m_limit_rect.m_w - m_col_pos.m_x - m_col_rect.m_w - 0.01f;
    }

    Turn_Around(dir);
}

void cPowerUp::Handle_Collision_Player(cObjectCollision* collision)
{
    // invalid
    if (collision->m_direction == DIR_UNDEFINED) {
        return;
    }

    Activate();
}

} // namespace TSC
