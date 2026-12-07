#include "../level/object_factory.hpp"
#include "quicksand.hpp"

#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../enemies/enemy.hpp"
#include "../level/level_settings.hpp"
#include "../level/level_editor.hpp"

#include <CEGUI/widgets/Spinner.h>
#include "powerups/powerup.hpp"

#include <algorithm>
#include <cmath>

namespace TSC {

Quicksand::Quicksand(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "quicksand"),
      m_sink_speed(attributes.fetch<float>("sink_speed", 2.0f)),
      m_deadly(attributes.fetch<bool>("deadly", true))
{
    m_sink_speed = std::isfinite(m_sink_speed) ? std::clamp(m_sink_speed, 0.5f, 10.0f) : 2.0f;
    m_type = TYPE_QUICKSAND;
    m_sprite_array = ARRAY_PASSIVE;
    m_massive_type = MASS_FRONT_PASSIVE;
    m_pos_z = m_pos_z_front_passive_start;
    m_name = m_deadly ? _("Deadly quicksand") : _("Quicksand passage");
    Set_Image(pVideo->Get_Surface("blocks/sand/quicksand.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

Quicksand* Quicksand::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["deadly"] = bool_to_string(m_deadly);
    attributes["sink_speed"] = float_to_string(m_sink_speed);
    return new Quicksand(attributes, m_sprite_manager);
}

xmlpp::Element* Quicksand::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "deadly", m_deadly);
    Add_Property(node, "sink_speed", m_sink_speed);
    return node;
}

void Quicksand::Editor_Activate()
{
    auto& manager = CEGUI::WindowManager::getSingleton();
    auto* speed = static_cast<CEGUI::Spinner*>(manager.createWindow("TSCLook256/Spinner", "quicksand_sink_speed"));
    speed->setTextInputMode(CEGUI::Spinner::FloatingPoint);
    speed->setMinimumValue(0.5);
    speed->setMaximumValue(10.0);
    speed->setStepSize(0.5);
    speed->setCurrentValue(m_sink_speed);
    speed->subscribeEvent(CEGUI::Spinner::EventValueChanged,
        CEGUI::Event::Subscriber(&Quicksand::Editor_Sink_Speed_Changed, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Sink speed"), UTF8_("How quickly objects descend through quicksand."), speed);
}

bool Quicksand::Editor_Sink_Speed_Changed(const CEGUI::EventArgs& event)
{
    const auto& window_event = static_cast<const CEGUI::WindowEventArgs&>(event);
    m_sink_speed = static_cast<float>(static_cast<const CEGUI::Spinner*>(window_event.window)->getCurrentValue());
    return true;
}

void Quicksand::Update()
{
    if (!m_active || !Can_Update_In_Range())
        return;

    m_ripple_phase = std::fmod(m_ripple_phase + pFramerate->m_speed_factor * m_sink_speed * 0.025f, 2.0f * static_cast<float>(M_PI));
    const auto shade = static_cast<uint8_t>(231 + 24 * std::sin(m_ripple_phase));
    Set_Color(shade, shade, shade, static_cast<uint8_t>(224));

    cSprite_List targets;
    m_sprite_manager->Get_Colliding_Objects(targets, m_col_rect, false, this);
    for (auto* target : targets) {
        if (!target->m_active)
            continue;
        if (auto* enemy = dynamic_cast<Enemy*>(target)) {
            if (m_deadly && !enemy->m_dead)
                enemy->DownGrade(true);
        }
        else if (auto* powerup = dynamic_cast<PowerUp*>(target)) {
            if (!powerup->m_ground_object && powerup->m_vely > m_sink_speed)
                powerup->m_vely = m_sink_speed;
        }
    }
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_quicksand = Register_Level_Object<Quicksand>("quicksand");

} // namespace
} // namespace TSC
