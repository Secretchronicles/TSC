#ifndef TSC_CAMERA_PATH_TRIGGER_HPP
#define TSC_CAMERA_PATH_TRIGGER_HPP

#include "sprite.hpp"
#include "../core/camera.hpp"

#include <optional>

namespace TSC {

class LevelPlayer;

namespace Scripting {
void Init_Camera_Path_Trigger(mrb_state* state);
}

class CameraPathTrigger final : public Sprite {
public:
    SpriteType Get_Save_Type() const override { return TYPE_CAMERA_PATH_TRIGGER; }

    CameraPathTrigger(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void Destroy() override;
    void Set_Active(bool enabled) override;
    bool Play(float elapsed_ticks = 0.0f);
    bool Stop();
    void Update_Path_Reference(const std::string& previous, const std::string& identifier);
    mrb_value Create_MRuby_Object(mrb_state* state) override;
    void Draw(SurfaceRequest* request = nullptr) override;
    void Editor_Activate() override;
    void Editor_Deactivate() override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* node) const override;
    void Load_From_Savegame(SaveLevelObject* saved) override;

protected:
    CameraPathTrigger* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return {}; }

private:
    std::string m_path;
    const LevelPlayer* Playback_Player() const;
    void Started();
    void Reached_Waypoint(unsigned int waypoint);
    void Reached_Cue(const std::string& cue);
    void Complete();

    float m_speed;
    float m_hold_seconds;
    float m_delay_seconds;
    std::optional<float> m_delay_remaining;
    std::optional<CameraPathPlayback> m_saved_playback;
    bool m_finish_level;
    bool m_script_only;
    bool m_played = false;
    bool m_completed = false;
};

} // namespace TSC

#endif
