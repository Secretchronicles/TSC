/***************************************************************************
 * cookie.cpp  -  powerup classes
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/

#include "cookie.hpp"
#include "../../video/gl_surface.hpp"
#include "../../core/game_core.hpp"
#include "../../level/level_player.hpp"
#include "../../core/framerate.hpp"
#include "../../video/animation.hpp"
#include "../../core/math/utilities.hpp"
#include "../../core/i18n.hpp"
#include "../../gui/hud.hpp"

namespace TSC {

cCookie::cCookie(cSprite_Manager* sprite_manager)
    : cPowerUp(sprite_manager)
{
    cCookie::Init();
}

cCookie::cCookie(XmlAttributes& attributes, cSprite_Manager* sprite_manager)
    : cPowerUp(sprite_manager)
{
    cCookie::Init();

    // Position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);
}

cCookie::~cCookie(void)
{
    //
}

void cCookie::Init(void)
{
    m_type = TYPE_COOKIE;
    m_can_be_on_ground = false;
    m_pos_z = 0.052f;

    Clear_Images();
    Add_Image_Set("main", "game/items/cookie.imgset");
    Set_Image_Set("main", true);

    m_name = _("Cookie (3-UP)");
    m_particle_counter = 0.0f;
}

cCookie* cCookie::Create_Copy() const
{
    cCookie* cookie = new cCookie(m_sprite_manager);
    cookie->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    return cookie;
}

void cCookie::Activate(void)
{
    if (!m_active) {
        return;
    }

    cPowerUp::Activate();

    pLevel_Player->Get_Item(TYPE_COOKIE);

    gp_hud->Add_Points(4000, m_pos_x + (m_image ? m_image->m_w / 2 : 0), m_pos_y);

    // Particle burst on collection
    cParticle_Emitter* anim = new cParticle_Emitter(m_sprite_manager);
    anim->Set_Image(pVideo->Get_Surface("animation/particles/dirt.png"));
    anim->Set_Emitter_Rect(m_pos_x, m_pos_y, m_rect.m_w, m_rect.m_h);
    anim->Set_Quota(20);
    anim->Set_Pos_Z(m_pos_z - 0.0001f);
    anim->Set_Speed(0.6f, 0.6f);
    anim->Set_Scale(1.0f);
    anim->Set_Time_to_Live(5.0f);
    anim->Set_Const_Rotation_Z(7.0f, 1.0f);
    anim->Emit();
    pActive_Animation_Manager->Add(anim);

    // if spawned destroy
    if (m_spawned) {
        Destroy();
    }
    // hide
    else {
        Set_Active(false);
    }
}

void cCookie::Update(void)
{
    if (!m_valid_update || !Is_Visible_On_Screen()) {
        return;
    }

    m_particle_counter += pFramerate->m_speed_factor * 0.06;

    // particles
    if (m_particle_counter >= 1.0f) {
        cParticle_Emitter* anim = new cParticle_Emitter(m_sprite_manager);
        anim->Set_Image(pVideo->Get_Surface("animation/particles/dirt.png"));
        anim->Set_Emitter_Rect(m_pos_x, m_pos_y, m_rect.m_w, m_rect.m_h);
        anim->Set_Quota(static_cast<int>(m_particle_counter));
        anim->Set_Pos_Z(m_pos_z - 0.0001f);
        anim->Set_Speed(0.2f, 0.2f);
        anim->Set_Scale(1.0f);
        anim->Set_Time_to_Live(2.5f);
        anim->Set_Const_Rotation_Z(5.0f, 1.0f);
        anim->Emit();
        pActive_Animation_Manager->Add(anim);

        m_particle_counter -= static_cast<int>(m_particle_counter);
    }
}

} // namespace TSC
