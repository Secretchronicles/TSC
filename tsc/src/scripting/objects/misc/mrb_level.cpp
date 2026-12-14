/***************************************************************************
 * mrb_level.cpp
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

#include <algorithm>
#include <cmath>
#include <cctype>
#include <charconv>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string_view>

#include "../../../level/level.hpp"
#include "../../../level/level_manager.hpp"
#include "../../../level/level_player.hpp"
#include "../../../user/savegame/save.hpp"
#include "../../../gui/hud.hpp"
#include "../../../core/property_helper.hpp"
#include "../../../core/game_core.hpp"
#include "../../../core/sprite_manager.hpp"
#include "../../events/event.hpp"
#include "../mrb_eventable.hpp"
#include "../mrb_uids.hpp"
#include "mrb_level.hpp"

#include <mruby/hash.h>
#include <mruby/string.h>

/**
 * Class: LevelClass
 *
 * C<LevelClass> exposes it’s sole instance through the C<Level> singleton,
 * which always points to the currently active level. It is a mostly
 * informational object allowing you to access a level’s global settings,
 * but does not permit you to change them, because this either wouldn’t
 * make much sense in the first place (why change the author name from
 * within the script?) or could even cause severe confusion for the game
 * (such as changing the filename).
 *
 * This class allows you to register handlers for a very special
 * event: The B<save_load> event. This event is not
 * fired during regular gameplay, but instead when the player creates a
 * new savegame or restores an existing one. By
 * filling a special object (L<SaveSerializer>) from the event handler, you can
 * advertise TSC to store arbitrary data in the savegame; later, when the user loads
 * this savegame again, the data is deserialised from the savegame and
 * passed back as an argument to the event handler of the B<save_load>
 * event. This way you can store information on your level from within
 * the scripting API that will persist between saves and loads of a
 * level.
 *
 * There only is a single B<save_load> event which is used for both
 * saving and loading a savegame. The event handler gets passed
 * an argument that is C<true> on a save, and C<false> on a load
 * operation. This way the API ensures that it cannot accidentally
 * happen that there is an unbalanced amount of save/load event
 * handlers, which would cause problems.
 *
 * Consider this example:
 *
 *     # Say, you have a number of switches in your
 *     # level. Their state is stored inside this
 *     # global table.
 *     switches = {
 *       :blue  => false,
 *       :red   => false,
 *       :green => false
 *     }
 *
 *     # The player may activate your switches,
 *     # causing the respective entry in the
 *     # global `switches' table to change.
 *     UIDS[114].on_touch do |collidor|
 *       switches[:red] = true if collidor.player?
 *     end
 *
 *     # Now, if the player jumps on your switch and
 *     # then saves and reloads, the switches’ states
 *     # get lost. To prevent this, we define a handler
 *     # for the `save_load' event that persists
 *     # the state of the global `switches' table on saving,
 *     # and restores it on loading. See below for why
 *     # strings are used as keys on the `store'.
 *     Level.on_save_load("switches") do |store, is_save|
 *       if is_save
 *         store["blue"]  = switches[:blue]
 *         store["red"]   = switches[:red]
 *         store["green"] = switches[:green]
 *       else
 *         switches[:blue]  = store["blue"]
 *         switches[:red]   = store["red"]
 *         switches[:green] = store["green"]
 *       end
 *     end
 *
 *     # This way the switches will remain in their
 *     # respective state even after saving/reloading
 *     # a game. If you change graphics for pressed
 *     # switches, you still have to do this manually
 *     # in your event handlers, though.
 *
 * The storage object passed to the B<save_load> event handler is an
 * instance of L<SaveSerializer>, which wraps an underlying C++
 * structure that allows serialisaton of the data stored into XML
 * format. It's a consequence of this design that it is not possible
 * to persist arbitrary mruby objects. It is only supported to store
 * strings, symbols, nil, true and false, and numerics (both fixnums
 * and floats) in the storage object. The attempt to store anything
 * else is going to raise a TypeError mruby exception.
 *
 * Keys used with the storage object have to be strings. Using any
 * other object as a key results in an exception. Keys starting
 * with the string "__" (two consecutive underscores) are reserved
 * for TSC's internal use and may not be used by level authors.
 *
 * When writing a B<save_load> event handler, it is recommended to
 * extensively test it. Any exceptions raised during save and
 * load operations will be printed to the game console (which
 * can be made visible by pressing [F7] in a level). A handler that
 * fails while saving leaves an empty entry for loading.
 *
 * Use C<Level.on_save_load("switches")> to give a handler a stable
 * name. Its saved data follows that name even when named handlers are
 * reordered, added, or removed. Names must be unique within the level.
 * A new named handler receives empty storage when a save has no entry
 * for that name.
 *
 * Handlers without a name retain the legacy behavior and read unnamed
 * entries in registration order. Keep the order of those handlers
 * stable when existing saves should remain compatible.
 *
 * =head2 Internal note
 *
 * You will most likely neither notice nor need it, but the mruby C<Level>
 * singleton actually doesn’t wrap TSC’s notion of the currently running
 * level, C<pActive_Level>, but rather the pointer to the savegame
 * mechanism, C<pSavegame>. This facilitates the handling of the event
 * table for levels. Also, it is more intuitively to have the C<Save>
 * and C<Load> events defined on the Level rather than on a separate
 * Savegame object.
 *
 * =head2 Events
 *
 * =over
 *
 * =item [save_load]
 *
 * Called when the user saves or loads a savegame containing this
 * level. The event handler gets passed a storage object
 * (L<SaveSerializer>) and a boolean indicator that indicates whether
 * a save (true) or load (false) operation is in progress. Do not
 * assume your level is active when this is called, the player may be
 * in a sublevel. However, usually this has no impact on what you want
 * to restore, but don’t execute actions on the level player (like
 * warping it) or on any object managed by the HUD (game timer, amount
 * of collected jewels, etc.), it will result in undefined behaviour
 * probably leading TSC to crash.
 *
 * =back
 *
 * =head2 See Also
 *
 * L<LevelPlayer>
 */

using namespace TSC;
using namespace TSC::Scripting;


/***************************************
 * Events
 ***************************************/

/**
 * Method: LevelClass#on_save_load
 *
 *   on_save_load([name]) { |store, saving| ... }
 *
 * Register a block that writes to the L<SaveSerializer> when C<saving>
 * is true and reads from it when false. Give each handler a unique,
 * nonempty name so its stored data survives changes in registration
 * order. Unnamed handlers match older saves by registration order.
 */
static mrb_value On_Save_Load(mrb_state* state, mrb_value self)
{
    const char* name = nullptr;
    auto callback = mrb_nil_value();
    mrb_get_args(state, "|z&", &name, &callback);
    if (mrb_nil_p(callback))
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "A save/load handler block is required");

    auto* interpreter = Get_Script_Sprite_Manager(state)->Get_Script_Interpreter();
    if (interpreter->Get_Save_Handler_Name(callback))
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "A named save/load handler block cannot be registered twice");

    if (name) {
        const auto& callbacks = pSavegame->event_handlers(state, "save_load");
        const bool registered = std::any_of(callbacks.begin(), callbacks.end(), [&](mrb_value other) {
            return mrb_obj_eq(state, callback, other);
        });
        if (!*name || registered || !interpreter->Register_Save_Handler_Name(callback, name))
            mrb_raise(state, MRB_ARGUMENT_ERROR(state), "A save/load handler requires a unique, nonempty name and block");
    }

    auto event = mrb_str_new_lit(state, "save_load");
    return mrb_funcall_with_block(state, self, mrb_intern_cstr(state, "bind"), 1, &event, callback);
}

static Level& Script_Level(mrb_state* state)
{
    return *static_cast<Level*>(state->ud);
}

static bool Is_Active_Script_Level(mrb_state* state)
{
    return pActive_Level == &Script_Level(state);
}

static LevelPlayer* Active_Script_Player(mrb_state* state)
{
    if (!Is_Active_Script_Level(state))
        return nullptr;
    return dynamic_cast<LevelPlayer*>(Get_Script_Sprite_Manager(state)->Get_Scene_Player());
}

static LevelValues* Game_Values_For(mrb_state* state, std::string_view scope, bool create)
{
    if (scope == "level")
        return &pLevel_Manager->m_game_values.level;
    if (scope == "global")
        return &pLevel_Manager->m_game_values.global;
    if (scope == "persistent") {
        const auto level_name = Script_Level(state).Get_Level_Name();
        if (level_name.empty())
            mrb_raise(state, MRB_RUNTIME_ERROR(state), "Persistent data requires a named level");
        auto& store = pLevel_Manager->m_game_values.persistent;
        if (create)
            return &store[level_name];
        const auto found = store.find(level_name);
        return found == store.end() ? nullptr : &found->second;
    }
    mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Expected :scene, :level, :persistent, or :global");
    return nullptr;
}

/**
 * Method: LevelClass#data
 *   data(scope, name) → Integer or nil
 *
 * Read a value from the scene, level run, named level, or current game.
 */
static mrb_value Get_Data(mrb_state* state, mrb_value)
{
    mrb_sym scope;
    const char* key;
    mrb_get_args(state, "nz", &scope, &key);
    const std::string_view name = mrb_sym_name(state, scope);
    std::optional<std::int64_t> value;
    if (name == "scene") {
        value = Script_Level(state).Get_Scene_Value(key);
    }
    else if (const auto* values = Game_Values_For(state, name, false)) {
        const auto found = values->find(key);
        if (found != values->end())
            value = found->second;
    }
    if (!value)
        return mrb_nil_value();
    if (*value < MRB_INT_MIN || *value > MRB_INT_MAX)
        mrb_raise(state, mrb_class_get(state, "RangeError"), "Stored integer is out of range");
    return mrb_fixnum_value(static_cast<mrb_int>(*value));
}

/**
 * Method: LevelClass#set_data
 *   set_data(scope, name, value) → value
 *
 * Store an integer, or pass nil to clear it. Scene values reset on leaving
 * the scene. Level values reset at the end of the run. Persistent values
 * belong to this named level and global values are shared throughout the game.
 */
static mrb_value Set_Data(mrb_state* state, mrb_value)
{
    mrb_sym scope;
    const char* key;
    mrb_value value;
    mrb_get_args(state, "nzo", &scope, &key, &value);
    if (!*key || (!mrb_nil_p(value) && mrb_type(value) != MRB_TT_FIXNUM))
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Expected a non-empty name and an integer or nil");

    const std::string_view name = mrb_sym_name(state, scope);
    const bool clear = mrb_nil_p(value);
    if (name == "scene") {
        std::optional<std::int64_t> scene_value;
        if (!clear)
            scene_value = mrb_fixnum(value);
        Script_Level(state).Set_Scene_Value(key, scene_value);
    }
    else if (auto* values = Game_Values_For(state, name, !clear)) {
        if (clear)
            values->erase(key);
        else
            values->insert_or_assign(key, mrb_fixnum(value));
    }
    return value;
}


/***************************************
 * Methods
 ***************************************/

/**
 * Method: LevelClass#author
 *
 *   author() → a_string
 *
 * Returns the content of the level’s I<Author> info field.
 */
static mrb_value Get_Author(mrb_state* p_state,  mrb_value self)
{
    return mrb_str_new_cstr(p_state, Script_Level(p_state).Get_Author().c_str());
}

/**
 * Method: LevelClass#description
 *
 *   description() → a_string
 *
 * Returns the content of the level’s I<Description> info field.
 */
static mrb_value Get_Description(mrb_state* p_state, mrb_value self)
{
    return mrb_str_new_cstr(p_state, Script_Level(p_state).Get_Description().c_str());
}

/**
 * Method: LevelClass#difficulty
 *
 *   difficulty() → an_integer
 *
 * Returns the content of the level’s I<Difficulty> info field.
 * This reaches from 0 (undefined) over 1 (very easy) to 100
 * ((mostly) uncompletable),
 */
static mrb_value Get_Difficulty(mrb_state* p_state, mrb_value self)
{
    return mrb_fixnum_value(Script_Level(p_state).Get_Difficulty());
}

/**
 * Method: LevelClass#engine_version
 *
 *   engine_version() → an_integer
 *
 * Returns the TSC engine version used to create the level.
 */
static mrb_value Get_Engine_Version(mrb_state* p_state, mrb_value self)
{
    return mrb_fixnum_value(Script_Level(p_state).Get_Engine_Version());
}

/**
 * Method: LevelClass#filename
 *
 *   filename() → a_string
 *
 * Returns the level’s filename.
 */
static mrb_value Get_Filename(mrb_state* p_state, mrb_value self)
{
    return mrb_str_new_cstr(p_state, path_to_utf8(Script_Level(p_state).Get_Filename()).c_str());
}

/**
 * Method: LevelClass#music_filename
 *
 *   music_filename( [ format [, with_ext ] ] ) → a_string
 *
 * Returns the default level music’s filename, relative to
 * the C<music/> directory.
 */
static mrb_value Get_Music_Filename(mrb_state* p_state, mrb_value self)
{
    return mrb_str_new_cstr(p_state, path_to_utf8(Script_Level(p_state).Get_Music_Filename()).c_str());
}

/**
 * Method: LevelClass#script
 *
 *   script() → a_string
 *
 * Returns the MRuby code associated with this level.
 */
static mrb_value Get_Script(mrb_state* p_state, mrb_value self)
{
    return mrb_str_new_cstr(p_state, Script_Level(p_state).Get_Script().c_str());
}

/**
 * Method: LevelClass#next_level_filename
 *
 *   next_level_filename() → a_string
 *
 * If a new level shall automatically be loaded when this level
 * completes, this returns the filename of the target level. Otherwise
 * the return value is undefined, but most likely an empty string.
 */
static mrb_value Get_Next_Level_Filename(mrb_state* p_state, mrb_value self)
{
    return mrb_str_new_cstr(p_state, path_to_utf8(Script_Level(p_state).Get_Next_Level_Filename()).c_str());
}

/**
 * Method: LevelClass#finish
 *
 *   finish( [ win_music ] )
 *
 * In the active level, the player immediately wins and the game resumes
 * to the world overview, advancing to the next level point. If the level was
 * loaded using the level menu directly (and hence there is no
 * overworld), returns to the level menu.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [win_music (false)]
 *
 * If set, plays the level win music.
 *
 * =item [exit_name ("")]
 *
 * Name of the level exit taken (used in the overworld
 * to determine which path to take).
 *
 * =back
 */
static mrb_value Finish(mrb_state* p_state,  mrb_value self)
{
    mrb_value obj = mrb_nil_value();
    char* exit_name = NULL;
    mrb_get_args(p_state, "|oz", &obj, &exit_name);
    if (!Is_Active_Script_Level(p_state))
        return mrb_nil_value();


    if (exit_name) {
        pLevel_Manager->Finish_Level(mrb_test(obj), exit_name);
    }
    else {
        pLevel_Manager->Finish_Level(mrb_test(obj));
    }

    return mrb_nil_value();
}

/**
 * Method: LevelClass#display_info_message
 *
 *   display_info_message( message )
 *
 * Shows a B<short>, informative message on the screen. This is achieved
 * by displaying a prominent sprite covering the full width of the
 * game window containing your message for a few seconds, before the
 * entire construction (i.e. sprite plus message) is then slowly faded
 * out to invisibility.
 *
 * This method is not meant to display larger passages of text to the
 * user; use the C<Message> class from the SSL for that. No line breaking
 * is done (and only a single line of text is supported).
 *
 * This method is intended for displaying merely optional pieces of
 * information; for instance, if you built a large tower level, you
 * may use this method to display the floor the player just entered to
 * give him more orientation.
 *
 * Do not overuse this method. If you use it, stick to one usage scheme;
 * don’t use it for too many different kinds of information, that would
 * confuse the player probably.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [message]
 *
 * The message to display. A short oneliner.
 *
 * =back
 *
 * =head4 Example
 *
 *     # Say the object with UID 14 is a warp point that
 *     # warps you to the tower’s 3rd floor when touched.
 *     # To make the player aware, write your code like this:
 *     UIDS[14].on_touch do |collidor|
 *       next unless collidor.player? # Only react on the player
 *
 *       Level.display_info_message("3rd floor")
 *       collidor.warp(400, -620)
 *     end
 */
static mrb_value Display_Info_Message(mrb_state* p_state, mrb_value self)
{
    char* message = NULL;
    mrb_get_args(p_state, "z", &message);

    if (Is_Active_Script_Level(p_state))
        gp_hud->Set_Text(message);
    return mrb_nil_value();
}

/**
 * Method: LevelClass#push_return
 *
 *   push_return( stackentry )
 *
 * Push a C<LevelClass::StackEntry> onto the active level run's return stack.
 *
 * See L<LevelExit> for explanations on the return stack.
 */
static mrb_value Push_Return(mrb_state* p_state, mrb_value self)
{
    mrb_value stackentry;
    mrb_get_args(p_state, "o", &stackentry);
    auto* player = Active_Script_Player(p_state);
    if (!player)
        return mrb_nil_value();


    mrb_value level = mrb_iv_get(p_state, stackentry, mrb_intern_cstr(p_state, "@level"));
    mrb_value entry = mrb_iv_get(p_state, stackentry, mrb_intern_cstr(p_state, "@entry"));

    // Note that `nil.to_s' gives an empty string.
    player->Push_Return(mrb_string_value_ptr(p_state, level), mrb_string_value_ptr(p_state, entry));

    return mrb_nil_value();
}

/**
 * Method: LevelClass#pop_return
 *
 *   pop_return() → a_stackentry or nil
 *
 * Pops the next available C<LevelClass::StackEntry> object from the
 * level return stack and returns it. If there is none, returns
 * C<nil>.
 *
 * See L<LevelExit> for explanations on the return stack.
 */
static mrb_value Pop_Return(mrb_state* p_state, mrb_value self)
{
    std::string level, entry;

    if (auto* player = Active_Script_Player(p_state); player && player->Pop_Return(level, entry)) {
        struct RClass* p_klass = mrb_class_get_under(p_state, mrb_class_get(p_state, "LevelClass"), "StackEntry");
        mrb_value args[2];
        args[0] = mrb_str_new_cstr(p_state, level.c_str());
        args[1] = mrb_str_new_cstr(p_state, entry.c_str());

        return mrb_obj_new(p_state, p_klass, 2, args);
    }
    else {
        return mrb_nil_value();
    }
}

/**
 * Method: LevelClass#clear_return
 *
 *   clear_return()
 *
 * Empties the level return stack.
 *
 * See L<LevelExit> for explanations on the return stack.
 */
static mrb_value Clear_Return(mrb_state* p_state, mrb_value self)
{
    if (auto* player = Active_Script_Player(p_state))
        player->Clear_Return();
    return mrb_nil_value();
}

/**
 * Method: LevelClass#return_stack
 *
 *   return_stack() → an_array
 *
 * Returns the active scene player's return stack as an array of
 * LevelClass::StackEntry instances. A suspended scene returns an empty array.
 *
 * See L<LevelExit> for explanations on the return stack.
 */
static mrb_value Get_Return_Stack(mrb_state* p_state, mrb_value self)
{
    mrb_value ary = mrb_ary_new(p_state);

    const auto* player = Active_Script_Player(p_state);
    if (!player)
        return ary;

    struct RClass* p_klass = mrb_class_get_under(p_state, mrb_class_get(p_state, "LevelClass"), "StackEntry");
    for (const auto& entry : player->m_return_stack) {
        mrb_value args[2];
        args[0] = mrb_str_new_cstr(p_state, entry.level.c_str());
        args[1] = mrb_str_new_cstr(p_state, entry.entry.c_str());

        mrb_value stackentry = mrb_obj_new(p_state, p_klass, 2, args);
        mrb_ary_push(p_state, ary, stackentry);
    }

    return ary;
}

/**
 * Method: LevelClass#boundaries
 *
 *   boundaries() → a_rect
 *
 * Returns the level's boundaries as a Rect instance (struct with C<x>,
 * C<y>, C<width>, C<height> members). X and Y will always be zero; note
 * that towards the upper edge the coordinates are lower, which is why
 * you usually have a negative height in a level.
 */
static mrb_value Get_Boundaries(mrb_state* p_state, mrb_value self)
{
    struct RClass* p_class = mrb_class_get(p_state, "Rect");

    mrb_value args[4];
    args[0] = mrb_float_value(p_state, Script_Level(p_state).Get_Camera_Limits().m_x);
    args[1] = mrb_float_value(p_state, Script_Level(p_state).Get_Camera_Limits().m_y);
    args[2] = mrb_float_value(p_state, Script_Level(p_state).Get_Camera_Limits().m_w);
    args[3] = mrb_float_value(p_state, Script_Level(p_state).Get_Camera_Limits().m_h);

    return mrb_obj_new(p_state, p_class, 4, args);
}

/**
 * Method: LevelClass#start_position
 *
 *   start_position() → a_point
 *
 * Returns the position Alex starts when the level is entered either
 * from the world map or from the level menu (not via a sublevel entry).
 * Return value is a Point instance (struct with members C<x> and C<y>).
 */
static mrb_value Get_Start_Position(mrb_state* p_state, mrb_value self)
{
    struct RClass* p_class = mrb_class_get(p_state, "Point");

    mrb_value args[2];
    args[0] = mrb_float_value(p_state, Script_Level(p_state).Get_Player_Start_Position().m_x);
    args[1] = mrb_float_value(p_state, Script_Level(p_state).Get_Player_Start_Position().m_y);

    return mrb_obj_new(p_state, p_class, 2, args);
}

/**
 * Method: LevelClass#fixed_horizontal_velocity
 *
 *   fixed_horizontal_velocity() → a_number
 *
 * Returns the fixed horizontal scrolling velocity. This is usually 0,
 * as the feature is only used by a handful of levels (it makes the
 * camera move horizontally automatically and kills Alex if he falls
 * behind too much).
 */
static mrb_value Get_Fixed_Hor_Vel(mrb_state* p_state, mrb_value self)
{
    return mrb_float_value(p_state, Script_Level(p_state).Get_Fixed_Camera_Horizontal_Velocity());
}

/********************* StackEntry ********************/

/**
 * Class: LevelClass::StackEntry
 *
 * Instances of this class serve a purely informational
 * purpose, they have no real methods that actually do
 * something. They are used to represent the entries
 * in the level return stack, as explained in
 * L<LevelExit>.
 */

/**
 * Method: LevelClass::StackEntry::new
 *
 *   new( [ level [, entry ] ] ) → a_stack_entry
 *
 * Creates a new stack entry that refers to the given
 * level/entry combination.
 *
 * =head4 Parameters
 *
 * =over
 *
 * =item [level ("")]
 *
 * Name of the level to return to. An empty string means
 * to return to the current level.
 *
 * =item [entry ("")]
 *
 * Name of the level entry to return to. An empty string
 * means to return the default starting position.
 *
 * =back
 */
static mrb_value SE_Initialize(mrb_state* p_state, mrb_value self)
{
    mrb_value level;
    mrb_value entry;
    mrb_get_args(p_state, "|oo", &level, &entry);

    mrb_iv_set(p_state, self, mrb_intern_cstr(p_state, "@level"), level);
    mrb_iv_set(p_state, self, mrb_intern_cstr(p_state, "@entry"), entry);

    return self;
}

/**
 * Method: LevelClass::StackEntry#level
 *
 *   level() → a_string
 *
 * Return the return level’s name.
 */
static mrb_value SE_Get_Level(mrb_state* p_state, mrb_value self)
{
    return mrb_iv_get(p_state, self, mrb_intern_cstr(p_state, "@level"));
}

/**
 * Method: LevelClass::StackEntry#entry
 *
 *   entry() → a_string
 *
 * Return the return level exit.
 */
static mrb_value SE_Get_Entry(mrb_state* p_state, mrb_value self)
{
    return mrb_iv_get(p_state, self, mrb_intern_cstr(p_state, "@entry"));
}

/********************* SaveSerializer ********************/

/**
 * Class: SaveSerializer
 *
 * This is an internal class. Instances of it are created
 * from the C++ code. It's the class for the storage object
 * passed to L<LevelClass>' C<save_load> event handler.
 *
 * This class includes mruby's C<Enumerable> module. Note
 * however that no particular order of the elements is
 * guaranteed.
 */

// Leave this undocumented
static mrb_value SL_Initialize(mrb_state* p_state, mrb_value self)
{
    ScriptData* p_storage = new ScriptData();
    DATA_PTR(self) = p_storage;
    DATA_TYPE(self) = &rtTSC_Scriptable;
    return self;
}

/**
 * Method: SaveSerializer#[]=
 *
 *   serializer[str] = value → value
 *
 * Stores the object C<value> in the savegame data under
 * the given C<str>. C<str> has to be a string.
 */
static mrb_value SL_Set(mrb_state* p_state, mrb_value self)
{
    ScriptData* p_storage = Get_Data_Ptr<ScriptData>(p_state, self);
    mrb_value key;
    mrb_value obj;
    mrb_get_args(p_state, "So", &key, &obj);

    std::string type;
    std::ostringstream value;
    value.imbue(std::locale::classic());
    if (mrb_nil_p(obj)) { // There is no MRB_TT_NIL for the below `switch'
        type = "nil";
        value << "nil";
    }
    else {
        switch (mrb_type(obj)) {
        case MRB_TT_FIXNUM:
            type = "fixnum";
            value << mrb_int(p_state, obj);
            break;
        case MRB_TT_SYMBOL:
            type = "symbol";
            value << mrb_sym2name(p_state, mrb_symbol(obj));
            break;
        case MRB_TT_FLOAT:
            type = "float";
            value << std::setprecision(std::numeric_limits<mrb_float>::max_digits10) << mrb_float(obj);
            break;
        case MRB_TT_STRING:
            type = "string";
            value.write(RSTRING_PTR(obj), RSTRING_LEN(obj));
            break;
        case MRB_TT_FALSE:
            type = "boolean";
            value << "false";
            break;
        case MRB_TT_TRUE:
            type = "boolean";
            value << "true";
            break;
        default:
            mrb_raise(p_state, MRB_TYPE_ERROR(p_state), "Unsupported type for script save storage");
            return mrb_nil_value();
        }
    }

    (*p_storage)[std::string(RSTRING_PTR(key), RSTRING_LEN(key))] = {type, value.str()};
    return obj;
}

// Helper function to convert the C++ish string representation to
// an actual mruby object.
static mrb_value sl_convert_cpp_to_mrb(mrb_state* p_state, const std::string& type, const std::string& value)
{
    if (type == "fixnum") {
        mrb_int number = 0;
        const auto* end = value.data() + value.size();
        const auto parsed = std::from_chars(value.data(), end, number);
        if (parsed.ec == std::errc{} && parsed.ptr == end)
            return mrb_fixnum_value(number);
        return mrb_nil_value();
    }
    else if (type == "symbol")
        return str2sym(p_state, value);
    else if (type == "float") {
        if (value == "nan" || value == "-nan")
            return mrb_float_value(p_state, std::numeric_limits<mrb_float>::quiet_NaN());
        if (value == "inf" || value == "-inf") {
            const auto infinity = std::numeric_limits<mrb_float>::infinity();
            return mrb_float_value(p_state, value.front() == '-' ? -infinity : infinity);
        }

        std::istringstream input(value);
        input.imbue(std::locale::classic());
        mrb_float number = 0;
        if ((input >> number) && (input >> std::ws).eof())
            return mrb_float_value(p_state, number);
        return mrb_nil_value();
    }
    else if (type == "string")
        return mrb_str_new(p_state, value.data(), value.length());
    else if (type == "nil")
        return mrb_nil_value();
    else if (type == "boolean")
            return value == "true" ? mrb_true_value() : mrb_false_value();
    else {
        std::cerr << "Unsupported type found in level script storage, returning nil." << std::endl;
        return mrb_nil_value();
    }
}

/**
 * Method: SaveSerializer#[]
 *
 *   serializer[str] → an_object
 *
 * Retrieves the object stored under C<str> from the savegame.
 * If there is no object under that key, returns nil.
 */
static mrb_value SL_Get(mrb_state* p_state, mrb_value self)
{
    ScriptData* p_storage = Get_Data_Ptr<ScriptData>(p_state, self);
    mrb_value key;
    mrb_get_args(p_state, "S", &key);

    const auto found = p_storage->find(std::string(RSTRING_PTR(key), RSTRING_LEN(key)));
    if (found == p_storage->end())
        return mrb_nil_value();

    const auto& [type, value] = found->second;
    return sl_convert_cpp_to_mrb(p_state, type, value);
}

/**
 * Method: SaveSerializer#each
 *
 *   each() { |ary| ... }
 *
 * Iterates all values stored in the serializer. The block
 * receives a two-argument array of form [key, value].
 */
static mrb_value SL_Each(mrb_state* p_state, mrb_value self)
{
    mrb_value block;
    mrb_get_args(p_state, "&!", &block);

    ScriptData* p_storage = Get_Data_Ptr<ScriptData>(p_state, self);

    for(auto iter=p_storage->begin(); iter != p_storage->end(); iter++) {
        std::string key   = iter->first;
        std::string type  = std::get<0>(iter->second);
        std::string value = std::get<1>(iter->second);

        mrb_value ary = mrb_ary_new(p_state);
        mrb_ary_push(p_state, ary, mrb_str_new(p_state, key.data(), key.size()));
        mrb_ary_push(p_state, ary, sl_convert_cpp_to_mrb(p_state, type, value));
        mrb_yield(p_state, block, ary);
    }

    return self;
}

/**
 * Method: SaveSerializer#inspect
 *
 *     inspect() → a_string
 *
 * Returns a human-readable description of this object.
 */
static mrb_value SL_Inspect(mrb_state* p_state, mrb_value self)
{
    std::stringstream ss;
    ScriptData* p_storage = Get_Data_Ptr<ScriptData>(p_state, self);

    ss << "#<SaveSerializer with "
       << p_storage->size()
       << " elements>";

    return mrb_str_new_cstr(p_state, ss.str().c_str());
}

static bool Valid_Drawing_Slot(mrb_int slot)
{
    return slot >= 0 && slot < 128;
}

static mrb_value Set_Drawing(mrb_state* p_state, bool line)
{
    mrb_int slot;
    mrb_float x, y, w, h;
    char* rgba;
    mrb_bool world = false;
    mrb_get_args(p_state, "iffffz|b", &slot, &x, &y, &w, &h, &rgba, &world);
    if (!Valid_Drawing_Slot(slot))
        mrb_raise(p_state, mrb_exc_get(p_state, "ArgumentError"), "drawing slot must be in 0..127");
    for (mrb_float coordinate : {x, y, w, h}) {
        if (!std::isfinite(coordinate) || std::abs(coordinate) > std::numeric_limits<float>::max() / 4)
            mrb_raise(p_state, mrb_exc_get(p_state, "ArgumentError"), "drawing coordinates must fit in a finite float");
    }
    if (!line && (w <= 0 || h <= 0))
        mrb_raise(p_state, mrb_exc_get(p_state, "ArgumentError"), "rectangle dimensions must be positive");

    const std::string_view hex(rgba);
    if (hex.size() != 8 || !std::all_of(hex.begin(), hex.end(), [](unsigned char ch) {
            return std::isxdigit(ch);
        }))
        mrb_raise(p_state, mrb_exc_get(p_state, "ArgumentError"), "drawing color must be eight hexadecimal AARRGGBB digits");

    Level::ScriptDrawing drawing;
    if (line)
        drawing.shape = GLLine(x, y, w, h);
    else
        drawing.shape = GLRect(x, y, w, h);
    drawing.color = Color(std::string(hex));
    drawing.world_coordinates = world;
    Script_Level(p_state).Set_Script_Drawing(static_cast<int>(slot), std::move(drawing));
    return mrb_nil_value();
}

/**
 * Method: LevelClass#draw_rectangle
 *
 *   draw_rectangle(slot, x, y, width, height, color, world = false)
 *
 * Show a filled rectangle. A slot in C<0..127> identifies a drawing:
 * assigning to it again replaces that drawing, and higher slots appear
 * above lower ones. Color is an eight-digit hexadecimal AARRGGBB string.
 * Coordinates are screen pixels at the game's base resolution, or
 * level coordinates when C<world> is true. Drawings last until removed
 * or until the level or its script is reloaded.
 *
 *   Level.draw_rectangle(0, 20, 60, 180, 8, "cc246c91")
 *   Level.draw_line(1, 20, 68, 200, 68, "ffffffff")
 *
 * For text, see L<#display_info_message> and C<Std::Message>.
 */
static mrb_value Draw_Rectangle(mrb_state* p_state, mrb_value self)
{
    return Set_Drawing(p_state, false);
}

/**
 * Method: LevelClass#draw_line
 *
 *   draw_line(slot, x1, y1, x2, y2, color, world = false)
 *
 * Show a line between two points using the same slots, color format
 * and coordinate systems as L<#draw_rectangle>.
 */
static mrb_value Draw_Line(mrb_state* p_state, mrb_value self)
{
    return Set_Drawing(p_state, true);
}

/**
 * Method: LevelClass#remove_drawing
 *
 *   remove_drawing(slot) → true or false
 *
 * Remove a previously drawn rectangle or line. Return false when the
 * slot is already empty. See L<#draw_rectangle>.
 */
static mrb_value Remove_Drawing(mrb_state* p_state, mrb_value self)
{
    mrb_int slot;
    mrb_get_args(p_state, "i", &slot);
    if (!Valid_Drawing_Slot(slot))
        mrb_raise(p_state, mrb_exc_get(p_state, "ArgumentError"), "drawing slot must be in 0..127");
    return mrb_bool_value(Script_Level(p_state).Remove_Script_Drawing(static_cast<int>(slot)));
}

/**
 * Method: LevelClass#set_boss_health
 *
 *   set_boss_health(current, total)
 *
 * Show the level's boss meter. Pass the current and maximum health
 * from the boss's script, and call L<#hide_boss_health> when finished.
 */
static mrb_value Set_Boss_Health(mrb_state* p_state, mrb_value self)
{
    mrb_float current, total;
    mrb_get_args(p_state, "ff", &current, &total);
    if (!std::isfinite(current) || !std::isfinite(total) || total <= 0) {
        mrb_raise(p_state, MRB_ARGUMENT_ERROR(p_state), "boss health must be finite and total must be positive");
    }

    Script_Level(p_state).Set_Boss_Health(
        static_cast<float>(std::clamp(current, static_cast<mrb_float>(0), total) / total));
    return mrb_nil_value();
}

/**
 * Method: LevelClass#hide_boss_health
 *
 *   hide_boss_health()
 *
 * Hide the level's boss meter.
 */
static mrb_value Hide_Boss_Health(mrb_state* p_state, mrb_value self)
{
    Script_Level(p_state).Set_Boss_Health(std::nullopt);
    return mrb_nil_value();
}

/**
 * Method: LevelClass#camera_zoom=
 *
 *   camera_zoom=(scale)
 *
 * Set the scene's camera scale, from 0.5 (zoomed out) to 2.0
 * (zoomed in). Use 1.0 to restore the normal view. Camera boundaries
 * may limit how far the view can zoom out.
 */
static mrb_value Set_Camera_Zoom(mrb_state* state, mrb_value)
{
    mrb_float zoom;
    mrb_get_args(state, "f", &zoom);
    if (!std::isfinite(zoom) || zoom < 0.5 || zoom > 2.0)
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Camera zoom must be between 0.5 and 2.0");

    static_cast<Level*>(state->ud)->Set_Camera_Zoom(static_cast<float>(zoom));
    return mrb_float_value(state, zoom);
}

/**
 * Method: LevelClass#gravity_scale
 *
 *   gravity_scale() → a_float
 *
 * Return the current scene's multiplier for falling acceleration and
 * terminal velocity. It defaults to 1.0.
 */
static mrb_value Get_Gravity_Scale(mrb_state* state, mrb_value)
{
    return mrb_float_value(state, static_cast<Level*>(state->ud)->Get_Gravity_Scale());
}

/**
 * Method: LevelClass#gravity_scale=
 *
 *   gravity_scale=(scale)
 *
 * Multiply gravity for the entire scene. Zero disables gravity.
 * Saved games preserve the current scene gravity.
 */
static mrb_value Set_Gravity_Scale(mrb_state* state, mrb_value)
{
    mrb_float scale;
    mrb_get_args(state, "f", &scale);
    if (!std::isfinite(scale) || scale < 0 || scale > std::numeric_limits<float>::max())
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Gravity scale must be finite and non-negative");

    static_cast<Level*>(state->ud)->Set_Gravity_Scale(static_cast<float>(scale));
    return mrb_float_value(state, scale);
}

/**
 * Method: LevelClass#ambient_light=
 *
 *   ambient_light=(brightness)
 *
 * Set the scene's ambient brightness from 0.0 (dark) to 1.0 (normal).
 * Saved games preserve the current scene brightness.
 */
static mrb_value Set_Ambient_Light(mrb_state* state, mrb_value)
{
    mrb_float brightness;
    mrb_get_args(state, "f", &brightness);
    if (!std::isfinite(brightness) || brightness < 0 || brightness > 1)
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Ambient brightness must be between zero and one");
    static_cast<Level*>(state->ud)->Set_Ambient_Light(static_cast<float>(brightness));
    return mrb_float_value(state, brightness);
}

/**
 * Method: LevelClass#set_light
 *
 *   set_light(slot, x, y, radius, [strength])
 *
 * Add or replace a radial light at world coordinates x and y. Slots are
 * numbered 0 to 15. Use zero radius to remove a light. Strength defaults
 * to 1.0 and lower values soften the light.
 */
static mrb_value Set_Light(mrb_state* state, mrb_value self)
{
    mrb_int slot;
    mrb_float x, y, radius;
    mrb_float strength = 1.0;
    mrb_get_args(state, "ifff|f", &slot, &x, &y, &radius, &strength);
    if (slot < 0 || slot >= max_level_lights)
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Light slot must be between zero and 15");
    constexpr auto limit = std::numeric_limits<float>::max() / 4;
    if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > limit || std::abs(y) > limit ||
        !std::isfinite(radius) || radius < 0 || radius > limit ||
        !std::isfinite(strength) || strength < 0 || strength > 1)
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Light needs finite coordinates, a non-negative radius and strength from zero to one");

    static_cast<Level*>(state->ud)->Set_Light(static_cast<unsigned int>(slot),
        {static_cast<float>(x), static_cast<float>(y), static_cast<float>(radius), static_cast<float>(strength)});
    return self;
}

/**
 * Method: LevelClass#enable_flashlight
 *
 *   enable_flashlight(seconds, [range])
 *
 * Give Alex a flashlight in this scene. The player toggles it with L.
 * Seconds measure charge while the light is on. The default range is
 * 240 world pixels. Choose ambient darkness with ambient_light=.
 */
static mrb_value Enable_Flashlight(mrb_state* state, mrb_value self)
{
    mrb_float seconds;
    mrb_float range = 240.0;
    mrb_get_args(state, "f|f", &seconds, &range);
    if (!std::isfinite(seconds) || seconds < 0.001 || seconds > 3600 ||
        !std::isfinite(range) || range < 1 || range > 4096)
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Flashlight charge or range is out of bounds");

    static_cast<Level*>(state->ud)->Enable_Flashlight(static_cast<float>(seconds), static_cast<float>(range));
    return self;
}

/**
 * Method: LevelClass#set_sun_light
 *
 *   set_sun_light(angle, strength)
 *
 * Set the direction and strength of the scene's sprite-edge lighting.
 * Angles are in degrees: zero points right, 90 points toward the sky.
 * Strength is from zero (disabled) to one.
 */
static mrb_value Set_Sun_Light(mrb_state* state, mrb_value self)
{
    mrb_float angle;
    mrb_float strength;
    mrb_get_args(state, "ff", &angle, &strength);
    if (!std::isfinite(angle) || !std::isfinite(strength) || strength < 0 || strength > 1)
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Sun direction must be finite and strength must be between zero and one");
    static_cast<Level*>(state->ud)->Set_Sun_Light(static_cast<float>(std::fmod(angle, 360.0)), static_cast<float>(strength));
    return self;
}

static LevelPlayer::ActorKeys Read_Player_Keys(mrb_state* state, mrb_value input)
{
    static constexpr const char* actions[] = {"up", "down", "left", "right", "jump", "shoot", "action"};
    LevelPlayer::ActorKeys keys;
    keys.fill(sf::Keyboard::Key::Unknown);
    mrb_int assigned = 0;
    for (std::size_t index = 0; index < keys.size(); ++index) {
        const auto name = mrb_symbol_value(mrb_intern_cstr(state, actions[index]));
        const auto value = mrb_hash_get(state, input, name);
        if (mrb_nil_p(value))
            continue;
        if (!mrb_string_p(value))
            mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Bindings must use key names as strings");
        const std::string_view binding(RSTRING_PTR(value), RSTRING_LEN(value));
        for (int code = 0; code < static_cast<int>(sf::Keyboard::KeyCount); ++code) {
            const auto key = static_cast<sf::Keyboard::Key>(code);
            if (Get_SFML_Key_Name(key) == binding) {
                keys[index] = key;
                break;
            }
        }
        if (keys[index] == sf::Keyboard::Key::Unknown)
            mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Unknown keyboard key");
        ++assigned;
    }
    if (assigned == 0 || assigned != mrb_hash_size(state, input))
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Use nonempty bindings for up, down, left, right, jump, shoot or action");
    return keys;
}

/**
 * Method: LevelClass#spawn_player
 *
 *   spawn_player(x, y, controls) -> a_level_player
 *
 * Add a player to the level owning this script. Controls can be a zero-based
 * joystick slot or a hash of actions to keyboard key names, for example
 * C<{left: "j", right: "k", jump: "u", shoot: "i"}>. Bindings must be distinct
 * from those of the primary player and other players in this level.
 * Call this from level setup to recreate the player on load. The additional
 * player's live state is not saved.
 */
static mrb_value Spawn_Player(mrb_state* state, mrb_value)
{
    mrb_float x, y;
    mrb_value input;
    mrb_get_args(state, "ffo", &x, &y, &input);
    const auto max_position = std::numeric_limits<float>::max();
    if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > max_position || std::abs(y) > max_position)
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Player coordinates must be finite");
    if (!mrb_fixnum_p(input) && !mrb_hash_p(input))
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Controls must be a joystick slot or a keyboard bindings hash");
    const auto joystick = mrb_fixnum_p(input) ? mrb_fixnum(input) : 0;
    if (joystick < 0 || joystick >= sf::Joystick::Count)
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Invalid joystick slot");
    const auto keys = mrb_hash_p(input) ? Read_Player_Keys(state, input) : LevelPlayer::ActorKeys{};

    auto* player = new LevelPlayer(Get_Script_Sprite_Manager(state));
    const bool bound = mrb_hash_p(input) ? player->Set_Actor_Keyboard(keys)
        : player->Set_Actor_Joystick(static_cast<unsigned int>(joystick));
    if (!bound) {
        delete player;
        mrb_raise(state, MRB_ARGUMENT_ERROR(state), "Controls are already in use or unavailable");
    }
    player->Init();
    player->Set_Image_Num(player->Get_Image() + player->m_direction, true);
    player->Set_Pos(static_cast<float>(x), static_cast<float>(y), true);
    player->Set_Spawned(true);
    player->Set_Suppress_Save(true);
    const auto wrapper = player->Create_MRuby_Object(state);
    Add_Script_Sprite(state, wrapper, player);
    return wrapper;
}

void TSC::Scripting::Init_Level(mrb_state* p_state)
{
    struct RClass* p_rcLevel = mrb_define_class(p_state, "LevelClass", p_state->object_class);
    mrb_include_module(p_state, p_rcLevel, mrb_module_get(p_state, "Eventable"));
    MRB_SET_INSTANCE_TT(p_rcLevel, MRB_TT_DATA);

    // Make the Level constant the only instance of LevelClass
    mrb_define_const(p_state, p_state->object_class, "Level", pSavegame->Create_MRuby_Object(p_state));

    // Forbid creating instances of Level
    mrb_undef_class_method(p_state, p_rcLevel, "new");

    mrb_define_method(p_state, p_rcLevel, "author", Get_Author, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "description", Get_Description, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "difficulty", Get_Difficulty, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "engine_version", Get_Engine_Version, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "filename", Get_Filename, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "music_filename", Get_Music_Filename, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "script", Get_Script, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "next_level_filename", Get_Next_Level_Filename, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "finish", Finish, MRB_ARGS_OPT(1));
    mrb_define_method(p_state, p_rcLevel, "display_info_message", Display_Info_Message, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel, "push_return", Push_Return, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel, "pop_return", Pop_Return, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "clear_return", Clear_Return, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "return_stack", Get_Return_Stack, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "boundaries", Get_Boundaries, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "camera_zoom=", Set_Camera_Zoom, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel, "gravity_scale", Get_Gravity_Scale, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "gravity_scale=", Set_Gravity_Scale, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel, "ambient_light=", Set_Ambient_Light, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel, "set_light", Set_Light, MRB_ARGS_ARG(4, 1));
    mrb_define_method(p_state, p_rcLevel, "set_sun_light", Set_Sun_Light, MRB_ARGS_REQ(2));
    mrb_define_method(p_state, p_rcLevel, "enable_flashlight", Enable_Flashlight, MRB_ARGS_ARG(1, 1));
    mrb_define_method(p_state, p_rcLevel, "spawn_player", Spawn_Player, MRB_ARGS_REQ(3));
    mrb_define_method(p_state, p_rcLevel, "start_position", Get_Start_Position, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel, "fixed_horizontal_velocity", Get_Fixed_Hor_Vel, MRB_ARGS_NONE());

    mrb_define_method(p_state, p_rcLevel, "draw_rectangle", Draw_Rectangle, MRB_ARGS_ARG(6, 1));
    mrb_define_method(p_state, p_rcLevel, "draw_line", Draw_Line, MRB_ARGS_ARG(6, 1));
    mrb_define_method(p_state, p_rcLevel, "remove_drawing", Remove_Drawing, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcLevel, "set_boss_health", Set_Boss_Health, MRB_ARGS_REQ(2));
    mrb_define_method(p_state, p_rcLevel, "hide_boss_health", Hide_Boss_Health, MRB_ARGS_NONE());

    mrb_define_method(p_state, p_rcLevel, "data", Get_Data, MRB_ARGS_REQ(2));
    mrb_define_method(p_state, p_rcLevel, "set_data", Set_Data, MRB_ARGS_REQ(3));
    mrb_define_method(p_state, p_rcLevel, "on_save_load", On_Save_Load, MRB_ARGS_OPT(1) | MRB_ARGS_BLOCK());

    struct RClass* p_rcLevel_StackEntry = mrb_define_class_under(p_state, p_rcLevel, "StackEntry", p_state->object_class);

    mrb_define_method(p_state, p_rcLevel_StackEntry, "initialize", SE_Initialize, MRB_ARGS_OPT(2));
    mrb_define_method(p_state, p_rcLevel_StackEntry, "level", SE_Get_Level, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcLevel_StackEntry, "entry", SE_Get_Entry, MRB_ARGS_NONE());

    struct RClass* p_rcSaveSerializer = mrb_define_class(p_state, "SaveSerializer", p_state->object_class);
    MRB_SET_INSTANCE_TT(p_rcSaveSerializer, MRB_TT_DATA);

    mrb_define_method(p_state, p_rcSaveSerializer, "initialize", SL_Initialize, MRB_ARGS_NONE());
    mrb_define_method(p_state, p_rcSaveSerializer, "[]=", SL_Set, MRB_ARGS_REQ(2));
    mrb_define_method(p_state, p_rcSaveSerializer, "[]", SL_Get, MRB_ARGS_REQ(1));
    mrb_define_method(p_state, p_rcSaveSerializer, "each", SL_Each, MRB_ARGS_BLOCK());
    mrb_define_method(p_state, p_rcSaveSerializer, "inspect", SL_Inspect, MRB_ARGS_NONE());
    mrb_include_module(p_state, p_rcSaveSerializer, mrb_module_get(p_state, "Enumerable"));
}
