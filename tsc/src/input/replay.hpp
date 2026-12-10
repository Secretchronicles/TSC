#ifndef TSC_REPLAY_HPP
#define TSC_REPLAY_HPP

#include <SFML/System/Vector2.hpp>
#include <boost/filesystem/path.hpp>
#include <fstream>
#include <optional>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "../core/global_game.hpp"

namespace TSC {

struct ReplayInput {
    InputIdentifier input;
    bool pressed;
    bool notify_script;
};

struct ReplayActorInput {
    int uid = 0;
    unsigned int held = 0;
};

struct ReplayFrame {
    unsigned int held = 0;
    std::vector<ReplayInput> edges;
};

struct ReplaySource {
    boost::filesystem::path filename;
    std::string source;
};

class ReplayLevelError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class ReplayVideoError : public ReplayLevelError {
public:
    using ReplayLevelError::ReplayLevelError;
};

// A replay stores the initial native seed and normalized input for each fixed simulation step.
class LevelReplay {
public:
    bool Enabled() const { return m_enabled; }
    bool Playing() const { return m_playing; }
    std::uint64_t Frame_Count() const { return m_frame_count; }
    bool Uses_Deterministic_Scripts() const { return m_enabled && m_require_end; }
    bool Uses_Script_Clock() const { return m_enabled && m_script_clock; }
    bool Uses_Presentation_Dialogs() const { return m_enabled && m_presentation_dialogs; }
    std::uint64_t Script_Clock_Frame() const { return m_script_clock_frame; }
    void Advance_Script_Clock() { ++m_script_clock_frame; }

    bool Playback_Paused() const { return m_playback_paused; }
    std::optional<std::uint64_t> Pending_Pause_Frame() const { return m_pause_frame; }
    void Toggle_Playback_Pause();
    void Pause_After_Frame(std::uint64_t frame);
    void Step_Playback(unsigned int frames = 1);
    bool Take_Playback_Step();

    void Open(const boost::filesystem::path& replay_file, const boost::filesystem::path& level_file, bool playback,
              std::optional<std::uint32_t> seed = std::nullopt);
    LevelReplay Restarted() const;
    const boost::filesystem::path& Replay_File() const { return m_replay_path; }
    const boost::filesystem::path& Initial_Level_File() const { return m_initial_level_file; }
    const std::string& Embedded_Initial_Level() const { return m_embedded_initial_level; }
    std::uint32_t Seed() const { return m_seed; }
    bool Always_Run() const { return m_always_run; }
    void Set_Recording_Always_Run(bool always_run) { m_always_run = always_run; }
    void Begin_Record_Frame(unsigned int held);
    void Record_Input(InputIdentifier input, bool pressed, bool notify_script);
    void End_Record_Frame();
    void Discard_Record_Frame();
    unsigned int Actor_Controls(int uid, unsigned int live);
    const std::vector<ReplayActorInput>& Additional_Player_Inputs() const { return m_actor_controls; }
    bool End_Playback_Frame();
    bool Finish_Recording();
    void Cancel_Recording();
    bool Read_Frame(ReplayFrame& frame);
    void Verify_End();
    void Check_Level_Load(const std::string& filename, const std::string& source);
    bool Plays_Embedded_Transitions() const { return m_playing && m_embeds_transitions; }
    bool Uses_Recorded_Level_Path() const { return Plays_Embedded_Transitions() && m_initial_level_checked; }
    boost::filesystem::path Recorded_Level_Path(const std::string& levelname) const;
    bool Matches_Recorded_Initial_Path(const std::string& levelname) const;
    std::optional<ReplaySource> Read_Embedded_Transition(const std::string& levelname);
    const std::vector<ReplaySource>* Embedded_Script_Library();

    boost::filesystem::path Export_Remaining_Video();
    void Cancel_Video();
    void Open_Video(const boost::filesystem::path& filename, std::optional<std::string> size = std::nullopt);
    std::optional<sf::Vector2u> Requested_Video_Size() const { return m_requested_video_size; }
    bool Exporting_Video() const { return !m_video_path.empty(); }
    bool Video_Export_Incomplete() const { return Exporting_Video() && (m_video_width == 0 || m_video); }
    void Mark_Video_Frame() { m_video_frame_pending = Exporting_Video(); }
    bool Has_Video_Frame() const { return m_video_frame_pending; }
    void Write_Video_Frame(unsigned int width, unsigned int height, const std::uint8_t* bottom_up_rgb);

private:
    void Start_Recording();
    void Remove_Unfinished_Recording();
    void Finish_Video();

    boost::filesystem::path m_replay_path;
    boost::filesystem::path m_initial_level_file;
    std::string m_embedded_initial_level;
    // The Boost filesystem stream is not movable on older Boost releases.
    std::ifstream m_input;
    std::unique_ptr<std::FILE, decltype(&std::fclose)> m_output{nullptr, &std::fclose};
    std::unique_ptr<std::FILE, decltype(&std::fclose)> m_video{nullptr, &std::fclose};
    boost::filesystem::path m_video_path;
    std::optional<sf::Vector2u> m_requested_video_size;
    unsigned int m_video_width = 0;
    unsigned int m_video_height = 0;
    bool m_video_frame_pending = false;
    std::uint32_t m_seed = 0;
    std::uint64_t m_level_hash = 0;
    std::optional<std::uint64_t> m_initial_path_hash;
    bool m_always_run = false;
    bool m_enabled = false;
    bool m_playing = false;
    bool m_playback_paused = false;
    std::optional<std::uint64_t> m_pause_frame;
    unsigned int m_pending_steps = 0;
    bool m_recording_frame = false;
    bool m_check_level_loads = true;
    bool m_initial_level_checked = false;
    bool m_external_initial_level = false;
    bool m_embeds_transitions = false;
    bool m_embeds_scripts = false;
    std::optional<std::vector<ReplaySource>> m_script_library;
    bool m_require_end = true;
    bool m_script_clock = true;
    bool m_presentation_dialogs = true;
    std::uint64_t m_script_clock_frame = 0;
    bool m_playback_finished = false;
    std::uint64_t m_frame_count = 0;
    std::vector<ReplaySource> m_frame_level_loads;
    ReplayFrame m_recorded;
    bool m_has_actor_controls = false;
    bool m_has_actor_uids = false;
    bool m_playing_actor_frame = false;
    std::vector<ReplayActorInput> m_actor_controls;
    std::size_t m_actor_control_index = 0;
};

LevelReplay& Get_Level_Replay();

} // namespace TSC

#endif
