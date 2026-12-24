/***************************************************************************
 * main.cpp  -  main routines and initialization
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/
/*
   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "../gui/network_window.hpp"
#include <cerrno>
#include <charconv>

#include "math/random.hpp"
#include "string_format.hpp"
#include "../core/global_basic.hpp"
#include "../core/game_core.hpp"
#include "../core/main.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../level/level_loader.hpp"
#include "../level/level.hpp"
#include "../scene/scene.hpp"
#include "../gui/menu.hpp"
#include "../core/framerate.hpp"
#include "../user/preferences.hpp"
#include "../audio/sound_manager.hpp"
#include "../audio/audio.hpp"
#include "sprite_manager.hpp"
#include "../level/level_settings.hpp"
#include "../level/level_editor.hpp"
#include "../overworld/world_editor.hpp"
#include "../input/replay.hpp"
#include "../input/joystick.hpp"
#include "../overworld/world_manager.hpp"
#include "../overworld/overworld.hpp"
#include "../campaign/campaign_manager.hpp"
#include "../input/mouse.hpp"
#include "../user/savegame/save.hpp"
#include "../input/keyboard.hpp"
#include "../video/animation.hpp"
#include "../video/renderer.hpp"
#include "../video/loading_screen.hpp"
#include "../video/img_settings.hpp"
#include "../video/img_manager.hpp"
#include "../core/i18n.hpp"
#include "../gui/generic.hpp"
#include "../gui/game_console.hpp"
#include "../gui/debug_window.hpp"

using namespace std;

// TSC namespace is set later to exclude main() from it
using namespace TSC;

namespace {

bool menu_replay_active = false;
bool replay_level_seen = false;
bool replay_reset_pending = false;
bool replay_show_inputs = false;
std::size_t replay_input_slot = 0;
ReplayFrame replay_inspected_frame;

const char* Replay_Input_Label(InputIdentifier input)
{
    switch (input) {
    case INP_UP: return _("Up");
    case INP_DOWN: return _("Down");
    case INP_LEFT: return _("Left");
    case INP_RIGHT: return _("Right");
    case INP_JUMP: return _("Jump");
    case INP_SHOOT: return _("Shoot");
    case INP_ACTION: return _("Action");
    case INP_ITEM: return _("Item");
    case INP_EXIT: return _("Exit");
    case INP_FLASHLIGHT: return _("Flashlight");
    default: return "";
    }
}


std::string Replay_Duration(std::uint64_t frame)
{
    const auto seconds = frame / speedfactor_fps;
    const auto millis = frame % speedfactor_fps * 1000 / speedfactor_fps;
    return string_format("%llu:%02llu.%03llu", static_cast<unsigned long long>(seconds / 60),
        static_cast<unsigned long long>(seconds % 60), static_cast<unsigned long long>(millis));
}

void Update_Replay_Window_Title()
{
    const auto& replay = Get_Level_Replay();
    const auto frame = replay.Frame_Count();
    auto title = string_format(_("Replay - Frame %llu (%s)"),
        static_cast<unsigned long long>(frame), Replay_Duration(frame).c_str());
    if (replay_show_inputs) {
        const auto& additional = replay.Additional_Player_Inputs();
        if (replay_input_slot > additional.size())
            replay_input_slot = 0;
        const auto held_mask = replay_input_slot == 0 ? replay_inspected_frame.held : additional[replay_input_slot - 1].held;
        if (replay_input_slot != 0)
            title += string_format(_(" | Additional input %zu"), replay_input_slot);

        std::string held;
        for (int input = INP_UP; input <= INP_FLASHLIGHT; ++input) {
            if (held_mask & (1u << input)) {
                if (!held.empty())
                    held += " ";
                held += Replay_Input_Label(static_cast<InputIdentifier>(input));
            }
        }
        title += string_format(_(" | Held: %s"), held.empty() ? _("None") : held.c_str());
        if (replay_input_slot == 0 && !replay_inspected_frame.edges.empty()) {
            std::string changes;
            for (const auto& edge : replay_inspected_frame.edges) {
                if (!changes.empty())
                    changes += " ";
                changes += edge.pressed ? '+' : '-';
                changes += Replay_Input_Label(edge.input);
            }
            title += string_format(_(" | Changes: %s"), changes.c_str());
        }
    }
    pVideo->Set_Window_Title(title);
}

void Check_Saved_Level_Snapshot(const SaveLevel& level)
{
    const auto& snapshot = level.Get_Snapshot();
    if (!snapshot)
        return;

    const auto source = LevelLoader::Parse_Source(utf8_to_path(snapshot->filename), snapshot->xml);
    const auto check_tag = [&](int tag) {
        // Authored keys count the parsed top-level tags from one.
        if (tag <= 0 || static_cast<std::size_t>(tag) > source.tags.size() ||
            !LevelLoader::Is_Object_Tag(source.tags[tag - 1].name))
            throw InvalidLevelError("Unknown authored object tag " + int_to_string(tag) +
                                    " in " + snapshot->filename);
    };
    for (const auto& key : level.m_removed_authored_objects)
        check_tag(key.first);
    for (const auto& state : level.m_level_objects) {
        if (const auto tag = state->Read_Int("authored_tag"))
            check_tag(*tag);
    }
}

void Write_Upgraded_Level(const boost::filesystem::path& input, const boost::filesystem::path& directory)
{
    const auto xml = LevelLoader::Upgrade_Level_XML(input);
    auto basename = input.filename();
    basename.replace_extension(".tsclvl");
    const auto output = directory / basename;
    auto* stream = Open_Exclusive(output);
    if (!stream) {
        const auto error = errno;
        const auto reason = error == EEXIST ? "Output already exists: " : "Cannot create output: ";
        throw std::runtime_error(reason + path_to_utf8(output));
    }

    const auto written = std::fwrite(xml.data(), 1, xml.size(), stream);
    const auto closed = std::fclose(stream);
    if (written != xml.size() || closed != 0) {
        boost::system::error_code cleanup_error;
        boost::filesystem::remove(output, cleanup_error);
        throw std::runtime_error("Cannot write output: " + path_to_utf8(output));
    }
    cout << path_to_utf8(input) << " -> " << path_to_utf8(output) << endl;
}

void Clear_Replay_Game_Actions()
{
    Game_Action_Data_Start = {};
    Game_Action_Data_Middle = {};
    Game_Action_Data_End = {};
    Game_Action_Level_Exit.reset();
}

void Queue_Paused_Replay(LevelReplay replay, std::uint64_t frame = 0)
{
    replay.Pause_After_Frame(frame);
    Get_Level_Replay() = std::move(replay);
    replay_level_seen = false;
    replay_reset_pending = true;
    replay_input_slot = 0;
    replay_inspected_frame = {};
    Clear_Replay_Game_Actions();
    Game_Action = GA_ENTER_LEVEL;
    Game_Mode_Type = MODE_TYPE_LEVEL_CUSTOM;
    Game_Action_Data_Middle.add("reset_save", "1");
    Game_Action_Data_Middle.add("unload_menu", "1");
    Game_Action_Data_Middle.add("load_level", path_to_utf8(Get_Level_Replay().Initial_Level_File()));
}

void Return_From_Menu_Replay(const std::string& result = {})
{
    menu_replay_active = false;
    replay_level_seen = false;
    replay_reset_pending = false;
    replay_show_inputs = false;
    replay_inspected_frame = {};
    Get_Level_Replay().Cancel_Video();
    Get_Level_Replay() = LevelReplay{};
    pVideo->Set_Window_Title(CAPTION);
    pFramerate->Set_Fixed_Speedfacor(0.0f);
    pLevel_Player->Set_Replay_Control_Mask(std::nullopt);
    Clear_Replay_Game_Actions();
    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_MAIN));
    if (!result.empty())
        Game_Action_Data_Middle.add("replay_result", result);
}

void Finish_Replay_Playback()
{
    const auto& replay = Get_Level_Replay();
    const auto frames = replay.Frame_Count();
    const auto time = Replay_Duration(frames);
    if (menu_replay_active) {
        Return_From_Menu_Replay(string_format(_("Replay duration %s (%llu frames)"),
            time.c_str(), static_cast<unsigned long long>(frames)));
    }
    else {
        if (const auto pending_pause = replay.Pending_Pause_Frame())
            std::cout << "Replay ended before requested pause at frame " << *pending_pause << std::endl;
        std::cout << "Played " << frames << " frames (" << time << ")" << std::endl;
        game_exit = true;
    }
}

} // namespace

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

int main(int argc, char** argv)
{
    // convert arguments to a vector string
    vector<std::string> arguments(argv, argv + argc);

    // Check files without creating a graphics context or a player.
    if (argc >= 2 && (arguments[1] == "--check-level" || arguments[1] == "--check-savegame")) {
        const bool check_save = arguments[1] == "--check-savegame";
        if (argc < 3) {
            cerr << arguments[1] << " requires at least one " << (check_save ? "savegame" : "level") << " file" << endl;
            return EXIT_FAILURE;
        }
        int status = EXIT_SUCCESS;
        for (auto iter = arguments.begin() + 2; iter != arguments.end(); ++iter) {
            try {
                const auto filename = utf8_to_path(*iter);
                if (check_save) {
                    const std::unique_ptr<Save> save(Save::Load_From_File(filename));
                    for (const auto* level : save->m_levels)
                        Check_Saved_Level_Snapshot(*level);
                    cout << *iter << ": savegame version " << save->m_version << endl;
                }
                else {
                    const auto source = LevelLoader::Read_Source(filename);
                    cout << *iter << ": engine version " << source.engine_version << endl;
                }
            }
            catch (const std::exception& error) {
                cerr << *iter << ": " << error.what() << endl;
                status = EXIT_FAILURE;
            }
            catch (const Glib::Error& error) {
                cerr << *iter << ": " << error.what() << endl;
                status = EXIT_FAILURE;
            }
        }
        return status;
    }

    if (argc >= 2 && arguments[1] == "--upgrade-level") {
        if (argc != 3) {
            cerr << "--upgrade-level requires one level file" << endl;
            return EXIT_FAILURE;
        }
        try {
            cout << LevelLoader::Upgrade_Level_XML(utf8_to_path(arguments[2])) << std::flush;
            if (!cout) {
                cerr << "Cannot write upgraded level to standard output." << endl;
                return EXIT_FAILURE;
            }
            return EXIT_SUCCESS;
        }
        catch (const std::exception& error) {
            cerr << arguments[2] << ": " << error.what() << endl;
        }
        catch (const Glib::Error& error) {
            cerr << arguments[2] << ": " << error.what() << endl;
        }
        return EXIT_FAILURE;
    }

    if (argc >= 2 && arguments[1] == "--upgrade-levels") {
        if (argc < 4) {
            cerr << "--upgrade-levels requires an output directory and at least one level file" << endl;
            return EXIT_FAILURE;
        }

        const auto output = utf8_to_path(arguments[2]);
        boost::system::error_code error;
        if (!boost::filesystem::is_directory(output, error)) {
            cerr << "The level conversion output directory is unavailable: " << arguments[2] << endl;
            return EXIT_FAILURE;
        }

        int status = EXIT_SUCCESS;
        for (auto iter = arguments.begin() + 3; iter != arguments.end(); ++iter) {
            try {
                Write_Upgraded_Level(utf8_to_path(*iter), output);
            }
            catch (const std::exception& failure) {
                cerr << *iter << ": " << failure.what() << endl;
                status = EXIT_FAILURE;
            }
            catch (const Glib::Error& failure) {
                cerr << *iter << ": " << failure.what() << endl;
                status = EXIT_FAILURE;
            }
        }
        return status;
    }

    auto& replay = Get_Level_Replay();
    const bool playback = argc >= 2 && arguments[1] == "--play-replay";
    const bool recording = argc >= 2 && arguments[1] == "--record-replay";
    if (playback || recording) {
        const bool has_level = argc > 3 &&
            (recording || (arguments[3] != "--video" && arguments[3] != "--paused" && arguments[3] != "--pause-at"));
        const int option = has_level ? 4 : 3;
        const bool has_video_size = argc == option + 4 && arguments[option + 2] == "--video-size";
        const bool export_video = playback && (argc == option + 2 || has_video_size) && arguments[option] == "--video";
        const bool start_paused = playback && argc == option + 1 && arguments[option] == "--paused";
        const bool has_pause_frame = playback && argc == option + 2 && arguments[option] == "--pause-at";
        const bool has_seed = recording && argc == option + 2 && arguments[option] == "--seed";
        if (argc < 3 || (recording && !has_level) || (argc != option && !export_video && !start_paused && !has_pause_frame && !has_seed)) {
            if (playback)
                cerr << "--play-replay FILE [LEVEL] [--paused | --pause-at FRAME | --video FILE.y4m [--video-size WIDTHxHEIGHT]]";
            else
                cerr << "--record-replay FILE LEVEL [--seed UINT32]";
            cerr << endl;
            return EXIT_FAILURE;
        }
        std::optional<std::uint32_t> seed;
        if (has_seed) {
            const auto& text = arguments[option + 1];
            const char* end = text.data() + text.size();
            std::uint32_t value;
            const auto parsed = std::from_chars(text.data(), end, value);
            if (parsed.ec != std::errc{} || parsed.ptr != end) {
                cerr << "Replay seed must be an unsigned 32-bit decimal integer" << endl;
                return EXIT_FAILURE;
            }
            seed = value;
        }
        std::optional<std::uint64_t> pause_frame;
        if (has_pause_frame) {
            const auto& text = arguments[option + 1];
            const char* end = text.data() + text.size();
            std::uint64_t value;
            const auto parsed = std::from_chars(text.data(), end, value);
            if (parsed.ec != std::errc{} || parsed.ptr != end) {
                cerr << "Replay pause frame must be an unsigned 64-bit decimal integer" << endl;
                return EXIT_FAILURE;
            }
            pause_frame = value;
        }
        try {
            const auto filename = has_level ? boost::filesystem::absolute(utf8_to_path(arguments[3]))
                                            : boost::filesystem::path();
            replay.Open(utf8_to_path(arguments[2]), filename, playback, seed);
            if (start_paused || pause_frame)
                replay.Pause_After_Frame(pause_frame.value_or(0));
            if (export_video)
                replay.Open_Video(utf8_to_path(arguments[option + 1]),
                    has_video_size ? std::optional(arguments[option + 3]) : std::nullopt);
        }
        catch (const std::exception& error) {
            cerr << error.what() << endl;
            return EXIT_FAILURE;
        }
    }

    if (argc >= 2 && !replay.Enabled()) {
        for (unsigned int i = 1; i < arguments.size(); i++) {
            // help
            if (arguments[i] == "--help" || arguments[i] == "-h") {
                cout << "Usage: " << arguments[0] << " [OPTIONS]" << endl;
                cout << "Where OPTIONS is one of the following:" << endl;
                cout << "-h, --help\tDisplay this message" << endl;
                cout << "-v, --version\tShow the version of " << CAPTION << endl;
                cout << "-d, --debug\tEnable debug modes with the options : game performance" << endl;
                cout << "-l, --level\tLoad the given level" << endl;
                cout << "    --check-level LEVEL...\tCheck engine compatibility of level files" << endl;
                cout << "    --check-savegame FILE...\tCheck savegame files without starting the game" << endl;
                cout << "    --upgrade-level LEVEL\tWrite upgraded level XML to standard output" << endl;
                cout << "    --upgrade-levels DIRECTORY LEVEL...\tWrite upgraded level files to an existing directory" << endl;
                cout << "-w, --world\tLoad the given world" << endl;
                cout << "    --record-replay FILE LEVEL [--seed UINT32]\tRecord inputs for a custom level" << endl;
                cout << "    --play-replay FILE [LEVEL] [--paused | --pause-at FRAME | --video FILE.y4m [--video-size WIDTHxHEIGHT]]\tPlay a replay, optionally overriding the embedded level or exporting video" << endl;
                cout << "      Space pauses or resumes. While paused, Right and Left step one frame, and Page Up/Down step one second" << endl;
                cout << "      Home restarts paused at frame zero, V exports the remaining frames to FILE.y4m" << endl;
                cout << "      I shows windowed input details, Tab cycles the recorded player inputs" << endl;
                cout << "    --print-paths\tShow where the game looks for its files, and exit" << endl;
                return EXIT_SUCCESS;
            }
            // version
            else if (arguments[i] == "--version" || arguments[i] == "-v") {
                std::cout << "This is " << CAPTION << " version " << TSC_VERSION_MAJOR << "." << TSC_VERSION_MINOR << "." << TSC_VERSION_PATCH;
#ifdef TSC_VERSION_POSTFIX
                std::cout << "-" << TSC_VERSION_POSTFIX << "." << std::endl;
                std::cout << " --- This is a DEVELOPMENT built! It may eat your hamster! ---" << std::endl;
#else
                std::cout << "." << std::endl;
#endif
#ifdef TSC_VERSION_GIT
                std::cout << "It was compiled from commit " << TSC_VERSION_GIT << "." << std::endl;
#endif
                return EXIT_SUCCESS;
            }
            // where the game looks for its files
            else if (arguments[i] == "--print-paths") {
                // Only the path logic runs here: no window, no OpenGL, no
                // sound, so this works over ssh and in a CI container. It is
                // the answer to "why does it not start" - and it EXITS
                // NONZERO when the game data is not where TSC will look for
                // it, which is what the packaging jobs check a built AppImage
                // with before it is published.
                ResourceManager paths;

                boost::filesystem::path datadir = paths.Get_Game_Data_Directory();

                cout << "Game data directory: " << path_to_utf8(datadir) << endl;
                cout << "Translation directory: " << path_to_utf8(paths.Get_Game_Translation_Directory()) << endl;
                cout << "User data directory: " << path_to_utf8(paths.Get_User_Data_Directory()) << endl;
                cout << "Preferences file:    " << path_to_utf8(paths.Get_Preferences_File()) << endl;

                if (!boost::filesystem::is_directory(datadir)) {
                    cerr << "Error: the game data directory does not exist." << endl;
                    return EXIT_FAILURE;
                }
                // A scheme alone is insufficient if menu data or the default font is missing.
                const auto layouts = paths.Get_Gui_Layout_Directory();
                const auto fonts = paths.Get_Gui_Font_Directory();
                const auto images = paths.Get_Gui_Imageset_Directory();
                bool complete = true;
                for (const auto& file : {
                         paths.Get_Gui_Scheme_Directory() / "TSCLook256.scheme",
                         paths.Get_Gui_LookNFeel_Directory() / "TSCLook256.looknfeel",
                         images / "TSCLook256.imageset",
                         images / "TSCLook512.png",
                         fonts / "Ubuntu-Regular.font",
                         fonts / "Ubuntu-R.ttf",
                         layouts / "menu/main.layout",
                         layouts / "menu/savegame.layout",
                         layouts / "menu/options_main.layout",
                         layouts / "menu/tab_game.layout",
                         layouts / "menu/tab_language.layout",
                         layouts / "menu/tab_video.layout",
                         layouts / "menu/tab_audio.layout",
                         layouts / "menu/tab_keyboard.layout",
                         layouts / "menu/tab_joystick.layout",
                         layouts / "menu/tab_editor.layout"}) {
                    boost::system::error_code error;
                    if (!boost::filesystem::is_regular_file(file, error) ||
                        boost::filesystem::ifstream(file, std::ios::binary).peek() == std::char_traits<char>::eof()) {
                        cerr << "Error: required GUI resource is missing, empty, or unreadable: "
                             << path_to_utf8(file) << endl;
                        complete = false;
                    }
                }
                if (!complete)
                    return EXIT_FAILURE;

                cout << "The game data is in place." << endl;
                return EXIT_SUCCESS;
            }
            // debug
            else if (arguments[i] == "--debug" || arguments[i] == "-d") {
                // no value
                if (i + 1 >= arguments.size()) {
                    cerr << arguments[i] << " requires a value" << endl;
                    return EXIT_FAILURE;
                }
                // with value
                else {
                    for (unsigned int option = i + i; i < arguments.size(); i++) {
                        std::string option_str = arguments[option];

                        if (option_str == "game") {
                            game_debug = true;
                        }
                        else if (option_str == "performance") {
                            game_debug_performance = true;
                        }
                        else {
                            cerr << "Unknown debug option " << option_str << endl;
                            return EXIT_FAILURE;
                        }
                    }
                }
            }
            // level loading is handled later
            else if (arguments[i] == "--level" || arguments[i] == "-l") {
                // skip
            }
            // world loading is handled later
            else if (arguments[1] == "--world" || arguments[1] == "-w") {
                // skip
            }
            // unknown argument
            else if (arguments[i].substr(0, 1) == "-") {
                cerr << "Unknown argument " << arguments[i] << endl << "Use -h to list all possible arguments" << endl;
                return EXIT_FAILURE;
            }
        }
    }

    do {
        game_reset = false;
        game_exit = false;

        // initialize everything
        Init_Game();

        if (replay.Enabled()) {
            Seed_Random(replay.Seed());
            pFramerate->Set_Fixed_Speedfacor(1.0f);
            pFramerate->Update();
            if (recording)
                replay.Set_Recording_Always_Run(pPreferences->m_always_run);
            Game_Action = GA_ENTER_LEVEL;
            Game_Mode_Type = MODE_TYPE_LEVEL_CUSTOM;
            Game_Action_Data_Middle.add("load_level", path_to_utf8(replay.Initial_Level_File()));
        }
        // command line level entering
        else if (argc > 2 && (arguments[1] == "--level" || arguments[1] == "-l") && !arguments[2].empty()) {
            Game_Action = GA_ENTER_LEVEL;
            Game_Mode_Type = MODE_TYPE_LEVEL_CUSTOM;
            Game_Action_Data_Middle.add("load_level", arguments[2]);
        }
        // command line world entering
        else if (argc > 2 && (arguments[1] == "--world" || arguments[1] == "-w") && !arguments[2].empty()) {
            Game_Action = GA_ENTER_WORLD;
            Game_Action_Data_Middle.add("enter_world", arguments[2]);
        }
        // enter main menu
        else {
            Game_Action = GA_ENTER_MENU;
            Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_MAIN));
        }

        Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_BLACK));
        Game_Action_Data_Start.add("screen_fadeout_speed", "3");
        Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_BLACK));
        Game_Action_Data_End.add("screen_fadein_speed", "3");

        // game loop
        try {
            while (!game_exit && !game_reset) {
                try {
                    // update
                    Update_Game();
                    // draw
                    Draw_Game();

                    // render
#ifdef TSC_RENDER_THREAD_TEST
                    pVideo->Render(!replay.Exporting_Video());
#else
                    pVideo->Render();
#endif

                    // update speedfactor
                    pFramerate->Update();
                }
                catch (const ReplayVideoError& error) {
                    replay.Cancel_Video();
                    if (!menu_replay_active)
                        throw;
                    Update_Replay_Window_Title();
                    std::cerr << error.what() << std::endl;
                    Draw_Static_Text(error.what(), &orange);
                }
                catch (const ReplayLevelError& error) {
                    replay.Cancel_Video();
                    if (!menu_replay_active)
                        throw;
                    Return_From_Menu_Replay();
                    Draw_Static_Text(error.what(), &orange);
                }
            }
            if (replay.Video_Export_Incomplete()) {
                replay.Cancel_Video();
                if (!menu_replay_active)
                    throw ReplayVideoError("Replay video export interrupted");
            }
            if (recording) {
                if (replay.Frame_Count() == 0 || !replay.Finish_Recording())
                    throw ReplayLevelError("Replay recording stopped before the first frame");
                const auto frames = replay.Frame_Count();
                std::cout << "Recorded " << frames << " frames (" << Replay_Duration(frames) << ")" << std::endl;
            }
        }
        catch (const ReplayLevelError& error) {
            replay.Cancel_Recording();
            std::cerr << error.what() << std::endl;
            Exit_Game();
            return EXIT_FAILURE;
        }
#ifndef _DEBUG
        catch (...) {
            /* Cleanup and exit with non-success status. This is done
             * only in release mode, because the try/catch statement
             * unwinds the stack and confuses GDB. Running GDB's
             * "backtrace" command on an exception re-thrown like this
             * causes it to print the backtrace to the re-throw
             * statement below, which is not useful at all. In debug
             * mode, the original exception needs to terminate the
             * programme so debugging the problem is easier. */
            replay.Cancel_Recording();
            std::cerr << "Uncought exception. You might want to file a bug; see <https://secretchronicles.org/>." << std::endl;
            Exit_Game();
            throw;
        }
#endif

        Exit_Game();

        // A replay belongs to one game session.
        if (replay.Enabled())
            break;

        // reset should start fresh, so reset level and world
        argc = 0;

    } while (game_reset);
    return EXIT_SUCCESS;
}

// namespace is set here to exclude main() from it
namespace TSC {

void Start_Menu_Replay(const std::string& filename)
{
    // Validate the archive before changing the current game or input mode.
    LevelReplay replay;
    replay.Open(boost::filesystem::absolute(utf8_to_path(filename)), {}, true);
    Queue_Paused_Replay(std::move(replay));
    menu_replay_active = true;
}

void Init_Game(void)
{
    // init random number generator
    Seed_Random(static_cast<std::uint32_t>(time(NULL)));

    // Init Stage 1 - core classes
    TSC_DEBUG_LOG("Initializing resource manager and core classes\n");
    pResource_Manager = new ResourceManager();
    pVideo = new Video();
    pAudio = new Audio();
    pFramerate = new Framerate();
    pRenderer = new RenderQueue(200);
    pRenderer_current = new RenderQueue(200);
    pImage_Manager = new ImageManager();
    pSound_Manager = new SoundManager();
    pSettingsParser = new ImageSettingsParser();

    // Init Stage 2 - set preferences and init audio and the video screen

    // load user data
    pPreferences = Preferences::Load_From_File(pResource_Manager->Get_Preferences_File());
    pVideo->m_geometry_quality = pPreferences->m_geometry_quality;
    pVideo->m_texture_quality = pPreferences->m_texture_quality;
    pAudio->m_music_volume = pPreferences->m_music_volume;
    pAudio->m_sound_volume = pPreferences->m_sound_volume;
    TSC_DEBUG_LOG("Configuration file is '" << path_to_utf8(pPreferences->m_config_filename) << "'.\n");

    // set game language
    I18N_Set_Language(pPreferences->m_language);
    // init translation support
    I18N_Init();
    // init user dir directory
    pResource_Manager->Init_User_Directory();
    // framerate init
    pFramerate->Init();
    // audio init
    pAudio->Init();
    // video init
    pVideo->Init_Video();

    TSC_DEBUG_LOG("Loading campaigns\n");
    pCampaign_Manager = new CampaignManager();

    TSC_DEBUG_LOG("Setting up level player\n");
    pLevel_Player = new LevelPlayer(NULL);
    pLevel_Player->m_disallow_managed_delete = true;
    // set the first active player available
    pActive_Player = pLevel_Player;

    TSC_DEBUG_LOG("Loading levels\n");
    pLevel_Manager = new LevelManager();

    // apply preferences
    TSC_DEBUG_LOG("Applying preferences\n");
    pPreferences->Apply();

    // draw generic loading screen
    Loading_Screen_Init();
    // initialize image cache
    pVideo->Init_Image_Cache(false);

    // Init Stage 3 - game classes
    gp_hud = new Hud();
    pLevel_Player->Init();

    gp_game_console = new GameConsole();

    pLevel_Editor = new EditorLevel();
    pLevel_Editor->Init();

    pWorld_Editor = new EditorWorld();
    pWorld_Editor->Init();

    pMouseCursor = new MouseCursor(nullptr);
    pKeyboard = new Keyboard();
    pJoystick = new Joystick();
    pLevel_Manager->Init();
    // The map player and camera attach to the world when it becomes active.
    pOverworld_Player = new OverworldPlayer(nullptr, nullptr);
    pOverworld_Manager = new OverworldManager(nullptr);
    gp_debug_window = new DebugWindow();
    // set default overworld active
    pOverworld_Manager->Set_Active("World 1");
    pMenuCore = new MenuCore();
    pSavegame = new Save();

    // Level assets and alternate player forms load through the image cache
    // when the level loader or the active form first requests them.
    // Upload fire particles while loading so the first impact can reuse them.
    pImage_Manager->Fireball_Frames();

    TSC_DEBUG_LOG("Preloading sounds...\n");
    Preload_Sounds(true);
    TSC_DEBUG_LOG("Done preloading sounds.\n");
    Loading_Screen_Exit();
}

// Note: This function must not throw exceptions! It is called in main()'s
// global try/catch construct's catch{} clause.
void Exit_Game(void)
{
    Close_Network();
    if (pPreferences) {
        pPreferences->Save();
    }

    pLevel_Manager->Unload();
    pMenuCore->m_handler->m_level->Unload();

    if (pAudio) {
        delete pAudio;
        pAudio = NULL;
    }

    if (pLevel_Player) {
        delete pLevel_Player;
        pLevel_Player = NULL;
    }

    if (gp_hud) {
        delete gp_hud;
        gp_hud = NULL;
    }

    if (pSound_Manager) {
        delete pSound_Manager;
        pSound_Manager = NULL;
    }

    if (pLevel_Editor) {
        delete pLevel_Editor;
        pLevel_Editor = NULL;
    }

    if (pWorld_Editor) {
        delete pWorld_Editor;
        pWorld_Editor = NULL;
    }

    if (gp_debug_window) {
        delete gp_debug_window;
        gp_debug_window = NULL;
    }

    if (gp_game_console) {
        delete gp_game_console;
        gp_game_console = NULL;
    }

    if (pPreferences) {
        delete pPreferences;
        pPreferences = NULL;
    }

    if (pSavegame) {
        delete pSavegame;
        pSavegame = NULL;
    }

    if (pMouseCursor) {
        delete pMouseCursor;
        pMouseCursor = NULL;
    }

    if (pJoystick) {
        delete pJoystick;
        pJoystick = NULL;
    }

    if (pKeyboard) {
        delete pKeyboard;
        pKeyboard = NULL;
    }

    if (pCampaign_Manager) {
        delete pCampaign_Manager;
        pCampaign_Manager = NULL;
    }

    if (pOverworld_Manager) {
        delete pOverworld_Manager;
        pOverworld_Manager = NULL;
    }

    if (pOverworld_Player) {
        delete pOverworld_Player;
        pOverworld_Player = NULL;
    }

    if (pLevel_Manager) {
        delete pLevel_Manager;
        pLevel_Manager = NULL;
    }

    if (pMenuCore) {
        delete pMenuCore;
        pMenuCore = NULL;
    }

    if (pRenderer) {
        delete pRenderer;
        pRenderer = NULL;
    }

    if (pRenderer_current) {
        delete pRenderer_current;
        pRenderer_current = NULL;
    }

    if (pVideo) {
        delete pVideo;
        pVideo = NULL;
    }

    if (pImage_Manager) {
        delete pImage_Manager;
        pImage_Manager = NULL;
    }

    if (pSettingsParser) {
        delete pSettingsParser;
        pSettingsParser = NULL;
    }

    if (pResource_Manager) {
        delete pResource_Manager;
        pResource_Manager = NULL;
    }
}

bool Handle_Input_Global(const sf::Event& ev)
{
    if (ev.is<sf::Event::Closed>()) {
        game_exit = true;
        Clear_Input_Events();

        // handle on all handlers ?
        return false;
    }
    else if (ev.is<sf::Event::TextEntered>()) {
        if (pKeyboard->Text_Entered(ev)) {
            return true;
        }
    }
    else if (ev.is<sf::Event::KeyPressed>()) {
        if (pKeyboard->Key_Down(ev)) {
            return true;
        }
    }
    else if (ev.is<sf::Event::KeyReleased>()) {
        if (pKeyboard->Key_Up(ev)) {
            return true;
        }
    }
    else if (ev.is<sf::Event::JoystickButtonPressed>()) {
        if (pJoystick->Handle_Button_Down_Event(ev)) {
            return true;
        }
    }
    else if (ev.is<sf::Event::JoystickButtonReleased>()) {
        if (pJoystick->Handle_Button_Up_Event(ev)) {
            return true;
        }
    }
    else if (ev.is<sf::Event::JoystickMoved>()) {
        pJoystick->Handle_Motion(ev);
    }
    else if (ev.is<sf::Event::FocusLost>()) {
        pMouseCursor->Lose_Focus();

        // lost visibility
        bool music_paused = false;
        // pause music
        if (pAudio->Is_Music_Playing()) {
            pAudio->Pause_Music();
            music_paused = true;
        }

        // Wait until we get focus again. This "freezes" the
        // game instead of updating it further.
        while (true) {
            std::optional<sf::Event> focusin_event = pVideo->WaitEvent();
            if (!focusin_event) {
                continue;
            }
            if (focusin_event->is<sf::Event::FocusGained>()) {
                break;
            }
            else if (focusin_event->is<sf::Event::Closed>()) {
                // Window was closed while it didn't have the focus; exit game now
                game_exit = true;
                Clear_Input_Events();
                return false;
            }
        }
        // resume if music got paused
        if (music_paused) {
            pAudio->Resume_Music();
        }
        return true;
    }

    // other events (event type filters in the respective subhandlers)
    // mouse
    if (pMouseCursor->Handle_Event(ev)) {
        return true;
    }

    // send events
    if (Game_Mode == MODE_MENU) {
        if (pMenuCore->Handle_Event(ev)) {
            return true;
        }
    }

    return false;
}

void Update_Game(void)
{
    // do not update if exiting
    if (game_exit) {
        return;
    }

    Update_Network();

    // if in menu and vsync is disabled then limit the fps to reduce the load for CPU/GPU
    if (Game_Mode == MODE_MENU && !pPreferences->m_video_vsync) {
        Correct_Frame_Time(100);
    }
    // if fps limit is set
    else if (pPreferences->m_video_fps_limit) {
        Correct_Frame_Time(pPreferences->m_video_fps_limit);
    }

    auto& replay = Get_Level_Replay();
    if (replay.Playing()) {
        // Playback only accepts window events and spectator controls.
        while (std::optional<sf::Event> event = pVideo->PollEvent()) {
            if (event->is<sf::Event::Closed>()) {
                Handle_Input_Global(*event);
            }
            else if (const auto* key = event->getIf<sf::Event::KeyReleased>()) {
                if (menu_replay_active && key->code == sf::Keyboard::Key::Escape) {
                    Return_From_Menu_Replay();
                    return;
                }
                if (!replay.Exporting_Video()) {
                    if (key->code == sf::Keyboard::Key::Space)
                        replay.Toggle_Playback_Pause();
                    else if (key->code == sf::Keyboard::Key::Right)
                        replay.Step_Playback();
                    else if (key->code == sf::Keyboard::Key::PageDown)
                        replay.Step_Playback(speedfactor_fps);
                    else if (key->code == sf::Keyboard::Key::I) {
                        replay_show_inputs = !replay_show_inputs;
                        Update_Replay_Window_Title();
                    }
                    else if (key->code == sf::Keyboard::Key::Tab && replay_show_inputs) {
                        replay_input_slot = (replay_input_slot + 1) % (replay.Additional_Player_Inputs().size() + 1);
                        Update_Replay_Window_Title();
                    }
                    else if (key->code == sf::Keyboard::Key::Home ||
                             (replay.Playback_Paused() && replay.Frame_Count() > 0 &&
                              (key->code == sf::Keyboard::Key::Left || key->code == sf::Keyboard::Key::PageUp))) {
                        const auto current = replay.Frame_Count();
                        const std::uint64_t distance = key->code == sf::Keyboard::Key::Left ? 1 : speedfactor_fps;
                        const auto frame = key->code == sf::Keyboard::Key::Home ? 0 : current - std::min(current, distance);
                        try {
                            // Rebuild the previous frame from the replay's initial state.
                            Queue_Paused_Replay(replay.Restarted(), frame);
                            return;
                        }
                        catch (const std::exception& error) {
                            std::cerr << error.what() << std::endl;
                            gp_hud->Set_Text(_("Cannot restart the replay"));
                        }
                    }
                    else if (key->code == sf::Keyboard::Key::V) {
                        try {
                            const auto output = replay.Export_Remaining_Video();
                            std::cout << "Exporting replay video to " << path_to_utf8(output) << std::endl;
                        }
                        catch (const std::exception& error) {
                            std::cerr << error.what() << std::endl;
                            gp_hud->Set_Text(_("Cannot export the replay video"));
                        }
                    }
                }
            }
        }
        if (game_exit)
            return;
        // Game actions queued by the previous frame are part of the next step.
        if (replay_level_seen && Game_Mode == MODE_LEVEL && !replay.Take_Playback_Step()) {
            pAudio->Pause_Music();
            sf::sleep(sf::milliseconds(8));
            return;
        }
    }

    if (Game_Action != GA_NONE) {
        pVideo->Render_Finish();
    }

    // Seed at the level transition, after any title-menu rendering has finished.
    if (replay_reset_pending && Game_Action == GA_ENTER_LEVEL) {
        replay_reset_pending = false;
        Seed_Random(replay.Seed());
        pLevel_Player->m_omega_mode = false;
        pFramerate->Set_Fixed_Speedfacor(1.0f);
        pFramerate->Update();
    }

    // ## game events
    Handle_Game_Events();

    const bool replay_frame = replay.Enabled() && Game_Mode == MODE_LEVEL && pActive_Level;
    if (replay.Enabled() && replay_level_seen && !replay_frame) {
        if (replay.Playing()) {
            replay.Verify_End();
            Finish_Replay_Playback();
        }
        else {
            // The recording is only complete after its footer is written.
            game_exit = true;
        }
        return;
    }
    const bool first_replay_frame = replay_frame && !replay_level_seen;
    replay_level_seen |= replay_frame;
    // Load the scene even if playback starts paused, then wait before frame zero.
    if (first_replay_frame && replay.Playing() && !replay.Exporting_Video())
        Update_Replay_Window_Title();
    if (first_replay_frame && replay.Playing() && !replay.Take_Playback_Step()) {
        pAudio->Pause_Music();
        return;
    }
    if (replay_frame) {
        pFramerate->Set_Fixed_Speedfacor(1.0f);
        pFramerate->Update();
    }

    ReplayFrame frame;
    if (replay_frame && replay.Playing()) {
        if (!replay.Read_Frame(frame)) {
            Finish_Replay_Playback();
            return;
        }
        pLevel_Player->Set_Replay_Control_Mask(frame.held);
        for (const auto& edge : frame.edges)
            pActive_Level->Handle_Gameplay_Input(edge.input, edge.pressed, edge.notify_script);
    }
    else if (replay_frame) {
        unsigned int held = 0;
        for (int input = INP_UP; input <= INP_EXIT; ++input) {
            if (pLevel_Player->Is_Control_Held(static_cast<InputIdentifier>(input)))
                held |= 1u << input;
        }
        pLevel_Player->Set_Replay_Control_Mask(held);
        replay.Begin_Record_Frame(held);
    }

    if (!replay.Playing()) {
        while (std::optional<sf::Event> event = pVideo->PollEvent()) {
            Handle_Input_Global(*event);
            if (replay_frame && game_exit) {
                // A close event stops recording before this frame is simulated.
                replay.Discard_Record_Frame();
                pLevel_Player->Set_Replay_Control_Mask(std::nullopt);
                return;
            }
        }
        pJoystick->Poll_Directions();
    }
    pMouseCursor->Update();

    // ## audio
    pAudio->Resume_Music();
    pAudio->Update();

    // performance measuring
    pFramerate->m_perf_last_ticks = TSC_GetTicks();

    // ## hud
    gp_hud->Update();

    // ## game console
    gp_game_console->Update();

    // ## debug window
    gp_debug_window->Update();

    // ## update
    if (Game_Mode == MODE_LEVEL) {
        pLevel_Manager->Update();
    }
    else if (Game_Mode == MODE_OVERWORLD) {
        pActive_Overworld->Update();
    }
    else if (Game_Mode == MODE_MENU) {
        pMenuCore->Update();
    }
    else if (Game_Mode == MODE_LEVEL_SETTINGS) {
        pLevel_Editor->m_settings_screen.Update();
    }
    else if (Game_Mode == MODE_SCENE) {
        pActive_Scene->Update();
    }

    if (replay_frame) {
        if (replay.Playing()) {
            if (replay.End_Playback_Frame()) {
                const auto frames = replay.Frame_Count();
                std::cout << "Paused at frame " << frames << " (" << Replay_Duration(frames) << ")" << std::endl;
            }
            replay_inspected_frame = std::move(frame);
            replay.Mark_Video_Frame();
            if (!replay.Exporting_Video())
                Update_Replay_Window_Title();
        }
        else {
            replay.End_Record_Frame();
        }
        replay.Advance_Script_Clock();
        pLevel_Player->Set_Replay_Control_Mask(std::nullopt);
    }

    // gui
    Gui_Handle_Time();
}

void Draw_Game(void)
{
    // don't draw if exiting
    if (game_exit) {
        return;
    }

    // performance measuring
    pFramerate->m_perf_last_ticks = TSC_GetTicks();

    if (Game_Mode == MODE_LEVEL) {
        pLevel_Manager->Draw();
    }
    else if (Game_Mode == MODE_OVERWORLD) {
        pActive_Overworld->Draw();
    }
    else if (Game_Mode == MODE_MENU) {
        pMenuCore->Draw();
    }
    else if (Game_Mode == MODE_LEVEL_SETTINGS) {
        pLevel_Editor->m_settings_screen.Draw();
    }
    else if (Game_Mode == MODE_SCENE) {
        pActive_Scene->Draw();
    }

    // Mouse
    pMouseCursor->Draw();

    // update performance timer
    pFramerate->m_perf_timer[PERF_DRAW_MOUSE]->Update();
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
