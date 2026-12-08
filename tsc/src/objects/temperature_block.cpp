#include "../level/object_factory.hpp"
#include "temperature_block.hpp"

#include "../core/collision.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/level_player.hpp"
#include "../user/savegame/save_level.hpp"

namespace TSC {

TemperatureBlock::TemperatureBlock(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "temperature_block"), m_hot(attributes.fetch<std::string>("kind", "ice") == "hot")
{
    m_type = TYPE_TEMPERATURE_BLOCK;
    m_sprite_array = ARRAY_ACTIVE;
    m_massive_type = MASS_MASSIVE;
    m_can_be_ground = true;
    m_pos_z = m_pos_z_massive_start;
    m_name = m_hot ? _("Hot block") : _("Meltable ice block");
    Set_Image(pVideo->Get_Surface(m_hot ? "blocks/metal/red.png" : "blocks/ice/1.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

TemperatureBlock* TemperatureBlock::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["kind"] = m_hot ? "hot" : "ice";
    return new TemperatureBlock(attributes, m_sprite_manager);
}

xmlpp::Element* TemperatureBlock::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "kind", std::string(m_hot ? "hot" : "ice"));
    return node;
}

bool TemperatureBlock::Save_To_Savegame_XML_Node(xmlpp::Element* node) const
{
    const bool moved = Save_Changed_Position(node);
    if (!m_changed && !moved && m_active)
        return false;
    Sprite::Save_To_Savegame_XML_Node(node);
    if (m_changed)
        Add_Property(node, "temperature_changed", true);
    if (!m_active)
        Add_Property(node, "active", 0);
    return true;
}

void TemperatureBlock::Load_From_Savegame(SaveLevelObject* saved)
{
    Restore_Saved_Position(*saved);
    if (saved->Get_Value("temperature_changed") == "1")
        Change_State();
    if (saved->Get_Value("active") == "0")
        Set_Active(false);
}

bool TemperatureBlock::React_To_Projectile(bool fire)
{
    if (m_changed || !m_active || fire == m_hot)
        return false;
    Change_State();
    return true;
}

void TemperatureBlock::Change_State()
{
    m_changed = true;
    if (m_hot) {
        Set_Image(pVideo->Get_Surface("blocks/ice/1.png"));
    }
    else {
        m_massive_type = MASS_PASSIVE;
        m_can_be_ground = false;
        Set_Active(false);
    }
}

void TemperatureBlock::Handle_Collision_Player(ObjectCollision* collision)
{
    if (auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
        player && m_hot && !m_changed && m_active && collision->m_direction != DIR_UNDEFINED)
        player->DownGrade_Player();
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_temperature_block = Register_Level_Object<TemperatureBlock>("temperature_block");

} // namespace
} // namespace TSC
