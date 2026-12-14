/***************************************************************************
 * scripting.cpp - Glue for the scripting implementation
 *
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "scripting.hpp"
#include "../level/level.hpp"
#include "../level/level_player.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/property_helper.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/i18n.hpp"
#include "../audio/audio.hpp"
#include "../user/savegame/save.hpp"
#include "../input/keyboard.hpp"
#include "../input/replay.hpp"
#include "../gui/game_console.hpp"

#include "objects/mrb_tsc.hpp"
#include "objects/mrb_eventable.hpp"
#include "objects/mrb_uids.hpp"
#include "objects/sprites/mrb_sprite.hpp"
#include "objects/sprites/mrb_moving_sprite.hpp"
#include "objects/sprites/mrb_particle_emitter.hpp"
#include "objects/misc/mrb_level.hpp"
#include "objects/misc/mrb_level_player.hpp"
#include "objects/misc/mrb_audio.hpp"
#include "objects/misc/mrb_input.hpp"
#include "objects/misc/mrb_timer.hpp"
#include "objects/misc/mrb_ball.hpp"
#include "objects/misc/mrb_scene.hpp"
#include "objects/misc/mrb_cinematic_scene.hpp"
#include "../objects/camera_path_trigger.hpp"
#include "objects/enemies/mrb_enemy.hpp"
#include "objects/enemies/mrb_beetle.hpp"
#include "objects/enemies/mrb_beetle_barrage.hpp"
#include "objects/enemies/mrb_eato.hpp"
#include "objects/enemies/mrb_flyon.hpp"
#include "objects/enemies/mrb_furball.hpp"
#include "objects/enemies/mrb_gee.hpp"
#include "objects/enemies/mrb_snappy.hpp"
#include "objects/enemies/mrb_krush.hpp"
#include "objects/enemies/mrb_rokko.hpp"
#include "objects/enemies/mrb_spika.hpp"
#include "objects/enemies/mrb_spikeball.hpp"
#include "objects/enemies/mrb_static.hpp"
#include "objects/enemies/mrb_thromp.hpp"
#include "objects/enemies/mrb_armadillo.hpp"
#include "objects/enemies/mrb_army_boss.hpp"
#include "objects/enemies/mrb_pip.hpp"
#include "objects/enemies/mrb_larry.hpp"
#include "objects/enemies/mrb_doom_larry.hpp"
#include "objects/powerups/mrb_powerup.hpp"
#include "objects/powerups/mrb_berry.hpp"
#include "objects/powerups/mrb_fireberry.hpp"
#include "objects/powerups/mrb_cookie.hpp"
#include "objects/powerups/mrb_lemon.hpp"
#include "objects/boxes/mrb_box.hpp"
#include "objects/boxes/mrb_spinbox.hpp"
#include "objects/boxes/mrb_textbox.hpp"
#include "objects/boxes/mrb_bonusbox.hpp"
#include "objects/specials/mrb_level_exit.hpp"
#include "objects/specials/mrb_level_entry.hpp"
#include "objects/specials/mrb_secret_area.hpp"
#include "objects/specials/mrb_path.hpp"
#include "objects/specials/mrb_lava.hpp"
#include "objects/specials/mrb_enemy_stopper.hpp"
#include "objects/specials/mrb_jewel.hpp"
#include "objects/specials/mrb_jumping_jewel.hpp"
#include "objects/specials/mrb_falling_jewel.hpp"
#include "objects/specials/mrb_crate.hpp"
#include "objects/specials/mrb_moving_platform.hpp"
#include "../core/global_basic.hpp"

////////////////////////////////////////
// Be sure to review docs/scripting.md!
////////////////////////////////////////

// Extern
mrb_data_type TSC::Scripting::rtTSC_Scriptable = {"TscScriptable", NULL};

#include <iterator>

using namespace std;

namespace TSC {

namespace Scripting {

namespace {

constexpr mrb_int script_seed_bound = 1 << 29;

mrb_value Replay_Random_Seed(mrb_state* state, mrb_value random)
{
    mrb_value seed = mrb_nil_value();
    mrb_get_args(state, "|o", &seed);
    if (mrb_nil_p(seed)) {
        // The bundled mruby normally adds the wall clock on an unseeded srand.
        seed = mrb_funcall(state, random, "rand", 1, mrb_fixnum_value(script_seed_bound));
    }
    return mrb_funcall(state, random, "__tsc_original_srand", 1, seed);
}

mrb_value Replay_Default_Seed(mrb_state* state, mrb_value)
{
    const auto random_class = mrb_obj_value(mrb_class_get(state, "Random"));
    const auto random = mrb_const_get(state, random_class, mrb_intern_cstr(state, "DEFAULT"));
    return Replay_Random_Seed(state, random);
}

void Seed_Replay_Scripts(mrb_state* state, const Level& level, std::uint32_t replay_seed)
{
    // Mix in authored content rather than a machine-specific absolute path.
    std::uint32_t seed = 2166136261u ^ replay_seed;
    for (const unsigned char byte : level.Get_Authored_Source())
        seed = (seed ^ byte) * 16777619u;

    auto* random = mrb_class_get(state, "Random");
    mrb_funcall(state, mrb_obj_value(random), "srand", 1, mrb_fixnum_value(seed % script_seed_bound));
    mrb_define_alias(state, random, "__tsc_original_srand", "srand");
    mrb_define_method(state, random, "srand", Replay_Random_Seed, MRB_ARGS_OPT(1));
    mrb_define_class_method(state, random, "srand", Replay_Default_Seed, MRB_ARGS_OPT(1));
    mrb_define_method(state, state->kernel_module, "srand", Replay_Default_Seed, MRB_ARGS_OPT(1));
}

mrb_value Replay_Time_Now(mrb_state* state, mrb_value time_class)
{
    const auto& replay = Get_Level_Replay();
    const auto frame = replay.Script_Clock_Frame();
    const auto seconds = static_cast<std::uint64_t>(replay.Seed()) + frame / speedfactor_fps;
    const auto microseconds = (frame % speedfactor_fps) * 1000000 / speedfactor_fps;
    const auto epoch = seconds <= static_cast<std::uint64_t>(MRB_INT_MAX)
        ? mrb_fixnum_value(static_cast<mrb_int>(seconds))
        : mrb_float_value(state, static_cast<mrb_float>(seconds));
    auto now = mrb_funcall(state, time_class, "at", 2, epoch,
                           mrb_fixnum_value(static_cast<mrb_int>(microseconds)));
    return mrb_funcall(state, now, "gmtime", 0);
}

mrb_value Replay_Time_New(mrb_state* state, mrb_value time_class)
{
    const mrb_value* arguments = nullptr;
    mrb_int count = 0;
    mrb_value block = mrb_nil_value();
    mrb_get_args(state, "*&", &arguments, &count, &block);
    if (count == 0)
        return Replay_Time_Now(state, time_class);
    const auto original = mrb_intern_lit(state, "__tsc_original_time_new");
    return mrb_funcall_with_block(state, time_class, original, count, arguments, block);
}

void Set_Replay_Script_Clock(mrb_state* state)
{
    auto* time = mrb_class_get(state, "Time");
    auto* singleton = mrb_class_ptr(mrb_singleton_class(state, mrb_obj_value(time)));
    mrb_define_alias(state, singleton, "__tsc_original_time_new", "new");
    mrb_define_class_method(state, time, "now", Replay_Time_Now, MRB_ARGS_NONE());
    mrb_define_class_method(state, time, "new", Replay_Time_New, MRB_ARGS_ANY() | MRB_ARGS_BLOCK());
}

} // namespace

MRubyInterpreter::MRubyInterpreter(Level* p_level)
{
    // Set member variables
    mp_level = p_level;
    mp_mruby = mrb_open();
    mp_mruby->ud = p_level;
    const auto& replay = Get_Level_Replay();
    if (replay.Uses_Deterministic_Scripts())
        Seed_Replay_Scripts(mp_mruby, *mp_level, replay.Seed());
    if (replay.Uses_Script_Clock())
        Set_Replay_Script_Clock(mp_mruby);

    // Create console context (execution context for the game console)
    mp_console_ctx = mrbc_context_new(mp_mruby);
    mp_console_ctx->lineno = 1;
    // TRANS: Prompt issued in the game console
    mrbc_filename(mp_mruby, mp_console_ctx, _("(console)"));

    // Load TSC classes into mruby
    Load_Wrappers();
    mp_level->Get_Sprite_Manager()->Set_Script_Interpreter(this);
    // Load scripting library
    Load_Scripts();
}

MRubyInterpreter::~MRubyInterpreter()
{
    mp_level->Get_Sprite_Manager()->Set_Script_Interpreter(nullptr);
    /* When the mruby interpreter gets deleted, all remaining mruby objects
     * (mrb_value instances) are invalidated. Therefore, we wipe all the
     * existing event callbacks here. */
    SpriteList::iterator iter;
    for (iter = mp_level->Get_Sprite_Manager()->objects.begin(); iter != mp_level->Get_Sprite_Manager()->objects.end(); iter++) {
        Sprite* p_sprite = *iter;
        p_sprite->clear_event_handlers(mp_mruby);
    }
    // These objects stay alive even though a level ends. Only wipe those
    // handlers for our own level.
    pAudio->clear_event_handlers(mp_mruby);
    pKeyboard->clear_event_handlers(mp_mruby);
    pSavegame->clear_event_handlers(mp_mruby);
    if (pLevel_Player)
        pLevel_Player->clear_event_handlers(mp_mruby);
    if (auto* scene_player = mp_level->Get_Sprite_Manager()->Get_Scene_Player();
        scene_player && scene_player != pLevel_Player) {
        scene_player->clear_event_handlers(mp_mruby);
    }

    // Get all the registered timers from mruby
    mrb_value klass = mrb_obj_value(mrb_class_get(mp_mruby, "Timer"));
    mrb_value rb_timers = mrb_iv_get(mp_mruby, klass, mrb_intern_cstr(mp_mruby, "instances"));

    // Stop ’em all! (and free them)
    while (true) {
        // Retrieve timer
        mrb_value rb_timer = mrb_ary_shift(mp_mruby, rb_timers);
        if (mrb_nil_p(rb_timer))
            break;

        // Free C++ part. The mruby part is out of scope now (shifted from
        // the instance array) and will be GC’ed (would anyway due to termination
        // further below). Note Timer’s destructor calls Interrupt() on the timer.
        Timer* p_timer = Get_Data_Ptr<Timer>(mp_mruby, rb_timer);
        delete p_timer;
    }

    // Release console context
    mrbc_context_free(mp_mruby, mp_console_ctx);

    // Animated particles may outlive this interpreter when a script is reloaded.
    Detach_Particle_Emitters(mp_mruby, *mp_level->Get_Animation_Manager());

    // Terminate mruby interpreter
    mrb_close(mp_mruby);
}

mrb_state* MRubyInterpreter::Get_MRuby_State()
{
    return mp_mruby;
}

const mrbc_context* MRubyInterpreter::Get_Console_Context() const
{
    return mp_console_ctx;
}

Level* MRubyInterpreter::Get_Level()
{
    return mp_level;
}

mrb_value MRubyInterpreter::Run_Code_In_Context(const std::string& code, mrbc_context* p_context)
{
    mrb_value retval = mrb_load_nstring_cxt(mp_mruby, code.c_str(), code.length(), p_context);
    int newlines = std::count(code.begin(), code.end(), '\n');
    p_context->lineno += newlines;
    return retval;
}

mrb_value MRubyInterpreter::Run_Code_In_Console_Context(const std::string& code)
{
    return Run_Code_In_Context(code, mp_console_ctx);
}

bool MRubyInterpreter::Run_Code(const std::string& code, const std::string& contextname)
{
    // Create a new context. This is important so we
    // can properly retrieve exceptions, which mrb_load_string()
    // does not allow.
    mrbc_context* p_context = mrbc_context_new(mp_mruby);
    p_context->capture_errors = true;
    p_context->lineno = 1;
    mrbc_filename(mp_mruby, p_context, contextname.c_str()); // Set context filename (for exceptions)

    Run_Code_In_Context(code, p_context);

    bool result;
    if (mp_mruby->exc) {
        // Exception occured
        gp_game_console->Display_Exception(mp_mruby);

        // Clear exception pointer so execution can continue
        mp_mruby->exc = NULL;
        result = false;
    }
    else
        result = true;

    mrbc_context_free(mp_mruby, p_context);
    return result;
}

bool MRubyInterpreter::Run_File(const boost::filesystem::path& filepath)
{
    // Note we cannot use mrb_load_file(), because we use boost::filesystem’s
    // filereading capabilities which mruby doesn’t understand. Instead, we
    // simply pass the read file’s contents to mruby.

    // Open the file.
    boost::filesystem::ifstream file(filepath);
    if (!file.is_open()) {
        cerr << "Failed to open mruby script file '" << path_to_utf8(filepath) << "'" << endl;
        return false;
    }

    // Read it.
    std::string code = readfile(file);
    file.close();

    // Compile & execute it.
    return Run_Code(code, path_to_utf8(filepath.filename()).c_str());
}

void MRubyInterpreter::Load_Scripts()
{
    if (const auto* scripts = Get_Level_Replay().Embedded_Script_Library()) {
        for (const auto& script : *scripts) {
            const auto filename = path_to_utf8(script.filename);
            if (!Run_Code(script.source, filename.c_str()))
                std::cerr << "Scripting engine: error loading replay script '" << filename << "'!" << std::endl;
        }
        return;
    }


    // Load the SSL (Standard Scripting Library)
    std::vector<boost::filesystem::path> scriptfiles;

    for (boost::filesystem::directory_iterator diter(pResource_Manager->Get_Game_Scripting_Directory()); diter != boost::filesystem::directory_iterator(); diter++) {
        if (diter->path().extension() == utf8_to_path(".rb")) {
            scriptfiles.push_back(diter->path());
        }
    }

    TSC_DEBUG_LOG("Scripting engine: loading " << scriptfiles.size() << " script files\n");
    std::sort(scriptfiles.begin(), scriptfiles.end());

    for (boost::filesystem::path scriptfile: scriptfiles) {
        TSC_DEBUG_LOG("Scripting engine: loading script file '" << path_to_utf8(scriptfile) << "'\n");
        if (!Run_File(scriptfile)) {
            std::cerr << "Scripting engine: warning: error loading mruby script file '"
                      << path_to_utf8(scriptfile)
                      << "'!" << std::endl;
        }
    }

    // Load user's scripting expansion packs
    std::vector<boost::filesystem::path> user_script_dirs;
    for (boost::filesystem::directory_iterator diter(pResource_Manager->Get_User_Scripting_Directory()); diter != boost::filesystem::directory_iterator(); diter++) {
        if (boost::filesystem::is_directory(diter->path())) {
            user_script_dirs.push_back(diter->path());
        }
    }
    std::sort(user_script_dirs.begin(), user_script_dirs.end());
    TSC_DEBUG_LOG("Scripting engine: loading " << user_script_dirs.size() << " user script expansion packs\n");

    for (const boost::filesystem::path& scriptdir: user_script_dirs) {
        scriptfiles.clear();
        for (boost::filesystem::directory_iterator diter(scriptdir); diter != boost::filesystem::directory_iterator(); diter++) {
            if (diter->path().extension() == utf8_to_path(".rb")) {
                scriptfiles.push_back(diter->path());
            }

            TSC_DEBUG_LOG("Scripting engine: loading " << scriptfiles.size()
                          << " script files from user script expansion pack "
                          << path_to_utf8(scriptdir.filename()) << "\n");
            std::sort(scriptfiles.begin(), scriptfiles.end());

            for (boost::filesystem::path scriptfile: scriptfiles) {
                TSC_DEBUG_LOG("Scripting engine: loading script file '" << path_to_utf8(scriptfile) << "'\n");
                if (!Run_File(scriptfile)) {
                    std::cerr << "Scripting engine: warning: error loading mruby script file '"
                              << path_to_utf8(scriptfile)
                              << "'!" << std::endl;
                }
            }
        }
    }

}

bool MRubyInterpreter::Register_Save_Handler_Name(mrb_value callback, const std::string& name)
{
    if (std::any_of(m_save_handler_names.begin(), m_save_handler_names.end(),
                    [&name](const auto& entry) { return entry.second == name; }))
        return false;

    return m_save_handler_names.emplace(mrb_obj_id(callback), name).second;
}

const std::string* MRubyInterpreter::Get_Save_Handler_Name(mrb_value callback) const
{
    const auto found = m_save_handler_names.find(mrb_obj_id(callback));
    return found == m_save_handler_names.end() ? nullptr : &found->second;
}

void MRubyInterpreter::Register_Callback(mrb_value callback, std::shared_ptr<const bool> enabled)
{
    // Note we need to lock the access to the list of callbacks
    // to prevent race conditions.
    boost::lock_guard<boost::mutex> _lock(m_callback_mutex);
    m_callbacks.push_back({callback, std::move(enabled)});
}

void MRubyInterpreter::Set_Timers_Paused(bool paused)
{
    m_timers_paused = paused;
    const auto klass = mrb_obj_value(mrb_class_get(mp_mruby, "Timer"));
    const auto timers = mrb_iv_get(mp_mruby, klass, mrb_intern_cstr(mp_mruby, "instances"));
    const auto count = RARRAY_LEN(timers);
    for (mrb_int index = 0; index < count; ++index) {
        auto* timer = Get_Data_Ptr<Timer>(mp_mruby, mrb_ary_ref(mp_mruby, timers, index));
        if (paused)
            timer->Pause();
        else
            timer->Continue();
    }
}

void MRubyInterpreter::Evaluate_Timer_Callbacks()
{
    if (m_timers_paused)
        return;

    if (Get_Level_Replay().Uses_Deterministic_Scripts())
        Advance_Replay_Timers(mp_mruby);

    std::vector<PendingCallback> callbacks;
    {
        boost::lock_guard<boost::mutex> lock(m_callback_mutex);
        callbacks.swap(m_callbacks);
    }

    // Ruby can stop a timer and join a worker that is trying to queue another callback.
    for (auto next = callbacks.begin(); next != callbacks.end(); ++next) {
        if (m_timers_paused) {
            // Keep the older queued callbacks ahead of any that arrived during dispatch.
            boost::lock_guard<boost::mutex> lock(m_callback_mutex);
            m_callbacks.insert(m_callbacks.begin(), std::make_move_iterator(next),
                               std::make_move_iterator(callbacks.end()));
            break;
        }

        const auto& pending = *next;
        if (pending.enabled && !*pending.enabled)
            continue;
        mrb_funcall(mp_mruby, pending.callback, "call", 0);
        if (mp_mruby->exc) {
            // Exception occured
            gp_game_console->Display_Exception(mp_mruby);
            mp_mruby->exc = NULL;
        }
    }
}

/**
 * Adds `obj' to an internal array that is referenced from
 * the existing TSC mruby module so that the object is
 * considered referenced by the mruby intepreter and does
 * not get garbage-collected. Always protect an object that
 * has been created internally and has no references to it
 * with this method before you use it in function calls.
 *
 * Returns the index at which the object was stored.
 */
mrb_int MRubyInterpreter::Protect_From_GC(mrb_value obj)
{
    mrb_value mod_tsc = mrb_const_get(mp_mruby, mrb_obj_value(mp_mruby->object_class), mrb_intern_cstr(mp_mruby, "TSC"));
    mrb_value hsh     = mrb_iv_get(mp_mruby, mod_tsc, mrb_intern_cstr(mp_mruby, "gc_protector"));
    mrb_int   oid     = mrb_obj_id(obj);

    // TODO: Is the object ID request really secure from GC?
    mrb_hash_set(mp_mruby, hsh, mrb_fixnum_value(oid), obj);
    return oid;
}

/**
 * Counterpart to Protect_From_GC(). Pass the return value
 * you received from that method to this method in order
 * to release the object so that the Garbage Collector can
 * free the object.
 */
void MRubyInterpreter::Unprotect_From_GC(mrb_int index)
{
    mrb_value mod_tsc = mrb_const_get(mp_mruby, mrb_obj_value(mp_mruby->object_class), mrb_intern_cstr(mp_mruby, "TSC"));
    mrb_value hsh     = mrb_iv_get(mp_mruby, mod_tsc, mrb_intern_cstr(mp_mruby, "gc_protector"));

    mrb_hash_delete_key(mp_mruby, hsh, mrb_fixnum_value(index));
}

void MRubyInterpreter::Load_Wrappers()
{
    using namespace TSC::Scripting;

    // Create the main TSC modules
    Init_TSC(mp_mruby);
    Init_Eventable(mp_mruby);

    // Create a variable that can be used specifically for
    // referencing internal mruby objects so they don’t
    // get collected by mruby’s Garbage Collector (GC)
    mrb_value mod_tsc = mrb_const_get(mp_mruby, mrb_obj_value(mp_mruby->object_class), mrb_intern_cstr(mp_mruby, "TSC"));
    mrb_iv_set(mp_mruby, mod_tsc, mrb_intern_cstr(mp_mruby, "gc_protector"), mrb_hash_new(mp_mruby));

    // When changing the order, ensure parent mruby classes get defined
    // prior to their mruby subclasses!
    Init_Sprite(mp_mruby);
    Init_Moving_Sprite(mp_mruby);
    Init_Level(mp_mruby);
    Init_Level_Player(mp_mruby);
    Init_Input(mp_mruby);
    Init_Audio(mp_mruby);
    Init_Timer(mp_mruby);
    Init_Ball(mp_mruby);
    Init_Scene(mp_mruby);
    Init_Cinematic_Scene(mp_mruby);
    Init_Camera_Path_Trigger(mp_mruby);
    Init_Enemy(mp_mruby);
    Init_Beetle(mp_mruby);
    Init_BeetleBarrage(mp_mruby);
    Init_Eato(mp_mruby);
    Init_Flyon(mp_mruby);
    Init_Furball(mp_mruby);
    Init_Gee(mp_mruby);
    Init_Snappy(mp_mruby);
    Init_Krush(mp_mruby);
    Init_Pip(mp_mruby);
    Init_Rokko(mp_mruby);
    Init_Spika(mp_mruby);
    Init_Spikeball(mp_mruby);
    Init_StaticEnemy(mp_mruby);
    Init_Thromp(mp_mruby);
    Init_Armadillo(mp_mruby);
    Init_ArmyBoss(mp_mruby);
    Init_Larry(mp_mruby);
    Init_DoomLarry(mp_mruby);
    Init_Powerup(mp_mruby);
    Init_Berry(mp_mruby);
    Init_Fireberry(mp_mruby);
    Init_Cookie(mp_mruby);
    Init_Lemon(mp_mruby);
    Init_Box(mp_mruby);
    Init_SpinBox(mp_mruby);
    Init_TextBox(mp_mruby);
    Init_BonusBox(mp_mruby);
    Init_ParticleEmitter(mp_mruby);
    Init_LevelExit(mp_mruby);
    Init_LevelEntry(mp_mruby);
    Init_SecretArea(mp_mruby);
    Init_Path(mp_mruby);
    Init_Lava(mp_mruby);
    Init_EnemyStopper(mp_mruby);
    Init_Jewel(mp_mruby);
    Init_JumpingJewel(mp_mruby);
    Init_FallingJewel(mp_mruby);
    Init_Crate(mp_mruby);
    Init_Moving_Platform(mp_mruby);
    Init_UIDS(mp_mruby); // Call this last so it can rely on the other MRuby classes to be defined
}
}
}
