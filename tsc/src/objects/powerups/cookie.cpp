/***************************************************************************
 * cookie.cpp  -  powerup classes
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/

#include "../../level/object_factory.hpp"
#include "cookie.hpp"
#include "../../video/gl_surface.hpp"
#include "../../core/game_core.hpp"
#include "../../level/level_player.hpp"
#include "../../core/framerate.hpp"
#include "../../video/animation.hpp"
#include "../../core/sprite_manager.hpp"
#include "../../core/math/utilities.hpp"
#include "../../core/i18n.hpp"
#include "../../gui/hud.hpp"

namespace TSC {

Cookie::Cookie(SpriteManager* sprite_manager)
    : PowerUp(sprite_manager)
{
    Cookie::Init();
}

Cookie::Cookie(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : PowerUp(attributes, sprite_manager)
{
    Cookie::Init();

    // Position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);
}

Cookie::~Cookie(void)
{
    //
}

void Cookie::Init(void)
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

Cookie* Cookie::Create_Copy() const
{
    Cookie* cookie = new Cookie(m_sprite_manager);
    cookie->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    cookie->Set_Wings(Has_Wings());
    return cookie;
}

void Cookie::Apply_To_Player(LevelPlayer& player)
{
    player.Get_Item(TYPE_COOKIE);

    gp_hud->Add_Points(4000, m_pos_x + (m_image ? m_image->m_w / 2 : 0), m_pos_y);

    // Particle burst on collection
    auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
    anim->Set_Image(pVideo->Get_Surface("animation/particles/dirt.png"));
    anim->Set_Emitter_Rect(m_pos_x, m_pos_y, m_rect.m_w, m_rect.m_h);
    anim->Set_Quota(20);
    anim->Set_Pos_Z(m_pos_z - 0.0001f);
    anim->Set_Speed(0.6f, 0.6f);
    anim->Set_Scale(1.0f);
    anim->Set_Time_to_Live(5.0f);
    anim->Set_Const_Rotation_Z(7.0f, 1.0f);
    anim->Emit();
    if (m_sprite_manager)
        m_sprite_manager->Add_Animation(std::move(anim));

    // if spawned destroy
    if (m_spawned) {
        Destroy();
    }
    // hide
    else {
        Set_Active(false);
    }
}

void Cookie::Update(void)
{
    if (!m_valid_update || !Is_Visible_On_Screen()) {
        return;
    }

    m_particle_counter += pFramerate->m_speed_factor * 0.06;

    // particles
    if (m_particle_counter >= 1.0f) {
        auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
        anim->Set_Image(pVideo->Get_Surface("animation/particles/dirt.png"));
        anim->Set_Emitter_Rect(m_pos_x, m_pos_y, m_rect.m_w, m_rect.m_h);
        anim->Set_Quota(static_cast<int>(m_particle_counter));
        anim->Set_Pos_Z(m_pos_z - 0.0001f);
        anim->Set_Speed(0.2f, 0.2f);
        anim->Set_Scale(1.0f);
        anim->Set_Time_to_Live(2.5f);
        anim->Set_Const_Rotation_Z(5.0f, 1.0f);
        anim->Emit();
        if (m_sprite_manager)
            m_sprite_manager->Add_Animation(std::move(anim));

        m_particle_counter -= static_cast<int>(m_particle_counter);
    }
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_cookie = Register_Level_Object<Cookie>("item", "cookie");

const bool registered_moon = Register_Level_Object<Cookie>("item", "moon");

} // namespace
} // namespace TSC
