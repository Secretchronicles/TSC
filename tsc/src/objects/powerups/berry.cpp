/***************************************************************************
 * berry.cpp  -  powerup classes
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/

#include "../../level/object_factory.hpp"
#include "berry.hpp"
#include "../../gui/hud.hpp"
#include "../../core/game_core.hpp"
#include "../../level/level_player.hpp"
#include "../../core/framerate.hpp"
#include "../../video/animation.hpp"
#include "../../core/sprite_manager.hpp"
#include "../../video/renderer.hpp"

#include <cmath>
#include "../../core/math/utilities.hpp"
#include "../../core/i18n.hpp"
#include "../../user/savegame/save_level.hpp"

namespace TSC {

class BerryVariant {
public:
    BerryVariant(SpriteType type, const char* appearance, const char* name, int points)
        : type(type), appearance(appearance), name(name), points(points) {}
    virtual ~BerryVariant() = default;
    virtual void Animate(Berry&) const {}

    const SpriteType type;
    const char* appearance;
    const char* name;
    int points;
};

namespace {
void Sparkles(Berry& berry, float duration, Color color, Color variation,
              float speed, float speed_variation, BlendingMode blend)
{
    berry.m_counter += pFramerate->m_speed_factor * 0.8f;
    if (berry.m_counter <= 1.0f)
        return;

    auto effect = std::make_unique<ParticleEmitter>(berry.m_sprite_manager);
    effect->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
    effect->Set_Emitter_Rect(berry.m_col_rect.m_x, berry.m_col_rect.m_y,
        berry.m_col_rect.m_w, berry.m_col_rect.m_h);
    effect->Set_Quota(static_cast<int>(berry.m_counter));
    effect->Set_Pos_Z(berry.m_pos_z - berry.m_pos_z_delta);
    effect->Set_Direction_Range(180, 180);
    effect->Set_Scale(0.4f, 0.1f);
    effect->Set_Time_to_Live(duration);
    effect->Set_Color(color, variation);
    effect->Set_Speed(speed, speed_variation);
    effect->Set_Blending(blend);
    effect->Emit();
    if (berry.m_sprite_manager)
        berry.m_sprite_manager->Add_Animation(std::move(effect));
    berry.m_counter -= static_cast<int>(berry.m_counter);
}

class LifeBerryVariant final : public BerryVariant {
public:
    LifeBerryVariant() : BerryVariant(TYPE_BERRY_LIFE, "game/items/berry_life.imgset", N_("Life berry"), 1000) {}
    void Animate(Berry& berry) const override
    {
        Sparkles(berry, 0.4f, Color(static_cast<uint8_t>(0), 100, 0),
            Color(static_cast<uint8_t>(30), 150, 30, 0), 0.5f, 0.5f, BLEND_ADD);
    }
};

class IceBerryVariant final : public BerryVariant {
public:
    IceBerryVariant() : BerryVariant(TYPE_BERRY_ICE, "game/items/berry_ice.imgset", N_("Ice berry"), 700) {}
    void Animate(Berry& berry) const override
    {
        Sparkles(berry, 0.6f, Color(static_cast<uint8_t>(180), 180, 255, 128),
            Color(static_cast<uint8_t>(50), 50, 0, 0), 0.2f, 0.1f, BLEND_NONE);
        float glow = berry.m_combine_color[2];
        const float delta = pFramerate->m_speed_factor * 0.02f;
        if (berry.m_glim_mod) {
            glow += delta;
            if (glow > 0.5f) {
                glow = 1.0f;
                berry.m_glim_mod = false;
            }
        }
        else {
            glow -= delta;
            if (glow < 0.0f) {
                glow = 0.0f;
                berry.m_glim_mod = true;
            }
        }
        berry.Set_Color_Combine(glow * 0.1f, glow * 0.1f, glow, GL_ADD);
    }
};

class PoisonBerryVariant final : public BerryVariant {
public:
    PoisonBerryVariant() : BerryVariant(TYPE_BERRY_POISON, "game/items/berry_poison.imgset", N_("Poisonous berry"), 0) {}
    void Animate(Berry& berry) const override
    {
        if (!berry.m_ground_object)
            return;
        // Slime stays in place for over a second, so a sparse trail is
        // visible without allocating a new emitter on most frames.
        berry.m_counter += pFramerate->m_speed_factor * 0.2f;
        if (berry.m_counter <= 1.0f)
            return;
        auto effect = std::make_unique<ParticleEmitter>(berry.m_sprite_manager);
        effect->Set_Emitter_Rect(berry.m_col_rect.m_x + berry.m_col_rect.m_w * 0.3f,
            berry.m_col_rect.m_y + berry.m_col_rect.m_h * 0.91f, berry.m_col_rect.m_w * 0.4f, 0);
        effect->Set_Quota(static_cast<int>(berry.m_counter));
        effect->Set_Pos_Z(berry.m_pos_z - berry.m_pos_z_delta);
        effect->Set_Time_to_Live(1.4f, 0.4f);
        effect->Set_Scale(0.7f, 0.2f);
        effect->Set_Color(Color(static_cast<uint8_t>(120), 190, 0),
            Color(static_cast<uint8_t>(40), 60, 10, 0));
        effect->Set_Blending(BLEND_ADD);
        effect->Set_Speed(0.0f, 0.0f);
        effect->Set_Image(pVideo->Get_Surface("animation/particles/slime_1.png"));
        effect->Emit();
        if (berry.m_sprite_manager)
            berry.m_sprite_manager->Add_Animation(std::move(effect));
        berry.m_counter -= static_cast<int>(berry.m_counter);
    }
};

const BerryVariant* Find_Berry_Variant(int type)
{
    static const BerryVariant growth(TYPE_BERRY_GROWTH, "game/items/berry_big.imgset", N_("Berry"), 500);
    static const BerryVariant ghost(TYPE_BERRY_GHOST, "game/items/berry_ghost.imgset", N_("Ghost berry"), 800);
    static const LifeBerryVariant life;
    static const IceBerryVariant ice;
    static const PoisonBerryVariant poison;
    switch (type) {
    case TYPE_BERRY_GROWTH: return &growth;
    case TYPE_BERRY_LIFE: return &life;
    case TYPE_BERRY_POISON: return &poison;
    case TYPE_BERRY_ICE: return &ice;
    case TYPE_BERRY_GHOST: return &ghost;
    default: return nullptr;
    }
}
} // namespace

Berry::Berry(SpriteManager* sprite_manager)
    : PowerUp(sprite_manager)
{
    Berry::Init();
}

Berry::Berry(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : PowerUp(attributes, sprite_manager)
{
    Berry::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);
    // Prefer the current spelling, with mushroom_type retained for older levels.
    const char* property = attributes.exists("berry_type") ? "berry_type" : "mushroom_type";
    if (attributes.exists(property)) {
        const auto value = SaveLevelObject::Read_Int(attributes, property);
        const auto* variant = value ? Find_Berry_Variant(*value) : nullptr;
        if (variant)
            Set_Type(variant->type);
        else
            cerr << "Warning: Unknown berry type: " << attributes[property] << endl;
    }
}


Berry::~Berry(void)
{
    //
}

void Berry::Init(void)
{
    m_velx = 3.0f;
    m_direction = DIR_RIGHT;
    m_camera_range = 5000;

    Set_Type(TYPE_BERRY_GROWTH);

    m_glim_mod = true;
}

Berry* Berry::Create_Copy() const
{
    auto* berry = new Berry(m_sprite_manager);
    berry->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    berry->Set_Wings(Has_Wings());
    berry->Set_Type(Variant_Type());
    return berry;
}

std::string Berry::Get_XML_Type_Name()
{
    return "berry";
}

xmlpp::Element* Berry::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = PowerUp::Save_To_XML_Node(p_element);

    Add_Property(p_node, "berry_type", Variant_Type());

    return p_node;
}

SpriteType Berry::Variant_Type() const
{
    return m_variant->type;
}

void Berry::Set_Type(SpriteType new_type)
{
    // already set
    if (m_variant && Variant_Type() == new_type) {
        m_type = new_type;
        return;
    }

    const auto* variant = Find_Berry_Variant(new_type);
    if (!variant) {
        cerr << "Warning: Unknown berry type: " << new_type << endl;
        return;
    }

    Set_Color_Combine(0, 0, 0, 0);
    Clear_Images();
    Add_Image_Set("main", variant->appearance);
    m_name = _(variant->name);
    m_variant = variant;
    m_type = new_type;
    Set_Image_Set("main", true);
}

void Berry::Apply_To_Player(LevelPlayer& player)
{
    player.Get_Item(Variant_Type());

    if (m_variant->points)
        gp_hud->Add_Points(m_variant->points, m_pos_x + (m_rect.m_w * 0.5f), m_pos_y + 3);

    // if spawned destroy
    if (m_spawned) {
        Destroy();
    }
    // hide
    else {
        Set_Active(false);
    }
}

void Berry::Update(void)
{
    if (!Can_Update_In_Range()) {
        return;
    }
    Update_Animation();

    if (!Has_Wings() && !m_ground_object) {
        Apply_Gravity(1.5f);
    }
    else {
        m_vely = 0.0f;
    }

    m_variant->Animate(*this);
}

void Berry::Col_Move(float move_x, float move_y, bool real, bool force, bool check_on_ground)
{
    const float previous_x = m_pos_x;
    const bool was_grounded = m_ground_object != nullptr;
    PowerUp::Col_Move(move_x, move_y, real, force, check_on_ground);

    const float radius = m_col_rect.m_w * 0.5f;
    if (was_grounded && m_ground_object && radius > 0.0f) {
        const float turn = (m_pos_x - previous_x) / (radius * deg_to_rad);
        m_roll_angle = std::fmod(m_roll_angle + turn, 360.0f);
    }
}

void Berry::Draw(SurfaceRequest* request)
{
    if (!m_valid_draw || (m_spawned && editor_level_enabled))
        return;

    if (editor_enabled || m_roll_angle == 0.0f) {
        PowerUp::Draw(request);
        return;
    }

    auto* surface = request ? request : new SurfaceRequest();
    PowerUp::Draw(surface);
    surface->m_rot_z += m_roll_angle;
    if (!request)
        pRenderer->Add(surface);
}

void Berry::Handle_Collision_Massive(ObjectCollision* collision)
{
    Turn_Around(collision->m_direction);
}

void Berry::Handle_Collision_Box(ObjectDirection cdirection, GLRect* r2, LevelPlayer*)
{
    if (cdirection == DIR_DOWN) {
        m_vely = -30.0f;

        // left
        if (m_pos_x > r2->m_x && m_velx < 0.0f) {
            Turn_Around(DIR_LEFT);
        }
        // right
        else if (m_pos_x < r2->m_x && m_velx > 0.0f) {
            Turn_Around(DIR_RIGHT);
        }
    }
    else if (cdirection == DIR_LEFT || cdirection == DIR_RIGHT) {
        m_vely = -13.0f;
        Turn_Around(cdirection);
    }
    // unsupported collision direction
    else {
        return;
    }

    Reset_On_Ground();
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_berry = Register_Level_Object<Berry>("item", "berry");

const bool registered_mushroom = Register_Level_Object<Berry>("item", "mushroom");

} // namespace
} // namespace TSC
