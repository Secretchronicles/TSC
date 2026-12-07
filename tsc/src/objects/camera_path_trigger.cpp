#include "camera_path_trigger.hpp"

#include "../core/camera.hpp"
#include "../core/game_core.hpp"
#include "../core/framerate.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level_settings.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/level.hpp"
#include "../level/level_editor.hpp"
#include "../level/level_manager.hpp"
#include "../level/level_player.hpp"
#include "../level/object_factory.hpp"
#include "../scripting/events/event.hpp"

#include <algorithm>
#include <cmath>

namespace TSC {

CameraPathTrigger::CameraPathTrigger(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "camera_path_trigger"),
      m_path(attributes.fetch<std::string>("path", "")),
      m_speed(attributes.fetch<float>("speed", 6.0f)),
      m_hold_seconds(attributes.fetch<float>("hold_seconds", 0.0f)),
      m_delay_seconds(attributes.fetch<float>("delay_seconds", 0.0f)),
      m_finish_level(attributes.fetch<bool>("finish_level", false))
{
    if (!std::isfinite(m_speed))
        m_speed = 6.0f;
    m_speed = std::clamp(m_speed, 0.1f, 60.0f);
    m_hold_seconds = std::isfinite(m_hold_seconds) ? std::clamp(m_hold_seconds, 0.0f, 60.0f) : 0.0f;
    m_delay_seconds = std::isfinite(m_delay_seconds) ? std::clamp(m_delay_seconds, 0.0f, 60.0f) : 0.0f;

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
    attributes["hold_seconds"] = float_to_string(m_hold_seconds);
    attributes["delay_seconds"] = float_to_string(m_delay_seconds);
    attributes["finish_level"] = bool_to_string(m_finish_level);
    return new CameraPathTrigger(attributes, m_sprite_manager);
}

xmlpp::Element* CameraPathTrigger::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "path", m_path);
    Add_Property(node, "speed", m_speed);
    if (m_hold_seconds > 0.0f)
        Add_Property(node, "hold_seconds", m_hold_seconds);
    if (m_delay_seconds > 0.0f)
        Add_Property(node, "delay_seconds", m_delay_seconds);
    if (m_finish_level)
        Add_Property(node, "finish_level", true);
    return node;
}

void CameraPathTrigger::Update()
{
    if (Game_Mode != MODE_LEVEL || editor_enabled || m_played || m_path.empty())
        return;
    if (!pActive_Camera || !pActive_Level || pActive_Level->m_sprite_manager != m_sprite_manager ||
        !pLevel_Player || !pLevel_Player->m_active || pLevel_Player->m_alex_type == ALEX_DEAD) {
        m_delay_remaining.reset();
        return;
    }

    if (!m_delay_remaining) {
        if (!m_col_rect.Intersects(pLevel_Player->m_col_rect))
            return;
        // Entering arms the shot even if Alex leaves before the delay ends.
        m_delay_remaining = m_delay_seconds * speedfactor_fps;
    }
    else {
        *m_delay_remaining -= pFramerate->m_speed_factor;
    }
    if (*m_delay_remaining > 0.0f)
        return;

    const auto find_trigger = [source = this, manager = m_sprite_manager, uid = m_uid]() -> CameraPathTrigger* {
        if (!pActive_Level || pActive_Level->m_sprite_manager != manager)
            return nullptr;
        auto* trigger = dynamic_cast<CameraPathTrigger*>(manager->Get_by_UID(uid));
        return trigger == source && trigger->m_active && !trigger->m_auto_destroy ? trigger : nullptr;
    };
    m_played = pActive_Camera->Play_Path(m_path, m_speed, m_hold_seconds * speedfactor_fps,
        [find_trigger] {
            if (auto* trigger = find_trigger())
                trigger->Complete();
        },
        [find_trigger](unsigned int waypoint) {
            if (auto* trigger = find_trigger())
                trigger->Reached_Waypoint(waypoint);
        });
    if (m_played)
        Started();
    else if (m_delay_seconds == 0.0f || !m_col_rect.Intersects(pLevel_Player->m_col_rect))
        m_delay_remaining.reset();
}

namespace {

class Camera_Path_Start_Event : public Scripting::Event {
public:
    std::string Event_Name() override { return "start"; }
};

MRUBY_IMPLEMENT_EVENT(start);

class Camera_Path_Waypoint_Event : public Scripting::Event {
public:
    explicit Camera_Path_Waypoint_Event(unsigned int waypoint) : m_waypoint(waypoint) {}
    std::string Event_Name() override { return "waypoint"; }

protected:
    void Run_MRuby_Callback(Scripting::MRubyInterpreter* interpreter, mrb_value callback) override
    {
        mrb_funcall(interpreter->Get_MRuby_State(), callback, "call", 1, mrb_fixnum_value(m_waypoint));
    }

private:
    unsigned int m_waypoint;
};

MRUBY_IMPLEMENT_EVENT(waypoint);

class Camera_Path_Complete_Event : public Scripting::Event {
public:
    std::string Event_Name() override { return "complete"; }
};

MRUBY_IMPLEMENT_EVENT(complete);

} // namespace

void CameraPathTrigger::Started()
{
    Camera_Path_Start_Event event;
    event.Fire(pActive_Level->m_mruby, this);
}

void CameraPathTrigger::Reached_Waypoint(unsigned int waypoint)
{
    Camera_Path_Waypoint_Event event(waypoint);
    event.Fire(pActive_Level->m_mruby, this);
}

void CameraPathTrigger::Complete()
{
    Camera_Path_Complete_Event event;
    event.Fire(pActive_Level->m_mruby, this);
    if (m_finish_level && Game_Action == GA_NONE)
        pLevel_Manager->Finish_Level();
}

mrb_value CameraPathTrigger::Create_MRuby_Object(mrb_state* state)
{
    return mrb_obj_value(Data_Wrap_Struct(state, mrb_class_get(state, "CameraPathTrigger"),
                                         &Scripting::rtTSC_Scriptable, this));
}

void Scripting::Init_Camera_Path_Trigger(mrb_state* state)
{
    auto* klass = mrb_define_class(state, "CameraPathTrigger", mrb_class_get(state, "Sprite"));
    MRB_SET_INSTANCE_TT(klass, MRB_TT_DATA);
    mrb_undef_class_method(state, klass, "new");
    mrb_define_method(state, klass, "on_start", MRUBY_EVENT_HANDLER(start), MRB_ARGS_BLOCK());
    mrb_define_method(state, klass, "on_waypoint", MRUBY_EVENT_HANDLER(waypoint), MRB_ARGS_BLOCK());
    mrb_define_method(state, klass, "on_complete", MRUBY_EVENT_HANDLER(complete), MRB_ARGS_BLOCK());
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
    auto* delay = static_cast<CEGUI::Spinner*>(windows.createWindow("TSCLook256/Spinner", "camera_trigger_delay"));
    delay->setTextInputMode(CEGUI::Spinner::FloatingPoint);
    delay->setMinimumValue(0.0f);
    delay->setMaximumValue(60.0f);
    delay->setStepSize(0.25f);
    delay->setCurrentValue(m_delay_seconds);
    delay->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this, delay](const CEGUI::EventArgs&) {
        m_delay_seconds = static_cast<float>(delay->getCurrentValue());
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Start delay"), UTF8_("Seconds to wait after Alex enters the trigger."), delay);

    auto* hold = static_cast<CEGUI::Spinner*>(windows.createWindow("TSCLook256/Spinner", "camera_trigger_hold"));
    hold->setTextInputMode(CEGUI::Spinner::FloatingPoint);
    hold->setMinimumValue(0.0f);
    hold->setMaximumValue(60.0f);
    hold->setStepSize(0.25f);
    hold->setCurrentValue(m_hold_seconds);
    hold->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this, hold](const CEGUI::EventArgs&) {
        m_hold_seconds = static_cast<float>(hold->getCurrentValue());
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Hold at end"), UTF8_("Seconds to hold the final shot before releasing the camera."), hold);

    auto* finish = static_cast<CEGUI::ToggleButton*>(windows.createWindow("TSCLook256/Checkbox", "camera_trigger_finish"));
    finish->setSelected(m_finish_level);
    finish->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this, finish](const CEGUI::EventArgs&) {
        m_finish_level = finish->isSelected();
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Finish level"), UTF8_("Finish the level once the camera shot and hold have completed."), finish);
    Editor_Init();
}

namespace {

const bool registered_camera_path_trigger = Register_Level_Object<CameraPathTrigger>("camera_path_trigger");

} // namespace
} // namespace TSC
