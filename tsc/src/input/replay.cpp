#include "replay.hpp"

#include <boost/filesystem/fstream.hpp>
#include <boost/filesystem/operations.hpp>
#include <glibmm/base64.h>
#include "../core/property_helper.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cinttypes>
#include <ctime>
#include <filesystem>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

namespace TSC {
namespace {

constexpr char replay_header[] = "TSC-LEVEL-REPLAY-11";
constexpr char actor_replay_header[] = "TSC-LEVEL-REPLAY-10";
constexpr char path_replay_header[] = "TSC-LEVEL-REPLAY-9";
constexpr char script_replay_header[] = "TSC-LEVEL-REPLAY-8";
constexpr char transition_replay_header[] = "TSC-LEVEL-REPLAY-7";
constexpr char initial_level_replay_header[] = "TSC-LEVEL-REPLAY-6";
constexpr char dialog_replay_header[] = "TSC-LEVEL-REPLAY-5";
constexpr char clock_replay_header[] = "TSC-LEVEL-REPLAY-4";
constexpr char seeded_replay_header[] = "TSC-LEVEL-REPLAY-3";
constexpr char checksummed_replay_header[] = "TSC-LEVEL-REPLAY-2";
constexpr char legacy_replay_header[] = "TSC-LEVEL-REPLAY-1";
constexpr unsigned int first_input = INP_UP;
constexpr unsigned int last_input = INP_FLASHLIGHT;
constexpr unsigned int valid_mask = (1u << (last_input + 1)) - (1u << first_input);
constexpr std::size_t edge_limit = 1024;
constexpr std::size_t actor_limit = 1024;
constexpr std::size_t frame_record_buffer_size = 5 * edge_limit + 15 * actor_limit + 40;
constexpr unsigned int actor_mask = (1u << (INP_ACTION + 1)) - (1u << INP_UP);
constexpr std::size_t embedded_level_limit = 32 * 1024 * 1024;
constexpr std::size_t embedded_script_limit = 64 * 1024 * 1024;
constexpr std::size_t script_count_limit = 4096;

// getline counts the newline in gcount(). Keep all bytes before it so
// embedded nulls cannot hide trailing data from the record parser.
std::istringstream Replay_Record(const char* line, std::streamsize count)
{
    std::istringstream parser(std::string(line, static_cast<std::size_t>(count - 1)));
    parser.imbue(std::locale::classic());
    return parser;
}

// Each decimal value must occupy a complete whitespace-delimited field.
template <typename Integer>
bool Read_Replay_Integer(std::istream& input, Integer& value)
{
    std::string token;
    if (!(input >> token))
        return false;
    const auto* end = token.data() + token.size();
    const auto result = std::from_chars(token.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

bool Read_End_Record(std::istream& parser, std::uint64_t& frames)
{
    std::string record;
    return (parser >> record) && record == "E" && Read_Replay_Integer(parser, frames) &&
        (parser >> std::ws).eof();
}

void Check_Replay_Footer(std::istream& input)
{
    const auto records_start = input.tellg();
    input.seekg(0, std::ios::end);
    const auto end = input.tellg();
    if (records_start < std::streampos(0) || end < records_start)
        throw ReplayLevelError("Cannot read the replay end record");

    // A footer occupies at most one record. Read one extra byte to identify
    // its preceding newline without scanning an entire replay before playback.
    const auto length = std::min<std::streamoff>(end - records_start, frame_record_buffer_size + 1);
    std::string tail(static_cast<std::size_t>(length), '\0');
    input.seekg(end - length);
    if (!input.read(tail.data(), length))
        throw ReplayLevelError("Cannot read the replay end record");
    if (tail.empty() || tail.back() != '\n')
        throw ReplayLevelError("The replay is missing its end record");

    tail.pop_back();
    const auto separator = tail.find_last_of('\n');
    if (separator == std::string::npos && end - length != records_start)
        throw ReplayLevelError("Invalid replay end record or unexpected data after it");
    const auto footer = tail.substr(separator == std::string::npos ? 0 : separator + 1);
    if (footer.empty() || footer.front() != 'E')
        throw ReplayLevelError("The replay is missing its end record");

    auto parser = Replay_Record(footer.data(), footer.size() + 1);
    std::uint64_t frames;
    if (footer.size() >= frame_record_buffer_size || !Read_End_Record(parser, frames))
        throw ReplayLevelError("Invalid replay end record or unexpected data after it");

    if (!input.seekg(records_start))
        throw ReplayLevelError("Cannot return to the start of the replay");
}

std::uint64_t Level_Source_Hash(const std::string& source)
{
    std::uint64_t hash = 14695981039346656037ull;
    for (const unsigned char byte : source)
        hash = (hash ^ byte) * 1099511628211ull;
    return hash;
}

boost::filesystem::path Normalize_Replay_Path(std::string path)
{
    std::replace(path.begin(), path.end(), '\\', '/');
    return utf8_to_path(path).lexically_normal();
}

std::uint64_t Replay_Path_Hash(const boost::filesystem::path& path)
{
    return Level_Source_Hash(path_to_utf8(path.generic_path()));
}

std::uint64_t Level_File_Hash(const boost::filesystem::path& level_file)
{
    boost::system::error_code status_error;
    if (!boost::filesystem::is_regular_file(level_file, status_error))
        throw std::runtime_error("Cannot read the replay's level file");

    boost::filesystem::ifstream source(level_file, std::ios::binary);
    if (!source)
        throw std::runtime_error("Cannot read the replay's level file");

    std::uint64_t hash = 14695981039346656037ull;
    char byte;
    while (source.get(byte))
        hash = (hash ^ static_cast<unsigned char>(byte)) * 1099511628211ull;
    if (!source.eof())
        throw std::runtime_error("Cannot read the replay's level file");
    return hash;
}


bool Valid_Embedded_Source_Name(const std::string& name)
{
    return !name.empty() && name != "." && name != ".." &&
        name.find_first_of("/\\\\") == std::string::npos && name.find('\0') == std::string::npos &&
        !utf8_to_path(name).has_root_path();
}

std::string Embedded_Source_Name(const boost::filesystem::path& filename)
{
    auto name = path_to_utf8(filename.filename());
    if (!Valid_Embedded_Source_Name(name))
        throw ReplayLevelError("Cannot embed this filename in a replay: " + name);
    return name;
}

ReplaySource Read_Embedded_Source(std::istream& input, std::uint64_t expected_hash,
                                 std::size_t limit = embedded_level_limit, bool script = false)
{
    std::array<char, 8192> attachment{};
    if (!input.getline(attachment.data(), attachment.size()) || input.eof())
        throw ReplayLevelError("Missing or invalid embedded replay level");

    auto metadata = Replay_Record(attachment.data(), input.gcount());
    std::string marker, encoded_name;
    std::size_t size;
    if (!(metadata >> marker >> encoded_name) || marker != "S" || !Read_Replay_Integer(metadata, size) ||
        (!script && size == 0) ||
        size > limit || !(metadata >> std::ws).eof())
        throw ReplayLevelError("Missing or invalid embedded replay level");

    const auto name = Glib::Base64::decode(encoded_name);
    if (!Valid_Embedded_Source_Name(name) || Glib::Base64::encode(name) != encoded_name)
        throw ReplayLevelError("Invalid embedded replay level name");
    const auto basename = utf8_to_path(name);

    std::string source(size, '\0');
    if (!input.read(source.data(), size) || input.get() != '\n' || Level_Source_Hash(source) != expected_hash)
        throw ReplayLevelError(script ? "Embedded replay script checksum mismatch"
                                      : "Embedded replay level checksum mismatch");

    return {basename, std::move(source)};
}

std::uint64_t Read_Level_Checksum(std::istream& input, const std::string& filename,
                                  const char* kind = "L")
{
    std::array<char, 32> line{};
    if (!input.getline(line.data(), line.size()) || input.eof())
        throw ReplayLevelError("Missing or invalid replay checksum for level: " + filename);

    auto parser = Replay_Record(line.data(), input.gcount());
    std::string record;
    std::uint64_t expected;
    if (!(parser >> record) || record != kind || !Read_Replay_Integer(parser, expected) || !(parser >> std::ws).eof())
        throw ReplayLevelError("Unexpected level load during replay: " + filename);
    return expected;
}

void Write_Embedded_Source(std::FILE* output, const boost::filesystem::path& filename, const std::string& source)
{
    const auto name = Glib::Base64::encode(Embedded_Source_Name(filename));
    if (std::fprintf(output, "S %s %zu\n", name.c_str(), source.size()) < 0 ||
        std::fwrite(source.data(), 1, source.size(), output) != source.size() ||
        std::fputc('\n', output) == EOF)
        throw ReplayLevelError("Cannot write the replay's embedded source");
}

std::vector<boost::filesystem::path> Script_Files(const boost::filesystem::path& directory)
{
    std::vector<boost::filesystem::path> files;
    for (const auto& entry : boost::filesystem::directory_iterator(directory)) {
        if (entry.path().extension() == ".rb" && boost::filesystem::is_regular_file(entry))
            files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    return files;
}

std::vector<ReplaySource> Read_Script_Library(std::istream& input)
{
    std::array<char, 32> line{};
    if (!input.getline(line.data(), line.size()) || input.eof())
        throw ReplayLevelError("Missing or invalid replay script library");
    auto parser = Replay_Record(line.data(), input.gcount());
    std::string tag;
    std::size_t count;
    if (!(parser >> tag) || tag != "R" || !Read_Replay_Integer(parser, count) ||
        count > script_count_limit || !(parser >> std::ws).eof())
        throw ReplayLevelError("Missing or invalid replay script library");

    std::vector<ReplaySource> scripts;
    std::size_t remaining = embedded_script_limit;
    for (std::size_t index = 0; index < count; ++index) {
        const auto checksum = Read_Level_Checksum(input, "script library", "H");
        auto script = Read_Embedded_Source(input, checksum, remaining, true);
        remaining -= script.source.size();
        scripts.push_back(std::move(script));
    }
    return scripts;
}


} // namespace

LevelReplay& Get_Level_Replay()
{
    static LevelReplay replay;
    return replay;
}

void LevelReplay::Toggle_Playback_Pause()
{
    m_playback_paused = !m_playback_paused;
    m_pending_steps = 0;
}

void LevelReplay::Pause_After_Frame(std::uint64_t frame)
{
    if (frame == m_frame_count) {
        m_playback_paused = true;
        m_pending_steps = 0;
        m_pause_frame.reset();
    }
    else {
        m_pause_frame = frame;
    }
}

void LevelReplay::Step_Playback(unsigned int frames)
{
    if (m_playback_paused)
        m_pending_steps += std::min(frames, std::numeric_limits<unsigned int>::max() - m_pending_steps);
}

bool LevelReplay::Take_Playback_Step()
{
    if (!m_playback_paused)
        return true;
    if (m_pending_steps == 0)
        return false;
    --m_pending_steps;
    return true;
}

void LevelReplay::Open(const boost::filesystem::path& replay_file, const boost::filesystem::path& level_file, bool playback,
                       std::optional<std::uint32_t> seed)
{
    m_initial_level_file = level_file;
    m_external_initial_level = !level_file.empty();
    m_replay_path = replay_file;
    if (playback) {
        // Playback reads the footer by seeking. Opening a named pipe can block.
        boost::system::error_code status_error;
        if (!boost::filesystem::is_regular_file(replay_file, status_error))
            throw std::runtime_error("Cannot read the replay header");

        m_input.open(std::filesystem::path(replay_file.native()), std::ios::binary);
        m_input.imbue(std::locale::classic());
        std::array<char, 128> line{};
        if (!m_input.getline(line.data(), line.size()) || m_input.eof())
            throw std::runtime_error("Cannot read the replay header");
        auto parser = Replay_Record(line.data(), m_input.gcount());
        std::string header;
        std::uint64_t source_hash;
        unsigned int always_run;
        if (!(parser >> header) || !Read_Replay_Integer(parser, source_hash) ||
            !Read_Replay_Integer(parser, m_seed) || !Read_Replay_Integer(parser, always_run) ||
            (header != replay_header && header != actor_replay_header && header != path_replay_header && header != script_replay_header && header != transition_replay_header && header != initial_level_replay_header && header != dialog_replay_header && header != clock_replay_header && header != seeded_replay_header &&
             header != checksummed_replay_header && header != legacy_replay_header) ||
            always_run > 1)
            throw std::runtime_error("Invalid or unsupported replay header");
        m_has_actor_uids = header == replay_header;
        m_has_actor_controls = m_has_actor_uids || header == actor_replay_header;
        if (m_has_actor_controls || header == path_replay_header) {
            std::uint64_t path_hash;
            if (!Read_Replay_Integer(parser, path_hash))
                throw std::runtime_error("Invalid replay level path identifier");
            m_initial_path_hash = path_hash;
        }
        if (!(parser >> std::ws).eof())
            throw std::runtime_error("Invalid or unsupported replay header");
        m_level_hash = source_hash;
        m_embeds_scripts = m_initial_path_hash.has_value() || header == script_replay_header;
        m_embeds_transitions = m_embeds_scripts || header == transition_replay_header;
        const bool embeds_initial = m_embeds_transitions || header == initial_level_replay_header;
        if (embeds_initial) {
            auto embedded = Read_Embedded_Source(m_input, source_hash);
            if (level_file.empty()) {
                m_initial_level_file = boost::filesystem::absolute(replay_file).parent_path() / embedded.filename;
                m_embedded_initial_level = std::move(embedded.source);
            }
        }
        else if (level_file.empty()) {
            throw std::runtime_error("This replay requires a level file");
        }
        if (m_embeds_scripts)
            m_script_library = Read_Script_Library(m_input);
        if (!level_file.empty() && Level_File_Hash(level_file) != source_hash)
            throw std::runtime_error("The replay was recorded with a different level file");
        m_always_run = always_run != 0;
        m_check_level_loads = header != legacy_replay_header;
        m_presentation_dialogs = embeds_initial || header == dialog_replay_header;
        m_script_clock = m_presentation_dialogs || header == clock_replay_header;
        m_require_end = m_script_clock || header == seeded_replay_header;
        if (m_require_end)
            Check_Replay_Footer(m_input);
    }
    else {
        if (boost::filesystem::exists(replay_file))
            throw std::runtime_error("The replay output file already exists");
        Embedded_Source_Name(level_file);
        m_level_hash = Level_File_Hash(level_file);
        m_embeds_scripts = true;
        m_seed = seed ? *seed : static_cast<std::uint32_t>(std::time(nullptr));
    }
    m_playing = playback;
    m_enabled = true;
}

LevelReplay LevelReplay::Restarted() const
{
    // Embedded source bytes are released after loading, so remember how the
    // stream was opened when deciding whether to reuse the external path.
    LevelReplay restarted;
    restarted.Open(m_replay_path, m_external_initial_level ? m_initial_level_file : boost::filesystem::path{}, true);
    return restarted;
}

const std::vector<ReplaySource>* LevelReplay::Embedded_Script_Library()
{
    if (!m_embeds_scripts)
        return nullptr;
    if (!m_script_library) {
        std::vector<ReplaySource> scripts;
        std::size_t remaining = embedded_script_limit;
        const auto capture = [&](const boost::filesystem::path& directory) {
            for (const auto& file : Script_Files(directory)) {
                if (scripts.size() == script_count_limit)
                    throw ReplayLevelError("Too many scripts in the replay library");

                boost::filesystem::ifstream input(file, std::ios::binary | std::ios::ate);
                const auto length = input.tellg();
                if (length < 0 || static_cast<std::size_t>(length) > remaining)
                    throw ReplayLevelError("Cannot embed replay script: " + path_to_utf8(file));
                std::string source(static_cast<std::size_t>(length), '\0');
                input.seekg(0);
                if (!input.read(source.data(), source.size()))
                    throw ReplayLevelError("Cannot read replay script: " + path_to_utf8(file));
                remaining -= source.size();
                scripts.push_back({file.filename(), std::move(source)});
            }
        };
        capture(pResource_Manager->Get_Game_Scripting_Directory());
        std::vector<boost::filesystem::path> packs;
        for (const auto& entry : boost::filesystem::directory_iterator(pResource_Manager->Get_User_Scripting_Directory())) {
            if (boost::filesystem::is_directory(entry))
                packs.push_back(entry.path());
        }
        std::sort(packs.begin(), packs.end());
        for (const auto& pack : packs)
            capture(pack);
        m_script_library = std::move(scripts);
    }
    return &*m_script_library;
}

void LevelReplay::Start_Recording()
{
    m_output.reset(Open_Exclusive(m_replay_path));
    if (!m_output) {
        if (errno == EEXIST)
            throw ReplayLevelError("The replay output file already exists");
        throw ReplayLevelError("Cannot open the replay output file");
    }
    const auto path_hash = Replay_Path_Hash(Normalize_Replay_Path(path_to_utf8(m_initial_level_file)));
    if (std::fprintf(m_output.get(), "%s %" PRIu64 " %" PRIu32 " %d %" PRIu64 "\n",
                     replay_header, m_level_hash, m_seed, m_always_run, path_hash) < 0 ||
        std::fflush(m_output.get()) != 0)
        throw ReplayLevelError("Cannot write the replay header");
}

void LevelReplay::Begin_Record_Frame(unsigned int held)
{
    m_recording_frame = true;
    m_recorded.held = held;
    m_recorded.edges.clear();
    m_actor_controls.clear();
}

void LevelReplay::Record_Input(InputIdentifier input, bool pressed, bool notify_script)
{
    if (!m_recording_frame)
        return;
    if (input < first_input || input > last_input || m_recorded.edges.size() >= edge_limit)
        throw ReplayLevelError("Too many inputs or an invalid input in the replay frame");
    m_recorded.edges.push_back({input, pressed, notify_script});
}

unsigned int LevelReplay::Actor_Controls(int uid, unsigned int live)
{
    // Sample additional players in the order the scene updates them.
    if (m_playing) {
        if (!m_playing_actor_frame)
            return 0;
        if (m_actor_control_index == m_actor_controls.size())
            throw ReplayLevelError("Missing additional player controls in the replay frame");
        const auto& input = m_actor_controls[m_actor_control_index++];
        if (m_has_actor_uids && input.uid != uid)
            throw ReplayLevelError("Additional player identity does not match the replay frame");
        return input.held;
    }
    if (m_recording_frame) {
        if (m_actor_controls.size() == actor_limit)
            throw ReplayLevelError("Too many additional player inputs in the replay frame");
        if (uid <= 0)
            throw ReplayLevelError("Cannot record controls for a player without a scene UID");
        m_actor_controls.push_back({uid, live & actor_mask});
    }
    return live;
}

bool LevelReplay::End_Playback_Frame()
{
    if (m_playing_actor_frame && m_actor_control_index != m_actor_controls.size())
        throw ReplayLevelError("Unused additional player controls in the replay frame");
    m_playing_actor_frame = false;
    if (m_pause_frame != m_frame_count)
        return false;

    Pause_After_Frame(m_frame_count);
    return true;
}

void LevelReplay::End_Record_Frame()
{
    m_recording_frame = false;
    std::ostringstream frame;
    frame.imbue(std::locale::classic());
    frame << m_recorded.held << ' ' << m_recorded.edges.size();
    for (const auto& edge : m_recorded.edges)
        frame << ' ' << 4 * edge.input + 2 * edge.pressed + edge.notify_script;
    frame << ' ' << m_actor_controls.size();
    for (const auto& input : m_actor_controls)
        frame << ' ' << input.uid << ' ' << input.held;
    frame << '\n';
    if (std::fputs(frame.str().c_str(), m_output.get()) == EOF)
        throw ReplayLevelError("Cannot write the replay frame");

    // Playback reads the input first, then loads any levels triggered by that step.
    for (const auto& level : m_frame_level_loads) {
        if (std::fprintf(m_output.get(), "L %" PRIu64 "\n", Level_Source_Hash(level.source)) < 0)
            throw ReplayLevelError("Cannot write the replay's level checksum");
        Write_Embedded_Source(m_output.get(), level.filename, level.source);
    }
    m_frame_level_loads.clear();
    if (std::fflush(m_output.get()) != 0)
        throw ReplayLevelError("Cannot write the replay frame");
    ++m_frame_count;
}

void LevelReplay::Discard_Record_Frame()
{
    m_recording_frame = false;
    m_frame_level_loads.clear();
}

bool LevelReplay::Finish_Recording()
{
    if (!m_output)
        return false;
    if (m_recording_frame)
        throw ReplayLevelError("Cannot finish an incomplete replay frame");
    const int written = std::fprintf(m_output.get(), "E %" PRIu64 "\n", m_frame_count);
    const int closed = std::fclose(m_output.release());
    if (written < 0 || closed != 0) {
        Remove_Unfinished_Recording();
        throw ReplayLevelError("Cannot finish writing the replay");
    }
    return true;
}

void LevelReplay::Cancel_Recording()
{
    // An exclusive open must have succeeded before we remove anything.
    if (!m_output)
        return;

    m_output.reset();
    Remove_Unfinished_Recording();
}

void LevelReplay::Remove_Unfinished_Recording()
{
    boost::system::error_code error;
    boost::filesystem::remove(m_replay_path, error);
}

void LevelReplay::Verify_End()
{
    if (!m_require_end) {
        Finish_Video();
        return;
    }

    ReplayFrame extra;
    if (Read_Frame(extra))
        throw ReplayLevelError("The level ended before the replay's final frame");
}

void LevelReplay::Check_Level_Load(const std::string& filename, const std::string& source)
{
    if (!m_enabled || !m_check_level_loads)
        return;

    const std::uint64_t hash = Level_Source_Hash(source);

    if (!m_playing) {
        if (source.empty() || source.size() > embedded_level_limit)
            throw ReplayLevelError("The replay level is too large to embed: " + filename);

        // A failed initial level load must not leave a partial output file.
        const bool initial = !m_output;
        if (initial) {
            if (hash != m_level_hash)
                throw ReplayLevelError("The level changed before replay recording started: " + filename);
            const auto& scripts = *Embedded_Script_Library();
            Start_Recording();
            Write_Embedded_Source(m_output.get(), m_initial_level_file, source);
            if (std::fprintf(m_output.get(), "R %zu\n", scripts.size()) < 0)
                throw ReplayLevelError("Cannot write the replay's script count");
            for (const auto& script : scripts) {
                if (std::fprintf(m_output.get(), "H %" PRIu64 "\n", Level_Source_Hash(script.source)) < 0)
                    throw ReplayLevelError("Cannot write the replay's script checksum");
                Write_Embedded_Source(m_output.get(), script.filename, script.source);
            }
        }

        if (m_recording_frame) {
            m_frame_level_loads.push_back({utf8_to_path(filename), source});
        }
        else {
            if (std::fprintf(m_output.get(), "L %" PRIu64 "\n", hash) < 0)
                throw ReplayLevelError("Cannot write the replay's level checksum");
            if (!initial)
                Write_Embedded_Source(m_output.get(), utf8_to_path(filename), source);
            if (std::fflush(m_output.get()) != 0)
                throw ReplayLevelError("Cannot write the replay's level source");
        }
        return;
    }

    if (Read_Level_Checksum(m_input, filename) != hash)
        throw ReplayLevelError("Level changed since the replay was recorded: " + filename);
    m_initial_level_checked = true;
    m_embedded_initial_level.clear();
}

boost::filesystem::path LevelReplay::Recorded_Level_Path(const std::string& levelname) const
{
    const auto requested = Normalize_Replay_Path(levelname);
    return (requested.is_absolute() ? requested : m_initial_level_file.parent_path() / requested).lexically_normal();
}

bool LevelReplay::Matches_Recorded_Initial_Path(const std::string& levelname) const
{
    // The fingerprint lets a moved replay recognize its original initial level's path.
    return m_initial_path_hash && *m_initial_path_hash == Replay_Path_Hash(Normalize_Replay_Path(levelname));
}

std::optional<ReplaySource> LevelReplay::Read_Embedded_Transition(const std::string& levelname)
{
    if (!Uses_Recorded_Level_Path())
        return std::nullopt;

    const auto hash = Read_Level_Checksum(m_input, levelname);
    auto level = Read_Embedded_Source(m_input, hash);
    const auto requested = Recorded_Level_Path(levelname);
    if (Trim_Filename(level.filename, false, false) != Trim_Filename(requested, false, false))
        throw ReplayLevelError("Unexpected level name in replay: " + levelname);

    level.filename = requested.parent_path() / level.filename;
    return level;
}

bool LevelReplay::Read_Frame(ReplayFrame& frame)
{
    if (m_playback_finished)
        return false;

    // Bound the input buffer before reading from a replay supplied by the user.
    std::array<char, frame_record_buffer_size> line{};
    if (!m_input.getline(line.data(), line.size())) {
        if (m_input.eof() && !m_input.bad() && m_input.gcount() == 0) {
            if (m_require_end)
                throw ReplayLevelError("The replay is missing its end record");
            m_playback_finished = true;
            Finish_Video();
            return false;
        }
        throw ReplayLevelError("Truncated or oversized replay frame");
    }

    // Versions 1 and 2 have no end record. Their last complete frame may
    // end at EOF, where getline has not counted a newline.
    const bool ends_at_eof = m_input.eof();
    if (ends_at_eof && m_require_end)
        throw ReplayLevelError("Truncated or oversized replay frame");
    if (m_check_level_loads && line[0] == 'L')
        throw ReplayLevelError("A level recorded in the replay did not load");
    auto parser = Replay_Record(line.data(), m_input.gcount() + ends_at_eof);
    if (m_require_end && line[0] == 'E') {
        std::uint64_t frames;
        if (!Read_End_Record(parser, frames) || frames != m_frame_count ||
            m_input.peek() != std::char_traits<char>::eof() || m_input.bad())
            throw ReplayLevelError("Invalid replay end record or unexpected data after it");
        m_playback_finished = true;
        Finish_Video();
        return false;
    }

    ReplayFrame parsed;
    std::size_t count;
    if (!Read_Replay_Integer(parser, parsed.held) || !Read_Replay_Integer(parser, count) ||
        (parsed.held & ~valid_mask) != 0 || count > edge_limit)
        throw ReplayLevelError("Invalid replay frame");
    for (std::size_t i = 0; i < count; ++i) {
        unsigned int code;
        if (!Read_Replay_Integer(parser, code) || code / 4 < first_input || code / 4 > last_input)
            throw ReplayLevelError("Invalid replay input");
        parsed.edges.push_back({static_cast<InputIdentifier>(code / 4), (code & 2) != 0, (code & 1) != 0});
    }
    if (m_has_actor_controls) {
        std::size_t actors;
        if (!Read_Replay_Integer(parser, actors) || actors > actor_limit)
            throw ReplayLevelError("Invalid additional player count in the replay frame");
        m_actor_controls.clear();
        for (std::size_t i = 0; i < actors; ++i) {
            ReplayActorInput input;
            if (m_has_actor_uids && (!Read_Replay_Integer(parser, input.uid) || input.uid <= 0))
                throw ReplayLevelError("Invalid additional player identity in the replay frame");
            if (!Read_Replay_Integer(parser, input.held) || (input.held & ~actor_mask) != 0)
                throw ReplayLevelError("Invalid additional player controls in the replay frame");
            m_actor_controls.push_back(input);
        }
        m_actor_control_index = 0;
        m_playing_actor_frame = true;
    }
    if (!(parser >> std::ws).eof())
        throw ReplayLevelError("Unexpected replay input data");
    frame = std::move(parsed);
    ++m_frame_count;
    return true;
}

boost::filesystem::path LevelReplay::Export_Remaining_Video()
{
    auto output = boost::filesystem::path(m_replay_path).concat(".y4m");
    for (unsigned int take = 2; boost::filesystem::exists(boost::filesystem::symlink_status(output)); ++take) {
        output = boost::filesystem::path(m_replay_path).concat("-" + std::to_string(take) + ".y4m");
    }
    Open_Video(output);
    m_playback_paused = false;
    m_pending_steps = 0;
    return m_video_path;
}

void LevelReplay::Open_Video(const boost::filesystem::path& filename, std::optional<std::string> size)
{
    if (!m_playing)
        throw std::runtime_error("Video export requires replay playback");
    if (Exporting_Video())
        throw std::runtime_error("A replay video export is already open");

    std::optional<sf::Vector2u> requested_size;
    if (size) {
        const auto separator = size->find('x');
        const auto* begin = size->data();
        const auto* end = begin + size->size();
        sf::Vector2u requested;
        const auto parse_dimension = [](const char* start, const char* stop, unsigned int& value) {
            const auto result = std::from_chars(start, stop, value);
            return result.ec == std::errc{} && result.ptr == stop && value > 0 && value <= 4096;
        };
        if (separator == std::string::npos ||
            !parse_dimension(begin, begin + separator, requested.x) ||
            !parse_dimension(begin + separator + 1, end, requested.y))
            throw std::runtime_error("Video size must be WIDTHxHEIGHT with dimensions from 1 to 4096");
        requested_size = requested;
    }
    if (filename.empty())
        throw std::runtime_error("Cannot open the replay video");
    const auto output = boost::filesystem::absolute(filename);
    if (!boost::filesystem::is_directory(output.parent_path()))
        throw std::runtime_error("The replay video output directory does not exist");
    if (boost::filesystem::exists(boost::filesystem::symlink_status(output)))
        throw std::runtime_error("The video output file already exists");
    m_video_path = output;
    m_requested_video_size = requested_size;
    m_pause_frame.reset();
}

void LevelReplay::Finish_Video()
{
    if (Exporting_Video() && m_video_width == 0)
        throw ReplayVideoError("The replay has no frames to export");
    if (m_video && std::fclose(m_video.release()) != 0) {
        boost::system::error_code error;
        boost::filesystem::remove(m_video_path, error);
        throw ReplayVideoError("Cannot finish writing the replay video");
    }
}

void LevelReplay::Cancel_Video()
{
    // Only delete an output we created. Another exporter may own this path.
    if (m_video) {
        m_video.reset();
        boost::system::error_code error;
        boost::filesystem::remove(m_video_path, error);
    }
    m_video_path.clear();
    m_requested_video_size.reset();
    m_video_width = 0;
    m_video_height = 0;
    m_video_frame_pending = false;
    m_playback_paused = true;
    m_pending_steps = 0;
}

void LevelReplay::Write_Video_Frame(unsigned int width, unsigned int height, const std::uint8_t* bottom_up_rgb)
{
    m_video_frame_pending = false;
    if (width == 0 || height == 0)
        throw ReplayVideoError("Cannot export an empty replay frame");
    if (m_video_width == 0) {
        if (m_requested_video_size && *m_requested_video_size != sf::Vector2u(width, height))
            throw ReplayVideoError("The window could not provide the requested replay video size");
        // A failed level load or an invalid first frame leaves no video file.
        // Create the file exclusively so a concurrent export cannot truncate it.
        m_video.reset(Open_Exclusive(m_video_path));
        if (!m_video) {
            if (errno == EEXIST)
                throw ReplayVideoError("The video output file already exists");
            throw ReplayVideoError("Cannot open the replay video");
        }
        m_video_width = width;
        m_video_height = height;
        if (std::fprintf(m_video.get(), "YUV4MPEG2 W%u H%u F%d:1 Ip A1:1 C444 XCOLORRANGE=LIMITED\n",
                         width, height, speedfactor_fps) < 0)
            throw ReplayVideoError("Cannot write the replay video");
    }
    else if (width != m_video_width || height != m_video_height) {
        throw ReplayVideoError("Window size changed during replay video export");
    }

    // YUV4MPEG2 stores top-down planar Y, Cb and Cr. OpenGL returns bottom-up interleaved RGB.
    const std::size_t pixels = static_cast<std::size_t>(width) * height;
    std::vector<std::uint8_t> planes(3 * pixels);
    for (unsigned int y = 0; y < height; ++y) {
        const auto* row = bottom_up_rgb + static_cast<std::size_t>(height - 1 - y) * width * 3;
        for (unsigned int x = 0; x < width; ++x) {
            const std::size_t index = static_cast<std::size_t>(y) * width + x;
            const int red = *row++;
            const int green = *row++;
            const int blue = *row++;
            planes[index] = (66 * red + 129 * green + 25 * blue + 128) / 256 + 16;
            planes[pixels + index] = (-38 * red - 74 * green + 112 * blue + 32896) / 256;
            planes[2 * pixels + index] = (112 * red - 94 * green - 18 * blue + 32896) / 256;
        }
    }

    if (std::fputs("FRAME\n", m_video.get()) == EOF ||
        std::fwrite(planes.data(), 1, planes.size(), m_video.get()) != planes.size())
        throw ReplayVideoError("Cannot write the replay video");
}

} // namespace TSC
