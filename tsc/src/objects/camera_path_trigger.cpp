#include "camera_path_trigger.hpp"
#include "path.hpp"

#include "../core/camera.hpp"
#include "../core/game_core.hpp"
#include "../core/framerate.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level_settings.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/level_editor.hpp"
#include "../level/level_manager.hpp"
#include "../level/level_player.hpp"
#include "../level/object_factory.hpp"
#include "../input/mouse.hpp"
#include "../scripting/events/event.hpp"
#include "../user/savegame/save_level.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <type_traits>

namespace TSC {

CameraPathTrigger::CameraPathTrigger(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "camera_path_trigger"),
      m_path(attributes.fetch<std::string>("path", "")),
      m_speed(SaveLevelObject::Read_Float(attributes, "speed").value_or(6.0f)),
      m_hold_seconds(SaveLevelObject::Read_Float(attributes, "hold_seconds").value_or(0.0f)),
      m_delay_seconds(SaveLevelObject::Read_Float(attributes, "delay_seconds").value_or(0.0f)),
      m_finish_level(attributes.fetch<bool>("finish_level", false)),
      m_script_only(attributes.fetch<bool>("script_only", false))
{
    m_speed = std::clamp(m_speed, 0.1f, 60.0f);
    m_hold_seconds = std::clamp(m_hold_seconds, 0.0f, 60.0f);
    m_delay_seconds = std::clamp(m_delay_seconds, 0.0f, 60.0f);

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
    attributes["speed"] = float_to_roundtrip_string(m_speed);
    attributes["hold_seconds"] = float_to_roundtrip_string(m_hold_seconds);
    attributes["delay_seconds"] = float_to_roundtrip_string(m_delay_seconds);
    attributes["finish_level"] = bool_to_string(m_finish_level);
    attributes["script_only"] = bool_to_string(m_script_only);
    return new CameraPathTrigger(attributes, m_sprite_manager);
}

xmlpp::Element* CameraPathTrigger::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "path", m_path);
    Add_Property(node, "speed", float_to_roundtrip_string(m_speed));
    if (m_hold_seconds > 0.0f)
        Add_Property(node, "hold_seconds", float_to_roundtrip_string(m_hold_seconds));
    if (m_delay_seconds > 0.0f)
        Add_Property(node, "delay_seconds", float_to_roundtrip_string(m_delay_seconds));
    if (m_finish_level)
        Add_Property(node, "finish_level", true);
    if (m_script_only)
        Add_Property(node, "script_only", true);
    return node;
}

bool CameraPathTrigger::Save_To_Savegame_XML_Node(xmlpp::Element* node) const
{
    auto playback = m_saved_playback;
    if (m_played && !m_completed && pActive_Camera)
        playback = pActive_Camera->Get_Path_Playback(*this);
    const bool moved = Save_Changed_Position(node);
    if (!m_completed && !m_delay_remaining && !playback && !moved && m_active)
        return false;

    Sprite::Save_To_Savegame_XML_Node(node);
    if (!m_active)
        Add_Property(node, "active", 0);
    if (m_completed) {
        Add_Property(node, "camera_trigger_completed", true);
    }
    else if (playback) {
        Add_Property(node, "camera_trigger_segment", playback->segment);
        SaveLevelObject::Write_Float(node, "camera_trigger_distance", playback->distance);
        SaveLevelObject::Write_Float(node, "camera_trigger_segment_hold", playback->segment_hold_ticks);
        SaveLevelObject::Write_Float(node, "camera_trigger_end_hold", playback->end_hold_ticks);
        SaveLevelObject::Write_Float(node, "camera_trigger_x", playback->x);
        SaveLevelObject::Write_Float(node, "camera_trigger_y", playback->y);
        Add_Property(node, "camera_trigger_at_end", playback->at_end);
    }
    else if (m_delay_remaining) {
        SaveLevelObject::Write_Float(node, "camera_trigger_delay_ticks", std::max(0.0f, *m_delay_remaining));
    }
    return true;
}

void CameraPathTrigger::Load_From_Savegame(SaveLevelObject* saved)
{
    // A legacy load can reuse the trigger from the current level.
    Stop();
    Restore_Saved_Position(*saved);
    if (!saved->exists("active"))
        Set_Active(true);
    else if (const auto active = saved->Read_Int("active"); active && (*active == 0 || *active == 1))
        Set_Active(*active == 1);

    m_delay_remaining.reset();
    m_saved_playback.reset();
    m_completed = saved->Get_Value("camera_trigger_completed") == "1";
    m_played = m_completed;
    if (m_completed || !m_active)
        return;

    if (saved->exists("camera_trigger_segment")) {
        const auto text = saved->Get_Value("camera_trigger_segment");
        const auto* end = text.data() + text.size();
        unsigned int segment;
        const auto index = std::from_chars(text.data(), end, segment);
        const auto distance = saved->Read_Float("camera_trigger_distance");
        const auto segment_hold = saved->Read_Float("camera_trigger_segment_hold");
        const auto end_hold = saved->Read_Float("camera_trigger_end_hold");
        const auto x = saved->Read_Float("camera_trigger_x");
        const auto y = saved->Read_Float("camera_trigger_y");
        const auto at_end = saved->exists("camera_trigger_at_end")
            ? saved->Read_Int("camera_trigger_at_end") : std::optional<int>(0);
        if (index.ec == std::errc{} && index.ptr == end && distance && *distance >= 0.0f &&
            segment_hold && *segment_hold >= 0.0f && end_hold && *end_hold >= 0.0f && x && y &&
            at_end && (*at_end == 0 || *at_end == 1)) {
            m_saved_playback = CameraPathPlayback{
                segment, *distance, *segment_hold, *end_hold, *x, *y,
                *at_end == 1
            };
        }
    }
    else if (!m_script_only) {
        if (const auto delay = saved->Read_Float("camera_trigger_delay_ticks"))
            m_delay_remaining = std::clamp(*delay, 0.0f, m_delay_seconds * speedfactor_fps);
    }
}

void CameraPathTrigger::Update_Path_Reference(const std::string& previous, const std::string& identifier)
{
    if (m_path == previous)
        m_path = identifier;
}

const LevelPlayer* CameraPathTrigger::Playback_Player() const
{
    if (Game_Mode != MODE_LEVEL || editor_enabled || m_played || m_path.empty() ||
        !m_active || m_auto_destroy || !m_sprite_manager || !pActive_Level ||
        m_sprite_manager->Get_Owning_Level() != pActive_Level ||
        !pActive_Camera || pActive_Camera->m_sprite_manager != m_sprite_manager)
        return nullptr;

    const auto* player = dynamic_cast<const LevelPlayer*>(m_sprite_manager->Get_Scene_Player());
    return player && player->m_active && player->m_alex_type != ALEX_DEAD ? player : nullptr;
}

void CameraPathTrigger::Update()
{
    if (m_saved_playback) {
        Play();
        return;
    }
    if (m_script_only || editor_enabled || m_played || m_path.empty())
        return;
    const auto* player = Playback_Player();
    if (!player) {
        m_delay_remaining.reset();
        return;
    }

    float elapsed_ticks = 0.0f;
    if (!m_delay_remaining) {
        if (!m_col_rect.Intersects(player->m_col_rect))
            return;
        // Entering arms the shot even if Alex leaves before the delay ends.
        m_delay_remaining = m_delay_seconds * speedfactor_fps;
    }
    else {
        elapsed_ticks = std::min(*m_delay_remaining, pFramerate->m_speed_factor);
        *m_delay_remaining -= elapsed_ticks;
    }
    if (*m_delay_remaining > 0.0f)
        return;

    // A delayed shot stays armed if another shot is still using the camera.
    if (!Play(elapsed_ticks) && m_delay_seconds == 0.0f)
        m_delay_remaining.reset();
}

bool CameraPathTrigger::Play(float elapsed_ticks)
{
    if (!Playback_Player())
        return false;

    if (m_saved_playback) {
        const auto* path = PathState(m_sprite_manager).Get_Path_Object(m_path);
        if (!path || path->m_segments.empty())
            return false;
        // A route that was shortened can still start a fresh shot.
        if (m_saved_playback->segment >= path->m_segments.size()) {
            m_saved_playback.reset();
            return false;
        }
    }

    const auto find_trigger = [source_id = Get_Collision_Id(), manager = m_sprite_manager, level = pActive_Level,
                               camera = pActive_Camera, uid = m_uid]() -> CameraPathTrigger* {
        if (pActive_Level != level || pActive_Camera != camera || camera->m_sprite_manager != manager)
            return nullptr;
        auto* trigger = dynamic_cast<CameraPathTrigger*>(manager->Get_by_UID(uid));
        return trigger && trigger->Get_Collision_Id() == source_id &&
            trigger->m_active && !trigger->m_auto_destroy ? trigger : nullptr;
    };
    const auto* restore = m_saved_playback ? &*m_saved_playback : nullptr;
    m_played = pActive_Camera->Play_Path(m_path, m_speed, m_hold_seconds * speedfactor_fps,
        [find_trigger] {
            if (auto* trigger = find_trigger())
                trigger->Complete();
        },
        [find_trigger](unsigned int waypoint, const std::string& cue) {
            if (auto* trigger = find_trigger())
                trigger->Reached_Waypoint(waypoint);
            if (!cue.empty()) {
                // A waypoint callback can remove the trigger or cancel its shot.
                if (auto* trigger = find_trigger(); trigger && pActive_Camera &&
                    pActive_Camera->Get_Path_Playback(*trigger))
                    trigger->Reached_Cue(cue);
            }
        }, 0, this, restore, elapsed_ticks);
    if (!m_played)
        return false;

    m_delay_remaining.reset();
    if (restore)
        m_saved_playback.reset();
    else
        Started();
    return true;
}

void CameraPathTrigger::Destroy()
{
    Sprite::Destroy();
    if (m_auto_destroy)
        Stop();
}

void CameraPathTrigger::Set_Active(bool enabled)
{
    if (!enabled) {
        m_delay_remaining.reset();
        // Cancel the shot before Set_Active invalidates the collision identity.
        Stop();
    }
    Sprite::Set_Active(enabled);
}

bool CameraPathTrigger::Stop()
{
    const bool stopped = pActive_Camera && pActive_Camera->Stop_Path(*this);
    if (!stopped && !m_delay_remaining && !m_saved_playback)
        return false;
    // Consume this trigger without firing completion or level-finish events.
    m_delay_remaining.reset();
    m_saved_playback.reset();
    m_played = true;
    m_completed = true;
    return true;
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

class Camera_Path_Cue_Event : public Scripting::Event {
public:
    explicit Camera_Path_Cue_Event(const std::string& cue) : m_cue(cue) {}
    std::string Event_Name() override { return "cue"; }

protected:
    void Run_MRuby_Callback(Scripting::MRubyInterpreter* interpreter, mrb_value callback) override
    {
        auto* state = interpreter->Get_MRuby_State();
        mrb_funcall(state, callback, "call", 1, mrb_str_new(state, m_cue.data(), m_cue.size()));
    }

private:
    const std::string& m_cue;
};

MRUBY_IMPLEMENT_EVENT(cue);

class Camera_Path_Complete_Event : public Scripting::Event {
public:
    std::string Event_Name() override { return "complete"; }
};

MRUBY_IMPLEMENT_EVENT(complete);

} // namespace

void CameraPathTrigger::Started()
{
    Camera_Path_Start_Event event;
    event.Fire(*this);
}

void CameraPathTrigger::Reached_Waypoint(unsigned int waypoint)
{
    Camera_Path_Waypoint_Event event(waypoint);
    event.Fire(*this);
}

void CameraPathTrigger::Reached_Cue(const std::string& cue)
{
    Camera_Path_Cue_Event event(cue);
    event.Fire(*this);
}

void CameraPathTrigger::Complete()
{
    m_completed = true;
    Camera_Path_Complete_Event event;
    event.Fire(*this);
    if (m_finish_level && Game_Action == GA_NONE)
        pLevel_Manager->Finish_Level();
}

mrb_value CameraPathTrigger::Create_MRuby_Object(mrb_state* state)
{
    return mrb_obj_value(Data_Wrap_Struct(state, mrb_class_get(state, "CameraPathTrigger"),
                                         &Scripting::rtTSC_Scriptable, this));
}

// Start immediately, independently of the editor's touch delay.
static mrb_value Camera_Path_Trigger_Play(mrb_state* state, mrb_value self)
{
    return mrb_bool_value(Scripting::Get_Data_Ptr<CameraPathTrigger>(state, self)->Play());
}

/**
 * Method: CameraPathTrigger#stop
 *
 * Stop this trigger's active shot or cancel its pending playback.
 * Return false if this trigger has neither. A stopped trigger stays used
 * and does not fire on_complete.
 */
static mrb_value Camera_Path_Trigger_Stop(mrb_state* state, mrb_value self)
{
    return mrb_bool_value(Scripting::Get_Data_Ptr<CameraPathTrigger>(state, self)->Stop());
}

void Scripting::Init_Camera_Path_Trigger(mrb_state* state)
{
    auto* klass = mrb_define_class(state, "CameraPathTrigger", mrb_class_get(state, "Sprite"));
    MRB_SET_INSTANCE_TT(klass, MRB_TT_DATA);
    mrb_undef_class_method(state, klass, "new");
    mrb_define_method(state, klass, "play", Camera_Path_Trigger_Play, MRB_ARGS_NONE());
    mrb_define_method(state, klass, "stop", Camera_Path_Trigger_Stop, MRB_ARGS_NONE());
    mrb_define_method(state, klass, "on_start", MRUBY_EVENT_HANDLER(start), MRB_ARGS_BLOCK());
    mrb_define_method(state, klass, "on_waypoint", MRUBY_EVENT_HANDLER(waypoint), MRB_ARGS_BLOCK());
    mrb_define_method(state, klass, "on_cue", MRUBY_EVENT_HANDLER(cue), MRB_ARGS_BLOCK());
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
    auto* path = static_cast<CEGUI::Combobox*>(windows.createWindow("TSCLook256/Combobox", "camera_trigger_path"));
    Path::Add_Editor_Path_Items(*path, *m_sprite_manager);

    // Keep the text editable for routes that a level script creates later.
    path->setText(reinterpret_cast<const CEGUI::utf8*>(m_path.c_str()));
    auto* edit_path = windows.createWindow("TSCLook256/Button", "camera_trigger_edit_path");

    const auto find_path = [this]() -> Path* {
        auto* route = PathState(m_sprite_manager).Get_Path_Object(m_path);
        return route && !route->m_spawned ? route : nullptr;
    };
    auto* duration = windows.createWindow("TSCLook256/StaticText", "camera_trigger_duration");
    auto* timeline = static_cast<CEGUI::MultiColumnList*>(
        windows.createWindow("TSCLook256/MultiColumnList", "camera_trigger_timeline"));
    timeline->addColumn(UTF8_("Waypoint"), 0, CEGUI::UDim(0.24f, 0));
    timeline->addColumn(UTF8_("Time (s)"), 1, CEGUI::UDim(0.20f, 0));
    timeline->addColumn(UTF8_("Cues"), 2, CEGUI::UDim(0.51f, 0));
    timeline->setUserSortControlEnabled(false);
    timeline->setUserColumnDraggingEnabled(false);
    timeline->setSelectionMode(CEGUI::MultiColumnList::RowSingle);
    const auto update_timing = [this, duration, timeline, find_path] {
        const auto* route = find_path();
        if (!route || route->m_segments.empty()) {
            timeline->resetList();
            duration->setText("-");
            return;
        }

        while (timeline->getRowCount() > route->m_segments.size())
            timeline->removeRow(timeline->getRowCount() - 1);
        unsigned int row = 0;
        double seconds = m_script_only ? 0.0f : m_delay_seconds;
        for (const auto& segment : route->m_segments) {
            const double speed = m_speed * speedfactor_fps * (segment.m_camera_speed_percent / 100.0);
            seconds += segment.m_distance / speed;
            if (row == timeline->getRowCount())
                timeline->addRow();
            const auto set_cell = [timeline, row](unsigned int column, const CEGUI::String& text) {
                auto* item = timeline->getItemAtGridReference(CEGUI::MCLGridRef(row, column));
                if (item) {
                    item->setText(text);
                    return;
                }
                auto* cell = new CEGUI::ListboxTextItem(text);
                cell->setSelectionBrushImage("TSCLook256/ListboxSelectionBrush");
                timeline->setItem(cell, column, row);
            };
            set_cell(0, uint_to_string(row + 1));
            set_cell(1, float_to_string(seconds, 2));

            CEGUI::String cues;
            const auto add_cue = [&cues](const CEGUI::String& cue) {
                if (!cues.empty())
                    cues += ", ";
                cues += cue;
            };
            if (segment.m_camera_actor_uid >= 0 || std::any_of(segment.m_camera_actor_tracks.begin(),
                segment.m_camera_actor_tracks.end(), [](const auto& track) { return track.uid >= 0; }))
                add_cue(UTF8_("Actor"));
            if (!segment.m_camera_caption.empty())
                add_cue(UTF8_("Caption"));
            if (!segment.m_camera_sound.empty() && segment.m_camera_sound_percent > 0)
                add_cue(UTF8_("Sound"));
            if (segment.m_camera_pause_seconds > 0.0f)
                add_cue(UTF8_("Pause"));
            if (!segment.m_camera_cue.empty())
                add_cue(reinterpret_cast<const CEGUI::utf8*>(segment.m_camera_cue.c_str()));
            set_cell(2, cues.empty() ? CEGUI::String("-") : cues);
            seconds += segment.m_camera_pause_seconds;
            ++row;
        }
        timeline->handleUpdatedItemData();
        const auto value = float_to_string(seconds + m_hold_seconds, 2) + " " + _("s");
        duration->setText(reinterpret_cast<const CEGUI::utf8*>(value.c_str()));
    };
    const auto selected_segment = [find_path, timeline]() -> PathSegment* {
        auto* route = find_path();
        const auto* item = timeline->getFirstSelectedItem();
        if (!route || !item)
            return nullptr;
        const auto row = timeline->getItemRowIndex(item);
        return row < route->m_segments.size() ? &route->m_segments[row] : nullptr;
    };
    const auto segment_number = [&windows, timeline, selected_segment, update_timing]
        (const char* name, CEGUI::Spinner::TextInputMode mode, double minimum, double maximum,
         double step, auto setting) {
        auto* field = static_cast<CEGUI::Spinner*>(windows.createWindow("TSCLook256/Spinner", name));
        field->setTextInputMode(mode);
        field->setMinimumValue(minimum);
        field->setMaximumValue(maximum);
        field->setStepSize(step);
        field->setEnabled(false);
        timeline->subscribeEvent(CEGUI::MultiColumnList::EventSelectionChanged,
            [selected_segment, field, setting, minimum](const CEGUI::EventArgs&) {
                const auto* segment = selected_segment();
                field->setMutedState(true);
                field->setCurrentValue(segment ? segment->*setting : minimum);
                field->setMutedState(false);
                field->setEnabled(segment != nullptr);
                return true;
            });
        field->subscribeEvent(CEGUI::Spinner::EventValueChanged,
            [selected_segment, field, setting, update_timing](const CEGUI::EventArgs&) {
                auto* segment = selected_segment();
                if (!segment)
                    return false;
                using Value = std::remove_reference_t<decltype(segment->*setting)>;
                segment->*setting = static_cast<Value>(field->getCurrentValue());
                update_timing();
                return true;
            });
        return field;
    };
    auto* waypoint_pause = segment_number("camera_trigger_waypoint_pause",
        CEGUI::Spinner::FloatingPoint, 0, 60, 0.25, &PathSegment::m_camera_pause_seconds);
    auto* waypoint_speed = segment_number("camera_trigger_waypoint_speed",
        CEGUI::Spinner::Integer, 10, 500, 10, &PathSegment::m_camera_speed_percent);
    auto* waypoint_volume = segment_number("camera_trigger_waypoint_volume",
        CEGUI::Spinner::Integer, 0, 100, 5, &PathSegment::m_camera_sound_percent);

    const auto bind_segment_text = [timeline, selected_segment, update_timing]
        (CEGUI::Window* control, CEGUI::Editbox* field, std::string PathSegment::* setting) {
        control->setEnabled(false);
        timeline->subscribeEvent(CEGUI::MultiColumnList::EventSelectionChanged,
            [selected_segment, control, field, setting](const CEGUI::EventArgs&) {
                const auto* segment = selected_segment();
                field->setMutedState(true);
                if (segment)
                    field->setText(reinterpret_cast<const CEGUI::utf8*>((segment->*setting).c_str()));
                else
                    field->setText("");
                field->setMutedState(false);
                control->setEnabled(segment != nullptr);
                return true;
            });
        field->subscribeEvent(CEGUI::Editbox::EventTextChanged,
            [selected_segment, field, setting, update_timing](const CEGUI::EventArgs&) {
                auto* segment = selected_segment();
                if (!segment)
                    return false;
                segment->*setting = field->getText().c_str();
                update_timing();
                return true;
            });
    };
    const auto segment_text = [&windows, bind_segment_text]
        (const char* name, std::string PathSegment::* setting) {
        auto* field = static_cast<CEGUI::Editbox*>(windows.createWindow("TSCLook256/Editbox", name));
        bind_segment_text(field, field, setting);
        return field;
    };
    auto* waypoint_caption = segment_text("camera_trigger_waypoint_caption", &PathSegment::m_camera_caption);
    auto* waypoint_cue = segment_text("camera_trigger_waypoint_cue", &PathSegment::m_camera_cue);
    auto* waypoint_sound = segment_text("camera_trigger_waypoint_sound", &PathSegment::m_camera_sound);
    auto* waypoint_actor_path = static_cast<CEGUI::Combobox*>(
        windows.createWindow("TSCLook256/Combobox", "camera_trigger_waypoint_actor_path"));
    Path::Add_Editor_Path_Items(*waypoint_actor_path, *m_sprite_manager);
    bind_segment_text(waypoint_actor_path, waypoint_actor_path->getEditbox(), &PathSegment::m_camera_actor_path);

    const auto actor_picker = [this, &windows, timeline, find_path, selected_segment, update_timing]
        (const char* name, int PathSegment::* setting) {
        auto* picker = static_cast<CEGUI::Combobox*>(windows.createWindow("TSCLook256/Combobox", name));
        Path::Add_Editor_Actor_Items(*picker, *m_sprite_manager, find_path());
        picker->setEnabled(false);
        timeline->subscribeEvent(CEGUI::MultiColumnList::EventSelectionChanged,
            [selected_segment, picker, setting](const CEGUI::EventArgs&) {
                const auto* segment = selected_segment();
                Path::Select_Editor_Actor(*picker, segment ? segment->*setting : -1);
                picker->setEnabled(segment != nullptr);
                return true;
            });
        picker->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted,
            [selected_segment, picker, setting, update_timing](const CEGUI::EventArgs&) {
                auto* segment = selected_segment();
                const auto* item = picker->getSelectedItem();
                if (!segment || !item)
                    return false;
                segment->*setting = static_cast<int>(static_cast<long long>(item->getID()) - 1);
                update_timing();
                return true;
            });
        return picker;
    };
    auto* waypoint_actor = actor_picker("camera_trigger_waypoint_actor", &PathSegment::m_camera_actor_uid);
    auto* track_index = static_cast<CEGUI::Spinner*>(
        windows.createWindow("TSCLook256/Spinner", "camera_trigger_actor_track_index"));
    track_index->setTextInputMode(CEGUI::Spinner::Integer);
    track_index->setMinimumValue(0);
    track_index->setStepSize(1);
    auto* track_actor = static_cast<CEGUI::Combobox*>(
        windows.createWindow("TSCLook256/Combobox", "camera_trigger_actor_track_actor"));
    Path::Add_Editor_Actor_Items(*track_actor, *m_sprite_manager, find_path());
    auto* track_path = static_cast<CEGUI::Combobox*>(
        windows.createWindow("TSCLook256/Combobox", "camera_trigger_actor_track_path"));
    Path::Add_Editor_Path_Items(*track_path, *m_sprite_manager);
    auto* track_editbox = track_path->getEditbox();
    auto* track_follows = static_cast<CEGUI::ToggleButton*>(
        windows.createWindow("TSCLook256/Checkbox", "camera_trigger_actor_track_follows"));
    auto* add_track = windows.createWindow("TSCLook256/Button", "camera_trigger_add_actor_track");
    add_track->setText(UTF8_("Add actor track"));
    auto* remove_track = windows.createWindow("TSCLook256/Button", "camera_trigger_remove_actor_track");
    remove_track->setText(UTF8_("Remove actor track"));

    auto* edit_track_path = windows.createWindow("TSCLook256/Button", "camera_trigger_edit_track_path");
    edit_track_path->setText(UTF8_("Create / edit track path"));

    const auto selected_track = [selected_segment, track_index]() -> PathSegment::ActorTrack* {
        auto* segment = selected_segment();
        const auto index = static_cast<size_t>(track_index->getCurrentValue());
        if (!segment || index == 0 || index > segment->m_camera_actor_tracks.size())
            return nullptr;
        return &segment->m_camera_actor_tracks[index - 1];
    };
    const auto refresh_track = [selected_track, track_actor, track_path, track_editbox, track_follows, remove_track, edit_track_path] {
        const auto* track = selected_track();
        Path::Select_Editor_Actor(*track_actor, track ? track->uid : -1);
        track_editbox->setMutedState(true);
        track_editbox->setText(reinterpret_cast<const CEGUI::utf8*>(track ? track->path.c_str() : ""));
        track_editbox->setMutedState(false);
        track_actor->setEnabled(track != nullptr);
        track_path->setEnabled(track != nullptr);
        track_follows->setMutedState(true);
        track_follows->setSelected(track && track->follows);
        track_follows->setMutedState(false);
        track_follows->setEnabled(track != nullptr);
        remove_track->setEnabled(track != nullptr);
        edit_track_path->setEnabled(track != nullptr);
    };
    const auto select_track = [selected_segment, track_index, add_track, refresh_track](size_t index) {
        const auto* segment = selected_segment();
        const size_t count = segment ? segment->m_camera_actor_tracks.size() : 0;
        track_index->setMutedState(true);
        track_index->setMinimumValue(0);
        track_index->setMaximumValue(count);
        track_index->setMinimumValue(count ? 1 : 0);
        track_index->setCurrentValue(count ? std::clamp(index, size_t{1}, count) : 0);
        track_index->setMutedState(false);
        track_index->setEnabled(count != 0);
        add_track->setEnabled(segment != nullptr);
        refresh_track();
    };
    select_track(0);
    timeline->subscribeEvent(CEGUI::MultiColumnList::EventSelectionChanged,
        [select_track](const CEGUI::EventArgs&) {
            select_track(1);
            return true;
        });
    track_index->subscribeEvent(CEGUI::Spinner::EventValueChanged, [refresh_track](const CEGUI::EventArgs&) {
        refresh_track();
        return true;
    });
    add_track->subscribeEvent(CEGUI::PushButton::EventClicked, [selected_segment, select_track](const CEGUI::EventArgs&) {
        auto* segment = selected_segment();
        if (!segment)
            return false;
        segment->m_camera_actor_tracks.emplace_back();
        select_track(segment->m_camera_actor_tracks.size());
        return true;
    });
    remove_track->subscribeEvent(CEGUI::PushButton::EventClicked,
        [selected_segment, selected_track, select_track, update_timing](const CEGUI::EventArgs&) {
            auto* track = selected_track();
            if (!track)
                return false;
            auto& tracks = selected_segment()->m_camera_actor_tracks;
            const auto index = track - tracks.data();
            tracks.erase(tracks.begin() + index);
            select_track(static_cast<size_t>(index) + 1);
            update_timing();
            return true;
        });
    track_actor->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted,
        [selected_track, track_actor, update_timing](const CEGUI::EventArgs&) {
            auto* track = selected_track();
            const auto* actor = track_actor->getSelectedItem();
            if (!track || !actor)
                return false;
            track->uid = static_cast<int>(static_cast<long long>(actor->getID()) - 1);
            update_timing();
            return true;
        });
    track_editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged,
        [selected_track, track_editbox](const CEGUI::EventArgs&) {
            auto* track = selected_track();
            if (!track)
                return false;
            track->path = track_editbox->getText().c_str();
            return true;
        });

    track_follows->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged,
        [selected_track, track_follows](const CEGUI::EventArgs&) {
            auto* track = selected_track();
            if (!track)
                return false;
            track->follows = track_follows->isSelected();
            return true;
        });

    auto* waypoint_actor_follows = static_cast<CEGUI::ToggleButton*>(
        windows.createWindow("TSCLook256/Checkbox", "camera_trigger_waypoint_actor_follows"));
    waypoint_actor_follows->setEnabled(false);
    timeline->subscribeEvent(CEGUI::MultiColumnList::EventSelectionChanged,
        [selected_segment, waypoint_actor_follows](const CEGUI::EventArgs&) {
            const auto* segment = selected_segment();
            waypoint_actor_follows->setMutedState(true);
            waypoint_actor_follows->setSelected(segment && segment->m_camera_actor_follows);
            waypoint_actor_follows->setMutedState(false);
            waypoint_actor_follows->setEnabled(segment != nullptr);
            return true;
        });
    waypoint_actor_follows->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged,
        [selected_segment, waypoint_actor_follows](const CEGUI::EventArgs&) {
            auto* segment = selected_segment();
            if (!segment)
                return false;
            segment->m_camera_actor_follows = waypoint_actor_follows->isSelected();
            return true;
        });

    const auto update_path_button = [edit_path, find_path] {
        edit_path->setText(find_path() ? UTF8_("Edit path") : UTF8_("Create path"));
    };
    update_path_button();
    const auto open_path = [find_path, timeline](const CEGUI::EventArgs&) {
        auto* route = find_path();
        if (!route)
            return false;
        if (const auto* item = timeline->getFirstSelectedItem())
            route->Select_Editor_Segment(timeline->getItemRowIndex(item));
        pMouseCursor->Set_Active_Object(route);
        return true;
    };
    const auto create_path = [this](const std::string& base, float x, float y) {
        std::string identifier = base;
        const PathState paths(m_sprite_manager);
        for (unsigned int suffix = 2; paths.Get_Path_Object(identifier); ++suffix)
            identifier = base + "-" + std::to_string(suffix);

        auto route = std::make_unique<Path>(m_sprite_manager);
        route->Set_Pos(x, y, true);
        PathSegment segment;
        segment.Set_Pos(0.0f, 0.0f, 160.0f, 0.0f);
        route->Add_Segment(segment);

        auto* added = route.get();
        m_sprite_manager->Add(added);
        route.release();
        added->Set_Identifier(identifier);
        return added;
    };
    edit_path->subscribeEvent(CEGUI::PushButton::EventClicked, [this, open_path, create_path](const CEGUI::EventArgs& event) {
        if (open_path(event))
            return true;

        const std::string base = m_path.empty() ? "camera-" + std::to_string(m_uid) : m_path;
        auto* added = create_path(base, m_start_pos_x, m_start_pos_y);
        pMouseCursor->Record_Added_Object_With_Link(*added, *this,
            [previous = m_path](Sprite& owner, const Sprite& object) {
                auto& trigger = static_cast<CameraPathTrigger&>(owner);
                trigger.Update_Path_Reference(static_cast<const Path&>(object).m_identifier, previous);
            });
        m_path = added->m_identifier;
        pMouseCursor->Set_Active_Object(added);
        return true;
    });

    auto* edit_actor_path = windows.createWindow("TSCLook256/Button", "camera_trigger_edit_actor_path");
    edit_actor_path->setText(UTF8_("Create / edit actor path"));
    edit_actor_path->setEnabled(false);
    timeline->subscribeEvent(CEGUI::MultiColumnList::EventSelectionChanged,
        [selected_segment, edit_actor_path](const CEGUI::EventArgs&) {
            edit_actor_path->setEnabled(selected_segment() != nullptr);
            return true;
        });
    const auto open_actor_path = [this, find_path, create_path](
        PathSegment& segment, int uid, std::string& reference, std::optional<std::size_t> track_index) {
        auto* route = PathState(m_sprite_manager).Get_Path_Object(reference);
        if (!route || route->m_spawned) {
            auto* actor = uid == 0 ? m_sprite_manager->Get_Scene_Player()
                                  : m_sprite_manager->Get_by_UID(uid);
            auto* camera_route = find_path();
            const bool has_actor = actor && !actor->m_auto_destroy;
            const float x = has_actor ? actor->m_start_pos_x : camera_route->m_start_pos_x + segment.m_x1;
            const float y = has_actor ? actor->m_start_pos_y : camera_route->m_start_pos_y + segment.m_y1;
            const std::string base = reference.empty() ? m_path + "-actor" : reference;
            route = create_path(base, x, y);
            const auto waypoint = static_cast<std::size_t>(&segment - camera_route->m_segments.data());
            pMouseCursor->Record_Added_Object_With_Link(*route, *camera_route,
                [waypoint, track_index, previous = reference](Sprite& owner, const Sprite& object) {
                    auto& segments = static_cast<Path&>(owner).m_segments;
                    const auto& identifier = static_cast<const Path&>(object).m_identifier;
                    const auto restore_link = [&identifier, &previous, track_index](PathSegment& candidate) {
                        if (!track_index) {
                            if (candidate.m_camera_actor_path != identifier)
                                return false;
                            candidate.m_camera_actor_path = previous;
                            return true;
                        }

                        auto& tracks = candidate.m_camera_actor_tracks;
                        if (*track_index < tracks.size() && tracks[*track_index].path == identifier) {
                            tracks[*track_index].path = previous;
                            return true;
                        }

                        // Removing an earlier track can shift the track linked to this route.
                        const auto linked = std::find_if(tracks.begin(), tracks.end(),
                            [&identifier](const auto& track) { return track.path == identifier; });
                        if (linked == tracks.end())
                            return false;
                        linked->path = previous;
                        return true;
                    };

                    if (waypoint < segments.size() && restore_link(segments[waypoint]))
                        return;
                    // Inserting or removing a waypoint can also move the original link.
                    for (auto& candidate : segments) {
                        if (restore_link(candidate))
                            break;
                    }
                });
            reference = route->m_identifier;
        }
        pMouseCursor->Set_Active_Object(route);
        return true;
    };
    edit_actor_path->subscribeEvent(CEGUI::PushButton::EventClicked,
        [selected_segment, open_actor_path](const CEGUI::EventArgs&) {
            auto* segment = selected_segment();
            return segment && open_actor_path(*segment, segment->m_camera_actor_uid,
                                              segment->m_camera_actor_path, std::nullopt);
        });
    edit_track_path->subscribeEvent(CEGUI::PushButton::EventClicked,
        [selected_segment, selected_track, open_actor_path](const CEGUI::EventArgs&) {
            auto* track = selected_track();
            if (!track)
                return false;
            auto& segment = *selected_segment();
            const auto index = static_cast<std::size_t>(track - segment.m_camera_actor_tracks.data());
            return open_actor_path(segment, track->uid, track->path, index);
        });
    timeline->subscribeEvent(CEGUI::MultiColumnList::EventMouseDoubleClick,
        [timeline, open_path](const CEGUI::EventArgs& event) {
            return timeline->getFirstSelectedItem() && open_path(event);
        });

    auto* preview_actors = static_cast<CEGUI::ToggleButton*>(
        windows.createWindow("TSCLook256/Checkbox", "camera_trigger_preview_actors"));
    auto* preview_sound = static_cast<CEGUI::ToggleButton*>(
        windows.createWindow("TSCLook256/Checkbox", "camera_trigger_preview_sound"));
    auto* preview = windows.createWindow("TSCLook256/Button", "camera_trigger_preview");
    preview->setText(UTF8_("Preview / stop"));
    preview->subscribeEvent(CEGUI::PushButton::EventClicked, [this, timeline, preview_actors, preview_sound](const CEGUI::EventArgs&) {
        const auto* row = timeline->getFirstSelectedItem();
        const auto start = row ? timeline->getItemRowIndex(row) : 0;
        const float delay = row || m_script_only ? 0.0f : m_delay_seconds * speedfactor_fps;
        return pActive_Camera && pActive_Camera->Toggle_Editor_Path_Preview(
            m_path, m_speed, m_hold_seconds * speedfactor_fps, start, preview_actors->isSelected(), delay,
            preview_sound->isSelected());
    });

    auto* editbox = path->getEditbox();
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged,
        [this, editbox, update_path_button, timeline, update_timing, find_path, waypoint_actor, track_actor]
        (const CEGUI::EventArgs&) {
            timeline->clearAllSelections();
            m_path = editbox->getText().c_str();
            const auto* route = find_path();
            // The camera path cannot be its own actor.
            for (auto* chooser : {waypoint_actor, track_actor}) {
                chooser->resetList();
                Path::Add_Editor_Actor_Items(*chooser, *m_sprite_manager, route);
                Path::Select_Editor_Actor(*chooser, -1);
            }
            update_path_button();
            update_timing();
            return true;
        });
    pLevel_Editor->Add_Config_Widget(UTF8_("Camera path"), UTF8_("Identifier of the path the camera follows during this scene."), path);
    pLevel_Editor->Add_Config_Widget("-", UTF8_("Create a path or open the selected path in the level editor."), edit_path);

    pLevel_Editor->Add_Config_Widget(UTF8_("Preview actors"), UTF8_("Move actors temporarily during the preview."), preview_actors);
    pLevel_Editor->Add_Config_Widget(UTF8_("Preview sound"), UTF8_("Play waypoint sounds during the preview."), preview_sound);
    pLevel_Editor->Add_Config_Widget("-", UTF8_("Preview from the selected segment, or from the beginning with the automatic start delay. Script cues are skipped."), preview);

    auto* speed = static_cast<CEGUI::Spinner*>(windows.createWindow("TSCLook256/Spinner", "camera_trigger_speed"));
    speed->setTextInputMode(CEGUI::Spinner::FloatingPoint);
    speed->setMinimumValue(0.1f);
    speed->setMaximumValue(60.0f);
    speed->setStepSize(0.5f);
    speed->setCurrentValue(m_speed);
    speed->subscribeEvent(CEGUI::Spinner::EventValueChanged,
        [this, speed, update_timing](const CEGUI::EventArgs&) {
            m_speed = static_cast<float>(speed->getCurrentValue());
            update_timing();
            return true;
        });
    pLevel_Editor->Add_Config_Widget(UTF8_("Camera speed"), UTF8_("Distance the camera travels per game tick."), speed);
    auto* delay = static_cast<CEGUI::Spinner*>(windows.createWindow("TSCLook256/Spinner", "camera_trigger_delay"));
    delay->setTextInputMode(CEGUI::Spinner::FloatingPoint);
    delay->setMinimumValue(0.0f);
    delay->setMaximumValue(60.0f);
    delay->setStepSize(0.25f);
    delay->setCurrentValue(m_delay_seconds);
    delay->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this, delay, update_timing](const CEGUI::EventArgs&) {
        m_delay_seconds = static_cast<float>(delay->getCurrentValue());
        update_timing();
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Start delay"), UTF8_("Seconds to wait after Alex enters the trigger."), delay);

    auto* script_only = static_cast<CEGUI::ToggleButton*>(windows.createWindow("TSCLook256/Checkbox", "camera_trigger_script_only"));
    script_only->setSelected(m_script_only);
    script_only->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged,
        [this, script_only, update_timing](const CEGUI::EventArgs&) {
            m_script_only = script_only->isSelected();
            update_timing();
            return true;
        });
    pLevel_Editor->Add_Config_Widget(UTF8_("Script only"), UTF8_("Start this scene only when a level script calls play on the trigger."), script_only);

    auto* hold = static_cast<CEGUI::Spinner*>(windows.createWindow("TSCLook256/Spinner", "camera_trigger_hold"));
    hold->setTextInputMode(CEGUI::Spinner::FloatingPoint);
    hold->setMinimumValue(0.0f);
    hold->setMaximumValue(60.0f);
    hold->setStepSize(0.25f);
    hold->setCurrentValue(m_hold_seconds);
    hold->subscribeEvent(CEGUI::Spinner::EventValueChanged, [this, hold, update_timing](const CEGUI::EventArgs&) {
        m_hold_seconds = static_cast<float>(hold->getCurrentValue());
        update_timing();
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Hold at end"), UTF8_("Seconds to hold the final shot before releasing the camera."), hold);

    pLevel_Editor->Add_Config_Widget(UTF8_("Estimated duration"),
        UTF8_("Includes movement and holds. Automatic scenes also include the start delay."), duration);
    update_timing();

    auto* finish = static_cast<CEGUI::ToggleButton*>(windows.createWindow("TSCLook256/Checkbox", "camera_trigger_finish"));
    finish->setSelected(m_finish_level);
    finish->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, [this, finish](const CEGUI::EventArgs&) {
        m_finish_level = finish->isSelected();
        return true;
    });
    pLevel_Editor->Add_Config_Widget(UTF8_("Finish level"), UTF8_("Finish the level once the camera shot and hold have completed."), finish);
    pLevel_Editor->Add_Config_Widget(UTF8_("Segment speed (%)"),
        UTF8_("Select a waypoint below to set the speed of the segment ending there as a percentage of the trigger speed."), waypoint_speed);
    pLevel_Editor->Add_Config_Widget(UTF8_("Waypoint pause"),
        UTF8_("Select a waypoint below to set how long the camera waits there in seconds."), waypoint_pause);
    pLevel_Editor->Add_Config_Widget(UTF8_("Actor"),
        UTF8_("Choose which level object moves in this segment."), waypoint_actor);
    pLevel_Editor->Add_Config_Widget(UTF8_("Actor follows segment"),
        UTF8_("Move the selected object while the camera crosses this segment."), waypoint_actor_follows);
    pLevel_Editor->Add_Config_Widget(UTF8_("Actor path"),
        UTF8_("Path followed by the selected waypoint's moving actor. Leave empty to use the camera segment."), waypoint_actor_path);
    pLevel_Editor->Add_Config_Widget("-", UTF8_("Create or open the selected waypoint's actor path."), edit_actor_path);
    pLevel_Editor->Add_Config_Widget(UTF8_("Additional actor track"),
        UTF8_("Select an additional actor track to edit on this waypoint."), track_index);
    pLevel_Editor->Add_Config_Widget("-", UTF8_("Add another actor track to the selected waypoint."), add_track);
    pLevel_Editor->Add_Config_Widget("-", UTF8_("Remove the selected actor track."), remove_track);
    pLevel_Editor->Add_Config_Widget(UTF8_("Track actor"), UTF8_("Object moved by the selected track."), track_actor);
    pLevel_Editor->Add_Config_Widget(UTF8_("Track path"),
        UTF8_("Leave empty to move this actor along the camera segment."), track_path);
    pLevel_Editor->Add_Config_Widget("-", UTF8_("Create or open the selected actor track's path."), edit_track_path);
    pLevel_Editor->Add_Config_Widget(UTF8_("Track follows segment"),
        UTF8_("Move the track actor during the segment. When cleared, place it only at the waypoint."), track_follows);
    pLevel_Editor->Add_Config_Widget(UTF8_("Caption"),
        UTF8_("Message shown at the selected waypoint."), waypoint_caption);
    pLevel_Editor->Add_Config_Widget(UTF8_("Script cue"),
        UTF8_("Name passed to the trigger's on_cue callback at the selected waypoint."), waypoint_cue);
    pLevel_Editor->Add_Config_Widget(UTF8_("Sound"),
        UTF8_("Sound file relative to the sounds directory, played at the selected waypoint."), waypoint_sound);
    pLevel_Editor->Add_Config_Widget(UTF8_("Sound volume (%)"),
        UTF8_("Percentage of the player's sound volume. Zero skips the sound."), waypoint_volume);
    pLevel_Editor->Add_Config_Widget(UTF8_("Timeline"),
        UTF8_("Estimated arrival times and authored cues. Double-click a waypoint to edit its segment."), timeline, 140.0f);
    // Span the panel beneath the label so cue text has room beside the timing columns.
    timeline->setXPosition(CEGUI::UDim(0, 0));
    timeline->setYPosition(timeline->getYPosition() + CEGUI::UDim(0, 28.0f * global_upscaley));
    timeline->setWidth(CEGUI::UDim(1, 0));
    Editor_Init();
}

void CameraPathTrigger::Editor_Deactivate()
{
    if (pActive_Camera)
        pActive_Camera->Stop_Editor_Path_Preview();
    Sprite::Editor_Deactivate();
}

namespace {

const bool registered_camera_path_trigger = Register_Level_Object<CameraPathTrigger>("camera_path_trigger");

} // namespace
} // namespace TSC
