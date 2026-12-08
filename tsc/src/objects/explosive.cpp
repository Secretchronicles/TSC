#include "explosive.hpp"
#include "../audio/audio.hpp"
#include "../core/collision.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/property_helper.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../enemies/enemy.hpp"
#include "../level/level_player.hpp"
#include "../level/object_factory.hpp"
#include "../user/savegame/save_level.hpp"
#include "../video/animation.hpp"
#include "box.hpp"
#include "crate.hpp"

namespace TSC {

namespace {

LevelPlayer* Active_Player_In_Scene(Sprite* sprite, const SpriteManager* manager)
{
    auto* player = dynamic_cast<LevelPlayer*>(sprite);
    if (!player || player->m_sprite_manager != manager || !player->m_active || player->m_alex_type == ALEX_DEAD)
        return nullptr;
    return player;
}

} // namespace

Explosive::Explosive(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "explosive"), m_contact_trigger(attributes.fetch<bool>("contact_trigger", false))
{
    m_type = TYPE_EXPLOSIVE;
    m_sprite_array = ARRAY_ACTIVE;
    m_massive_type = m_contact_trigger ? MASS_PASSIVE : MASS_MASSIVE;
    m_can_be_ground = !m_contact_trigger;
    m_pos_z = m_contact_trigger ? m_pos_z_front_passive_start : m_pos_z_massive_start;
    m_name = m_contact_trigger ? _("Contact mine") : _("Blast crate");
    Set_Image(pVideo->Get_Surface(m_contact_trigger ? "blocks/extra/contact_mine.png" : "blocks/extra/blast_crate.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
    if (attributes.fetch<bool>("explosive_spent", false))
        Consume();
    else if (attributes.fetch<bool>("explosive_ignited", false))
        Ignite();
}

Explosive* Explosive::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["contact_trigger"] = m_contact_trigger ? "1" : "0";
    return new Explosive(attributes, m_sprite_manager);
}

void Explosive::Ignite()
{
    if (m_active && !m_spent)
        m_ignited = true;
}

void Explosive::Consume()
{
    m_spent = true;
    m_ignited = false;
    m_massive_type = MASS_PASSIVE;
    m_can_be_ground = false;
    Set_Active(false);
}

void Explosive::Update()
{
    if (!m_active || editor_enabled || !m_sprite_manager)
        return;

    if (m_contact_trigger && !m_ignited && m_sprite_manager->Has_Living_Player_In(m_col_rect))
        Ignite();
    if (!m_ignited)
        return;

    // Mark the object spent before the blast so a chain cannot trigger it twice.
    Consume();
    pAudio->Play_Sound("ambient/thunder_1.ogg");
    auto smoke = std::make_unique<ParticleEmitter>(m_sprite_manager);
    smoke->Set_Emitter_Rect(m_col_rect);
    smoke->Set_Quota(16);
    smoke->Set_Image(pVideo->Get_Surface("animation/particles/smoke_grey_big.png"));
    smoke->Set_Time_to_Live(0.9f, 0.3f);
    smoke->Set_Speed(7.0f, 2.0f);
    smoke->Set_Pos_Z(m_pos_z_front_passive_start + 0.01f);
    smoke->Emit();
    m_sprite_manager->Add_Animation(std::move(smoke));
    Apply_Blast(*this, m_contact_trigger ? 90.0f : 150.0f);
}

void Explosive::Apply_Blast(Sprite& source, float radius, bool fatal_to_player)
{
    auto* scene = source.m_sprite_manager;
    if (!scene)
        return;

    const GLCircle bounds(source.m_rect.m_x + source.m_rect.m_w * 0.5f,
        source.m_rect.m_y + source.m_rect.m_h * 0.5f, radius);
    SpriteList objects;
    scene->Get_Colliding_Objects(objects, bounds, true, &source);

    // An earlier hit can run a script that removes or disables a later target.
    std::vector<ObjectCollision> targets;
    targets.reserve(objects.size());
    for (auto* object : objects) {
        auto& target = targets.emplace_back();
        target.m_obj = object;
        target.m_array = object->m_sprite_array;
        target.m_target_uid = object->m_uid;
        target.m_number = scene->Get_Array_Num(object);
    }

    for (auto& target : targets) {
        if (!target.Resolve_Target(scene))
            continue;

        auto* object = target.m_obj;
        if (auto* player = Active_Player_In_Scene(object, scene))
            player->DownGrade_Player(true, fatal_to_player);
        else if (auto* explosive = dynamic_cast<Explosive*>(object))
            explosive->Ignite();
        else if (auto* enemy = dynamic_cast<Enemy*>(object)) {
            if (!enemy->m_dead)
                enemy->DownGrade(true);
        }
        else if (auto* box = dynamic_cast<BaseBox*>(object))
            box->Activate();
        else if (auto* crate = dynamic_cast<Crate*>(object))
            crate->Smash();
    }
}

void Explosive::Load_From_Savegame(SaveLevelObject* saved)
{
    Restore_Saved_Position(*saved);
    if (saved->Get_Value("explosive_spent") == "1")
        Consume();
    else if (saved->Get_Value("explosive_ignited") == "1")
        Ignite();
    if (saved->Get_Value("active") == "0")
        Set_Active(false);
}

bool Explosive::Save_To_Savegame_XML_Node(xmlpp::Element* node) const
{
    const bool moved = Save_Changed_Position(node);
    if (!m_spent && !m_ignited && !moved && m_active)
        return false;
    Sprite::Save_To_Savegame_XML_Node(node);
    Add_Property(node, "explosive_spent", m_spent);
    Add_Property(node, "explosive_ignited", m_ignited);
    if (!m_active)
        Add_Property(node, "active", 0);
    return true;
}

xmlpp::Element* Explosive::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "contact_trigger", m_contact_trigger);
    if (m_spawned) {
        Add_Property(node, "explosive_spent", m_spent);
        Add_Property(node, "explosive_ignited", m_ignited);
    }
    return node;
}

namespace {
const bool registered_explosive = Register_Level_Object<Explosive>("explosive");
}

} // namespace TSC
