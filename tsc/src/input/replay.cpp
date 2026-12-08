#include "replay.hpp"

#include <boost/filesystem/operations.hpp>
#include <glibmm/base64.h>
#include "../core/property_helper.hpp"
#include "../core/filesystem/filesystem.hpp"
#include <array>
#include <charconv>
#include <ctime>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

namespace TSC {
namespace {

constexpr char replay_header[] = "TSC-LEVEL-REPLAY-7";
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
constexpr std::size_t embedded_level_limit = 32 * 1024 * 1024;

// getline counts the newline in gcount(). Keep all bytes before it so
// embedded nulls cannot hide trailing data from the record parser.
std::istringstream Replay_Record(const char* line, std::streamsize count)
{
    std::istringstream parser(std::string(line, static_cast<std::size_t>(count - 1)));
    parser.imbue(std::locale::classic());
    return parser;
}

std::uint64_t Level_Source_Hash(const std::string& source)
{
    std::uint64_t hash = 14695981039346656037ull;
    for (const unsigned char byte : source)
        hash = (hash ^ byte) * 1099511628211ull;
    return hash;
}

std::uint64_t Level_File_Hash(const boost::filesystem::path& level_file)
{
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


ReplayLevelSource Read_Embedded_Level(boost::filesystem::ifstream& input, std::uint64_t expected_hash)
{
    std::array<char, 8192> attachment{};
    if (!input.getline(attachment.data(), attachment.size()) || input.eof())
        throw ReplayLevelError("Missing or invalid embedded replay level");

    auto metadata = Replay_Record(attachment.data(), input.gcount());
    std::string marker, encoded_name;
    std::size_t size;
    if (!(metadata >> marker >> encoded_name >> size) || marker != "S" || size == 0 ||
        size > embedded_level_limit || !(metadata >> std::ws).eof())
        throw ReplayLevelError("Missing or invalid embedded replay level");

    const auto name = Glib::Base64::decode(encoded_name);
    if (name.empty() || name == "." || name == ".." ||
        name.find_first_of("/\\") != std::string::npos || name.find('\0') != std::string::npos ||
        Glib::Base64::encode(name) != encoded_name)
        throw ReplayLevelError("Invalid embedded replay level name");
    const auto basename = utf8_to_path(name);
    if (basename.has_root_path())
        throw ReplayLevelError("Invalid embedded replay level name");

    std::string source(size, '\0');
    if (!input.read(source.data(), size) || input.get() != '\n' || Level_Source_Hash(source) != expected_hash)
        throw ReplayLevelError("Embedded replay level checksum mismatch");

    return {basename, std::move(source)};
}

std::uint64_t Read_Level_Checksum(boost::filesystem::ifstream& input, const std::string& filename)
{
    std::array<char, 32> line{};
    if (!input.getline(line.data(), line.size()) || input.eof())
        throw ReplayLevelError("Missing or invalid replay checksum for level: " + filename);

    auto parser = Replay_Record(line.data(), input.gcount());
    std::string record;
    std::uint64_t expected;
    if (!(parser >> record >> expected) || record != "L" || !(parser >> std::ws).eof())
        throw ReplayLevelError("Unexpected level load during replay: " + filename);
    return expected;
}

void Write_Embedded_Level(boost::filesystem::ofstream& output, const boost::filesystem::path& filename, const std::string& source)
{
    output << "S " << Glib::Base64::encode(path_to_utf8(filename.filename())) << ' '
           << source.size() << '\n';
    output.write(source.data(), source.size());
    output.put('\n');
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

void LevelReplay::Step_Playback()
{
    if (m_playback_paused)
        ++m_pending_steps;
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
    if (playback) {
        m_input.open(replay_file, std::ios::binary);
        m_input.imbue(std::locale::classic());
        std::array<char, 128> line{};
        if (!m_input.getline(line.data(), line.size()) || m_input.eof())
            throw std::runtime_error("Cannot read the replay header");
        auto parser = Replay_Record(line.data(), m_input.gcount());
        std::string header;
        std::uint64_t source_hash;
        unsigned int always_run;
        if (!(parser >> header >> source_hash >> m_seed >> always_run) ||
            (header != replay_header && header != initial_level_replay_header && header != dialog_replay_header && header != clock_replay_header && header != seeded_replay_header &&
             header != checksummed_replay_header && header != legacy_replay_header) ||
            always_run > 1 || !(parser >> std::ws).eof())
            throw std::runtime_error("Invalid or unsupported replay header");
        m_level_hash = source_hash;
        if (header == replay_header || header == initial_level_replay_header) {
            auto embedded = Read_Embedded_Level(m_input, source_hash);
            if (level_file.empty()) {
                m_initial_level_file = boost::filesystem::absolute(replay_file).parent_path() / embedded.filename;
                m_embedded_initial_level = std::move(embedded.source);
            }
        }
        else if (level_file.empty()) {
            throw std::runtime_error("This replay requires a level file");
        }
        if (!level_file.empty() && Level_File_Hash(level_file) != source_hash)
            throw std::runtime_error("The replay was recorded with a different level file");
        m_always_run = always_run != 0;
        m_embeds_transitions = header == replay_header;
        m_check_level_loads = header != legacy_replay_header;
        m_require_end = header == replay_header || header == initial_level_replay_header || header == dialog_replay_header || header == clock_replay_header || header == seeded_replay_header;
        m_script_clock = header == replay_header || header == initial_level_replay_header || header == dialog_replay_header || header == clock_replay_header;
        m_presentation_dialogs = header == replay_header || header == initial_level_replay_header || header == dialog_replay_header;
    }
    else {
        if (boost::filesystem::exists(replay_file))
            throw std::runtime_error("The replay output file already exists");
        m_level_hash = Level_File_Hash(level_file);
        m_recording_path = replay_file;
        m_seed = seed ? *seed : static_cast<std::uint32_t>(std::time(nullptr));
    }
    m_playing = playback;
    m_enabled = true;
}

void LevelReplay::Start_Recording()
{
    boost::system::error_code error;
    if (boost::filesystem::exists(boost::filesystem::symlink_status(m_recording_path, error)))
        throw ReplayLevelError("The replay output file already exists");
    if (error && error != boost::system::errc::no_such_file_or_directory)
        throw ReplayLevelError("Cannot check the replay output file");
    m_output.open(m_recording_path, std::ios::binary);
    if (!m_output)
        throw ReplayLevelError("Cannot open the replay output file");
    m_output.imbue(std::locale::classic());
    m_output << replay_header << ' ' << m_level_hash << ' ' << m_seed << ' ' << m_always_run << '\n';
    if (!m_output.flush())
        throw ReplayLevelError("Cannot write the replay header");
}

void LevelReplay::Begin_Record_Frame(unsigned int held)
{
    m_recording_frame = true;
    m_recorded.held = held;
    m_recorded.edges.clear();
}

void LevelReplay::Record_Input(InputIdentifier input, bool pressed, bool notify_script)
{
    if (!m_recording_frame)
        return;
    if (input < first_input || input > last_input || m_recorded.edges.size() >= edge_limit)
        throw std::runtime_error("Too many inputs or an invalid input in the replay frame");
    m_recorded.edges.push_back({input, pressed, notify_script});
}

void LevelReplay::End_Record_Frame()
{
    m_recording_frame = false;
    m_output << m_recorded.held << ' ' << m_recorded.edges.size();
    for (const auto& edge : m_recorded.edges)
        m_output << ' ' << 4 * edge.input + 2 * edge.pressed + edge.notify_script;
    m_output << '\n';
    // Playback reads the input first, then loads any levels triggered by that step.
    for (const auto& level : m_frame_level_loads) {
        m_output << "L " << Level_Source_Hash(level.source) << '\n';
        Write_Embedded_Level(m_output, level.filename, level.source);
    }
    m_frame_level_loads.clear();
    m_output.flush();
    if (!m_output)
        throw std::runtime_error("Cannot write the replay frame");
    ++m_frame_count;
}

void LevelReplay::Finish_Recording()
{
    if (!m_output.is_open())
        return;
    if (m_recording_frame)
        throw ReplayLevelError("Cannot finish an incomplete replay frame");
    m_output << "E " << m_frame_count << '\n';
    m_output.close();
    if (!m_output)
        throw ReplayLevelError("Cannot finish writing the replay");
}

void LevelReplay::Verify_End()
{
    if (!m_require_end)
        return;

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
        const bool initial = !m_output.is_open();
        if (initial) {
            if (hash != m_level_hash)
                throw ReplayLevelError("The level changed before replay recording started: " + filename);
            Start_Recording();
            Write_Embedded_Level(m_output, m_initial_level_file, source);
        }

        if (m_recording_frame) {
            m_frame_level_loads.push_back({utf8_to_path(filename), source});
        }
        else {
            m_output << "L " << hash << '\n';
            if (!initial)
                Write_Embedded_Level(m_output, utf8_to_path(filename), source);
            if (!m_output.flush())
                throw ReplayLevelError("Cannot write the replay's level source");
        }
        return;
    }

    if (Read_Level_Checksum(m_input, filename) != hash)
        throw ReplayLevelError("Level changed since the replay was recorded: " + filename);
    m_initial_level_checked = true;
    m_embedded_initial_level.clear();
}

std::optional<ReplayLevelSource> LevelReplay::Read_Embedded_Transition(const std::string& levelname)
{
    if (!Plays_Embedded_Transitions() || !m_initial_level_checked)
        return std::nullopt;

    const auto hash = Read_Level_Checksum(m_input, levelname);
    auto level = Read_Embedded_Level(m_input, hash);
    const auto requested = utf8_to_path(levelname);
    if (Trim_Filename(level.filename, false, false) != Trim_Filename(requested, false, false))
        throw ReplayLevelError("Unexpected level name in replay: " + levelname);

    const auto directory = requested.is_absolute() ? requested.parent_path() : m_initial_level_file.parent_path();
    level.filename = directory / level.filename;
    return level;
}

bool LevelReplay::Read_Frame(ReplayFrame& frame)
{
    if (m_playback_finished)
        return false;

    // Bound the input buffer before reading from a replay supplied by the user.
    std::array<char, 5 * edge_limit + 32> line{};
    if (!m_input.getline(line.data(), line.size()) || m_input.eof()) {
        if (m_input.eof() && !m_input.bad() && m_input.gcount() == 0) {
            if (m_require_end)
                throw ReplayLevelError("The replay is missing its end record");
            if (m_video.is_open() && !m_video.flush())
                throw ReplayLevelError("Cannot finish writing the replay video");
            m_playback_finished = true;
            return false;
        }
        throw ReplayLevelError("Truncated or oversized replay frame");
    }

    if (m_check_level_loads && line[0] == 'L')
        throw ReplayLevelError("A level recorded in the replay did not load");
    auto parser = Replay_Record(line.data(), m_input.gcount());
    if (m_require_end && line[0] == 'E') {
        std::string record;
        std::uint64_t frames;
        if (!(parser >> record >> frames) || record != "E" || frames != m_frame_count ||
            !(parser >> std::ws).eof() || m_input.peek() != std::char_traits<char>::eof() || m_input.bad())
            throw ReplayLevelError("Invalid replay end record or unexpected data after it");
        if (m_video.is_open() && !m_video.flush())
            throw ReplayLevelError("Cannot finish writing the replay video");
        m_playback_finished = true;
        return false;
    }

    ReplayFrame parsed;
    std::size_t count;
    if (!(parser >> parsed.held >> count) || (parsed.held & ~valid_mask) != 0 || count > edge_limit)
        throw ReplayLevelError("Invalid replay frame");
    for (std::size_t i = 0; i < count; ++i) {
        unsigned int code;
        if (!(parser >> code) || code / 4 < first_input || code / 4 > last_input)
            throw ReplayLevelError("Invalid replay input");
        parsed.edges.push_back({static_cast<InputIdentifier>(code / 4), (code & 2) != 0, (code & 1) != 0});
    }
    if (!(parser >> std::ws).eof())
        throw ReplayLevelError("Unexpected replay input data");
    frame = std::move(parsed);
    ++m_frame_count;
    return true;
}

void LevelReplay::Open_Video(const boost::filesystem::path& filename, std::optional<std::string> size)
{
    if (!m_playing)
        throw std::runtime_error("Video export requires replay playback");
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
        m_requested_video_size = requested;
    }
    if (filename.empty())
        throw std::runtime_error("Cannot open the replay video");
    if (boost::filesystem::exists(boost::filesystem::symlink_status(filename)))
        throw std::runtime_error("The video output file already exists");
    m_video_path = boost::filesystem::absolute(filename);
}

void LevelReplay::Write_Video_Frame(unsigned int width, unsigned int height, const std::uint8_t* bottom_up_rgb)
{
    m_video_frame_pending = false;
    if (width == 0 || height == 0)
        throw ReplayLevelError("Cannot export an empty replay frame");
    if (m_video_width == 0) {
        if (m_requested_video_size && *m_requested_video_size != sf::Vector2u(width, height))
            throw ReplayLevelError("The window could not provide the requested replay video size");
        // A failed level load or an invalid first frame leaves no video file.
        boost::system::error_code error;
        if (boost::filesystem::exists(boost::filesystem::symlink_status(m_video_path, error)))
            throw ReplayLevelError("The video output file already exists");
        if (error && error != boost::system::errc::no_such_file_or_directory)
            throw ReplayLevelError("Cannot check the replay video output file");
        m_video.open(m_video_path, std::ios::binary);
        if (!m_video)
            throw ReplayLevelError("Cannot open the replay video");
        m_video.imbue(std::locale::classic());
        m_video_width = width;
        m_video_height = height;
        m_video << "YUV4MPEG2 W" << width << " H" << height << " F" << speedfactor_fps
                << ":1 Ip A1:1 C444 XCOLORRANGE=LIMITED\n";
    }
    else if (width != m_video_width || height != m_video_height) {
        throw ReplayLevelError("Window size changed during replay video export");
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

    m_video << "FRAME\n";
    m_video.write(reinterpret_cast<const char*>(planes.data()), static_cast<std::streamsize>(planes.size()));
    if (!m_video)
        throw ReplayLevelError("Cannot write the replay video");
}

} // namespace TSC
