#include "light_source.hpp"

#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/property_helper.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/level_settings.hpp"
#include "../level/level_editor.hpp"
#include "../level/object_factory.hpp"
#include "../user/savegame/save_level.hpp"
#include "../video/renderer.hpp"

#include <charconv>

namespace TSC {

LightSource::LightSource(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "light_source"),
      m_radius(attributes.fetch<float>("radius", 160.0f)),
      m_strength(attributes.fetch<float>("strength", 1.0f)),
      m_starts_on(attributes.fetch<bool>("starts_on", true)),
      m_target_uid(std::max(-1, attributes.fetch<int>("target_uid", -1)))
{
    m_radius = std::isfinite(m_radius) ? std::clamp(m_radius, 1.0f, 4096.0f) : 160.0f;
    m_strength = std::isfinite(m_strength) ? std::clamp(m_strength, 0.0f, 1.0f) : 1.0f;
    m_type = TYPE_LIGHT_SOURCE;
    m_name = _("Light source");
    m_sprite_array = ARRAY_PASSIVE;
    m_pos_z = m_pos_z_front_passive_start;
    Set_Image(pVideo->Get_Surface("animation/particles/light.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
    Set_Active(attributes.fetch<bool>("light_on", m_starts_on));
}

LightSource* LightSource::Create_Copy() const
{
    XmlAttributes properties;
    properties["posx"] = float_to_string(m_start_pos_x);
    properties["posy"] = float_to_string(m_start_pos_y);
    properties["radius"] = float_to_string(m_radius);
    properties["strength"] = float_to_string(m_strength);
    properties["starts_on"] = bool_to_string(m_starts_on);
    properties["target_uid"] = int_to_string(m_target_uid);
    return new LightSource(properties, m_sprite_manager);
}

LevelLight LightSource::Get_Light() const
{
    if (!m_active || m_auto_destroy)
        return {};

    const Sprite* anchor = this;
    if (m_target_uid >= 0) {
        anchor = m_sprite_manager->Get_by_UID(m_target_uid);
        // Keep the light attached only while its target exists and is active.
        if (!anchor || anchor == this || !anchor->m_active || anchor->m_auto_destroy)
            return {};
    }
    const auto& bounds = anchor->m_rect;
    return {bounds.m_x + bounds.m_w * 0.5f, bounds.m_y + bounds.m_h * 0.5f, m_radius, m_strength};
}

void LightSource::Draw(SurfaceRequest* request)
{
    if (editor_enabled)
        Sprite::Draw(request);
}

void LightSource::Editor_Activate()
{
    auto& widgets = CEGUI::WindowManager::getSingleton();
    const auto add_value = [&](const char* id, const CEGUI::String& name, float& value,
                               float low, float high, float step) {
        auto* field = static_cast<CEGUI::Spinner*>(widgets.createWindow("TSCLook256/Spinner", id));
        field->setTextInputMode(CEGUI::Spinner::FloatingPoint);
        field->setMinimumValue(low);
        field->setMaximumValue(high);
        field->setStepSize(step);
        field->setCurrentValue(value);
        field->subscribeEvent(CEGUI::Spinner::EventValueChanged, [field, &value](const CEGUI::EventArgs&) {
            value = static_cast<float>(field->getCurrentValue());
            return true;
        });
        pLevel_Editor->Add_Config_Widget(name, "", field);
    };
    add_value("light_source_radius", UTF8_("Light radius"), m_radius, 1.0f, 4096.0f, 8.0f);
    add_value("light_source_strength", UTF8_("Light strength"), m_strength, 0.0f, 1.0f, 0.05f);

    auto* starts_on = static_cast<CEGUI::ToggleButton*>(widgets.createWindow("TSCLook256/Checkbox", "light_source_starts_on"));
    starts_on->setSelected(m_starts_on);
    starts_on->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this, starts_on](const CEGUI::EventArgs&) {
        m_starts_on = starts_on->isSelected();
        Set_Active(m_starts_on);
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Starts on"), UTF8_("Whether the light is on when the level starts."), starts_on);

    auto* target = static_cast<CEGUI::Editbox*>(widgets.createWindow("TSCLook256/Editbox", "light_source_target_uid"));
    if (m_target_uid >= 0)
        target->setText(int_to_string(m_target_uid));
    target->subscribeEvent(CEGUI::Editbox::EventTextChanged, [this, target](const CEGUI::EventArgs&) {
        const std::string text = target->getText().c_str();
        if (text.empty()) {
            m_target_uid = -1;
        }
        else {
            int value;
            const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
            if (result.ec == std::errc{} && result.ptr == text.data() + text.size() && value >= 0)
                m_target_uid = value;
        }
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Target UID"),
        UTF8_("Follow this level object's UID. Leave empty for a stationary light."), target);
    Editor_Init();
}

void LightSource::Load_From_Savegame(SaveLevelObject* saved)
{
    if (saved->exists("new_posx") || saved->exists("new_posy")) {
        const float x = saved->m_properties.fetch<float>("new_posx", m_pos_x);
        const float y = saved->m_properties.fetch<float>("new_posy", m_pos_y);
        Set_Pos(std::isfinite(x) ? x : m_pos_x, std::isfinite(y) ? y : m_pos_y);
    }
    if (saved->exists("light_on"))
        Set_Active(saved->Get_Value("light_on") == "1");
}

bool LightSource::Save_To_Savegame_XML_Node(xmlpp::Element* node) const
{
    const bool moved = m_pos_x != m_start_pos_x || m_pos_y != m_start_pos_y;
    if (!moved && m_active == m_starts_on)
        return false;
    Sprite::Save_To_Savegame_XML_Node(node);
    if (moved) {
        Add_Property(node, "new_posx", m_pos_x);
        Add_Property(node, "new_posy", m_pos_y);
    }
    Add_Property(node, "light_on", m_active);
    return true;
}

xmlpp::Element* LightSource::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "radius", m_radius);
    Add_Property(node, "strength", m_strength);
    Add_Property(node, "starts_on", m_starts_on);
    if (m_target_uid >= 0)
        Add_Property(node, "target_uid", m_target_uid);
    if (m_spawned)
        Add_Property(node, "light_on", m_active);
    return node;
}

namespace {
const bool registered_light_source = Register_Level_Object<LightSource>("light_source");
}

} // namespace TSC
