#include "camera_path_trigger.hpp"

#include "../core/camera.hpp"
#include "../core/game_core.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level_settings.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/level_editor.hpp"
#include "../level/level_player.hpp"
#include "../level/object_factory.hpp"

#include <algorithm>
#include <cmath>

namespace TSC {

CameraPathTrigger::CameraPathTrigger(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "camera_path_trigger"),
      m_path(attributes.fetch<std::string>("path", "")),
      m_speed(attributes.fetch<float>("speed", 6.0f))
{
    if (!std::isfinite(m_speed))
        m_speed = 6.0f;
    m_speed = std::clamp(m_speed, 0.1f, 60.0f);

    m_type = TYPE_CAMERA_PATH_TRIGGER;
    m_sprite_array = ARRAY_ACTIVE;
    m_massive_type = MASS_PASSIVE;
    m_name = _("Camera Path Trigger");
    m_editor_pos_z = 0.112f;
    Set_Image(pVideo->Get_Surface("game/editor/special.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

CameraPathTrigger* CameraPathTrigger::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["path"] = m_path;
    attributes["speed"] = float_to_string(m_speed);
    return new CameraPathTrigger(attributes, m_sprite_manager);
}

xmlpp::Element* CameraPathTrigger::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "path", m_path);
    Add_Property(node, "speed", m_speed);
    return node;
}

void CameraPathTrigger::Update()
{
    if (Game_Mode != MODE_LEVEL || editor_enabled || m_played || m_path.empty())
        return;
    if (pActive_Camera && pLevel_Player && pLevel_Player->m_active &&
        pLevel_Player->m_alex_type != ALEX_DEAD && m_col_rect.Intersects(pLevel_Player->m_col_rect))
        m_played = pActive_Camera->Play_Path(m_path, m_speed);
}

void CameraPathTrigger::Draw(SurfaceRequest* request)
{
    if (editor_enabled)
        Sprite::Draw(request);
}

void CameraPathTrigger::Editor_Activate()
{
    auto& windows = CEGUI::WindowManager::getSingleton();
    auto* path = windows.createWindow("TSCLook256/Editbox", "camera_trigger_path");
    path->setText(reinterpret_cast<const CEGUI::utf8*>(m_path.c_str()));
    path->subscribeEvent(CEGUI::Editbox::EventTextChanged,
        [this, path](const CEGUI::EventArgs&) {
            m_path = path->getText().c_str();
            return true;
        });
    pLevel_Editor->Add_Config_Widget(UTF8_("Camera path"), UTF8_("Identifier of the path the camera follows when Alex enters the trigger."), path);

    auto* speed = static_cast<CEGUI::Spinner*>(windows.createWindow("TSCLook256/Spinner", "camera_trigger_speed"));
    speed->setTextInputMode(CEGUI::Spinner::FloatingPoint);
    speed->setMinimumValue(0.1f);
    speed->setMaximumValue(60.0f);
    speed->setStepSize(0.5f);
    speed->setCurrentValue(m_speed);
    speed->subscribeEvent(CEGUI::Spinner::EventValueChanged,
        [this, speed](const CEGUI::EventArgs&) {
            m_speed = static_cast<float>(speed->getCurrentValue());
            return true;
        });
    pLevel_Editor->Add_Config_Widget(UTF8_("Camera speed"), UTF8_("Distance the camera travels per game tick."), speed);
    Editor_Init();
}

namespace {

const bool registered_camera_path_trigger = Register_Level_Object<CameraPathTrigger>("camera_path_trigger");

} // namespace
} // namespace TSC
