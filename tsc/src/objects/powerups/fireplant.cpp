/***************************************************************************
 * fireplant.cpp  -  powerup classes
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/

#include "../../level/object_factory.hpp"
#include "fireplant.hpp"
#include "../../gui/hud.hpp"
#include "../../video/gl_surface.hpp"
#include "../../core/game_core.hpp"
#include "../../level/level_player.hpp"
#include "../../core/framerate.hpp"
#include "../../video/animation.hpp"
#include "../../core/sprite_manager.hpp"
#include "../../core/math/utilities.hpp"
#include "../../core/i18n.hpp"

namespace TSC {

FirePlant::FirePlant(SpriteManager* sprite_manager)
    : PowerUp(sprite_manager)
{
    FirePlant::Init();
}

FirePlant::FirePlant(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : PowerUp(attributes, sprite_manager)
{
    FirePlant::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);
}

FirePlant::~FirePlant(void)
{
    //
}

void FirePlant::Init(void)
{
    m_type = TYPE_FIREPLANT;
    m_can_be_on_ground = false;
    m_pos_z = 0.051f;

    Clear_Images();
    Add_Image_Set("main", "game/items/berry_fire.imgset");
    Set_Image_Set("main", true);

    m_name = _("Fireberry");

    m_particle_counter = 0.0f;
}

FirePlant* FirePlant::Create_Copy() const
{
    FirePlant* fireplant = new FirePlant(m_sprite_manager);
    fireplant->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    fireplant->Set_Wings(Has_Wings());
    return fireplant;
}

void FirePlant::Apply_To_Player(LevelPlayer& player)
{
    player.Get_Item(TYPE_FIREPLANT);

    gp_hud->Add_Points(700, m_pos_x + (m_image ? m_image->m_w / 2 : 0), m_pos_y);

    // if spawned destroy
    if (m_spawned) {
        Destroy();
    }
    // hide
    else {
        Set_Active(false);
    }
}

void FirePlant::Update(void)
{
    if (!m_valid_update || !Is_Visible_On_Screen()) {
        return;
    }
    Update_Animation();

    if (!Has_Wings() && !m_ground_object) {
        Apply_Gravity(1.2f);
    }
    else {
        m_vely = 0.0f;
    }

    // particle animation
    m_particle_counter += pFramerate->m_speed_factor * 0.8f;

    if (m_particle_counter > 1.0f) {
        auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
        anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
        anim->Set_Emitter_Rect(m_col_rect.m_x, m_col_rect.m_y + 10, m_col_rect.m_w, m_col_rect.m_h * 0.5f);
        anim->Set_Quota(static_cast<int>(m_particle_counter));
        anim->Set_Pos_Z(m_pos_z + m_pos_z_delta);
        anim->Set_Direction_Range(180.0f, 180.0f);
        anim->Set_Scale(0.4f, 0.1f);
        anim->Set_Time_to_Live(0.4f);
        anim->Set_Color(Color(static_cast<uint8_t>(255), 50, 0), Color(static_cast<uint8_t>(0), 50, 0, 0));
        anim->Set_Speed(0.2f, 0.1f);
        anim->Set_Blending(BLEND_ADD);
        anim->Emit();
        if (m_sprite_manager)
            m_sprite_manager->Add_Animation(std::move(anim));

        m_particle_counter -= static_cast<int>(m_particle_counter);
    }
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_fireplant = Register_Level_Object<FirePlant>("item", "fireplant");

} // namespace
} // namespace TSC
