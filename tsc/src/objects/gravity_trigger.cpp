#include "gravity_trigger.hpp"

#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/property_helper.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/level_settings.hpp"
#include "../level/level_editor.hpp"
#include "../level/level_player.hpp"
#include "../level/object_factory.hpp"

#include <algorithm>
#include <iterator>
#include <limits>

namespace TSC {
namespace {

constexpr int all_sprites = -1;
constexpr int player_uid = 0;

const ObjectDirection directions[] = {DIR_DOWN, DIR_UP, DIR_LEFT, DIR_RIGHT};

} // namespace

GravityTrigger::GravityTrigger(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "gravity_trigger"),
      m_direction(Get_Direction_Id(attributes.fetch<std::string>("direction", "down"))),
      m_target_uid(std::max(all_sprites, attributes.fetch<int>("target_uid", player_uid))),
      m_each_player(attributes.fetch<bool>("each_player", false))
{
    if (std::find(std::begin(directions), std::end(directions), m_direction) == std::end(directions))
        m_direction = DIR_DOWN;

    m_type = TYPE_GRAVITY_TRIGGER;
    m_sprite_array = ARRAY_ACTIVE;
    m_massive_type = MASS_PASSIVE;
    m_name = _("Gravity Trigger");
    m_editor_pos_z = 0.112f;
    Set_Image(pVideo->Get_Surface("game/editor/special.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

GravityTrigger* GravityTrigger::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["direction"] = Get_Direction_Name(m_direction);
    attributes["target_uid"] = int_to_string(m_target_uid);
    attributes["each_player"] = bool_to_string(m_each_player);
    return new GravityTrigger(attributes, m_sprite_manager);
}

xmlpp::Element* GravityTrigger::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "direction", Get_Direction_Name(m_direction));
    Add_Property(node, "target_uid", m_target_uid);
    if (m_each_player)
        Add_Property(node, "each_player", true);
    return node;
}

void GravityTrigger::Update()
{
    if (Game_Mode != MODE_LEVEL || editor_enabled)
        return;

    if (m_each_player) {
        Update_Touching_Players();
        return;
    }

    const bool player_inside = m_active && pLevel_Player && pLevel_Player->m_active &&
        pLevel_Player->m_alex_type != ALEX_DEAD && pLevel_Player->m_sprite_manager == m_sprite_manager &&
        m_col_rect.Intersects(pLevel_Player->m_col_rect);
    const bool entered = player_inside && !m_player_inside;
    m_player_inside = player_inside;
    if (!entered)
        return;

    if (m_target_uid == player_uid || m_target_uid == all_sprites)
        pLevel_Player->Set_Gravity_Direction(m_direction);

    if (m_target_uid == all_sprites) {
        for (auto* object : m_sprite_manager->objects) {
            if (auto* target = dynamic_cast<MovingSprite*>(object); target && !target->m_auto_destroy)
                target->Set_Gravity_Direction(m_direction);
        }
    }
    else if (m_target_uid > player_uid) {
        if (auto* target = dynamic_cast<MovingSprite*>(m_sprite_manager->Get_by_UID(m_target_uid)))
            target->Set_Gravity_Direction(m_direction);
    }
}

void GravityTrigger::Update_Touching_Players()
{
    SpriteList contacts;
    if (m_active)
        m_sprite_manager->Get_Colliding_Objects(contacts, m_col_rect, true, this);

    decltype(m_touching_players) touching;
    for (auto* object : contacts) {
        auto* player = dynamic_cast<LevelPlayer*>(object);
        if (!player || player->m_sprite_manager != m_sprite_manager || !player->m_active ||
            player->m_alex_type == ALEX_DEAD)
            continue;
        const std::pair<int, const LevelPlayer*> identity(player->m_uid, player);
        if (std::find(m_touching_players.begin(), m_touching_players.end(), identity) == m_touching_players.end())
            player->Set_Gravity_Direction(m_direction);
        touching.push_back(identity);
    }
    m_touching_players.swap(touching);
}

void GravityTrigger::Draw(SurfaceRequest* request)
{
    if (editor_enabled)
        Sprite::Draw(request);
}

void GravityTrigger::Editor_Activate()
{
    auto& windows = CEGUI::WindowManager::getSingleton();
    auto* direction = static_cast<CEGUI::Combobox*>(windows.createWindow("TSCLook256/Combobox", "gravity_trigger_direction"));
    direction->setReadOnly(true);
    for (auto value : directions) {
        auto* item = new CEGUI::ListboxTextItem(UTF8_(Get_Direction_Name(value).c_str()), value);
        direction->addItem(item);
        if (value == m_direction) {
            direction->setItemSelectState(item, true);
            direction->setText(item->getText());
        }
    }
    direction->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, [this, direction](const CEGUI::EventArgs&) {
        if (const auto* item = direction->getSelectedItem())
            m_direction = static_cast<ObjectDirection>(item->getID());
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Gravity direction"), UTF8_("Direction gravity pulls when the trigger activates."), direction);

    auto* target = static_cast<CEGUI::Spinner*>(windows.createWindow("TSCLook256/Spinner", "gravity_trigger_target"));
    target->setTextInputMode(CEGUI::Spinner::Integer);
    target->setMinimumValue(all_sprites);
    target->setMaximumValue(std::numeric_limits<int>::max());
    target->setCurrentValue(m_target_uid);
    target->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this, target](const CEGUI::EventArgs&) {
        m_target_uid = static_cast<int>(target->getCurrentValue());
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Target UID"), UTF8_("Use 0 for Alex, -1 for Alex and all moving objects, or an object UID."), target);

    auto* each_player = static_cast<CEGUI::ToggleButton*>(windows.createWindow("TSCLook256/Checkbox", "gravity_trigger_each_player"));
    each_player->setSelected(m_each_player);
    target->setEnabled(!m_each_player);
    each_player->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this, each_player, target](const CEGUI::EventArgs&) {
        m_each_player = each_player->isSelected();
        m_player_inside = false;
        m_touching_players.clear();
        target->setEnabled(!m_each_player);
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Each entering player"), UTF8_("Apply gravity separately to each player who enters the area."), each_player);
    Editor_Init();
}

namespace {

const bool registered_gravity_trigger = Register_Level_Object<GravityTrigger>("gravity_trigger");

} // namespace
} // namespace TSC
