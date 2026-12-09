#include "../level/object_factory.hpp"
#include "water.hpp"

#include "movingsprite.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/level_settings.hpp"
#include "../level/level_editor.hpp"
#include "../level/level_player.hpp"
#include "../video/gl_surface.hpp"

#include <CEGUI/widgets/Spinner.h>
#include <algorithm>
#include <cmath>

namespace TSC {

namespace {
float Read_Range(XmlAttributes& attributes, const char* property, float fallback, float low, float high)
{
    const float value = attributes.fetch<float>(property, fallback);
    return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}
}

Water::Water(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "water"),
      m_width(Read_Range(attributes, "width", 192.0f, 16.0f, 8192.0f)),
      m_height(Read_Range(attributes, "height", 128.0f, 16.0f, 8192.0f)),
      m_current_x(Read_Range(attributes, "current_x", 0.0f, -8.0f, 8.0f)),
      m_current_y(Read_Range(attributes, "current_y", 0.0f, -8.0f, 8.0f))
{
    m_type = TYPE_WATER;
    m_sprite_array = ARRAY_PASSIVE;
    m_pos_z = m_pos_z_front_passive_start;
    m_name = _("Water");
    Set_Image(pVideo->Get_Surface("game/water/volume.png"), true);
    Set_Scale_Affects_Rect(true);
    Set_Size(m_width, m_height);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
    Set_Color(255, 255, 255, 125);
}

void Water::Set_Size(float width, float height)
{
    m_width = width;
    m_height = height;
    if (m_image) {
        Set_Scale_X(m_width / m_image->m_w, true);
        Set_Scale_Y(m_height / m_image->m_h, true);
    }
}

Water* Water::Create_Copy() const
{
    XmlAttributes attrs;
    attrs["posx"] = float_to_string(m_start_pos_x);
    attrs["posy"] = float_to_string(m_start_pos_y);
    attrs["width"] = float_to_string(m_width);
    attrs["height"] = float_to_string(m_height);
    attrs["current_x"] = float_to_string(m_current_x);
    attrs["current_y"] = float_to_string(m_current_y);
    return new Water(attrs, m_sprite_manager);
}

xmlpp::Element* Water::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "width", m_width);
    Add_Property(node, "height", m_height);
    Add_Property(node, "current_x", m_current_x);
    Add_Property(node, "current_y", m_current_y);
    return node;
}

void Water::Update()
{
    if (!m_active || !Can_Update_In_Range())
        return;

    SpriteList targets;
    m_sprite_manager->Get_Colliding_Objects(targets, m_col_rect, false, this);
    for (auto* object : targets) {
        auto* moving = dynamic_cast<MovingSprite*>(object);
        if (moving && moving->m_active && !dynamic_cast<const LevelPlayer*>(moving) &&
            moving->m_gravity_max > 0.0f && moving->m_vely > 3.2f)
            moving->m_vely = 3.2f;
    }
}

void Water::Editor_Activate()
{
    auto& manager = CEGUI::WindowManager::getSingleton();
    const auto add = [&](const char* id, const CEGUI::String& label, float& value, float low, float high, float step) {
        auto* field = static_cast<CEGUI::Spinner*>(manager.createWindow("TSCLook256/Spinner", id));
        field->setTextInputMode(CEGUI::Spinner::FloatingPoint);
        field->setMinimumValue(low);
        field->setMaximumValue(high);
        field->setStepSize(step);
        field->setCurrentValue(value);
        field->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this, field, &value](const CEGUI::EventArgs&) {
            value = static_cast<float>(field->getCurrentValue());
            Set_Size(m_width, m_height);
            return true;
        });
        pLevel_Editor->Add_Config_Widget(label, "", field);
    };
    add("water_width", UTF8_("Width"), m_width, 16.0f, 8192.0f, 16.0f);
    add("water_height", UTF8_("Height"), m_height, 16.0f, 8192.0f, 16.0f);
    add("water_current_x", UTF8_("Horizontal current"), m_current_x, -8.0f, 8.0f, 0.25f);
    add("water_current_y", UTF8_("Vertical current"), m_current_y, -8.0f, 8.0f, 0.25f);
    Editor_Init();
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_water = Register_Level_Object<Water>("water");

} // namespace
} // namespace TSC
