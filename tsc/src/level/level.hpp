/***************************************************************************
 * level.h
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

#ifndef TSC_LEVEL_HPP
#define TSC_LEVEL_HPP

#include "../video/renderer.hpp"
#include "../core/global_basic.hpp"
#include "../core/global_game.hpp"
#include "../level/level_background.hpp"
#include "../level/level_manager.hpp"
#include "../objects/level_entry.hpp"
#include "../audio/random_sound.hpp"
#include "../video/animation.hpp"
#include "../scripting/scripting.hpp"
#include "../core/math/line.hpp"
#include "../video/color.hpp"
#include <map>
#include <optional>
#include <set>
#include "course_clear.hpp"
#include "game_values.hpp"
#include <variant>

namespace TSC {

    /* *** *** *** *** *** Level *** *** *** *** *** *** *** *** *** *** *** *** */

    class Level {
    public:

        /// Loads a level from the given file.
        static Level* Load_From_File(boost::filesystem::path filename, const std::string& embedded_source = {});
        // Returns false if the background reader is busy with another level.
        static bool Preload_Source(const boost::filesystem::path& filename);

        Level(void);
        virtual ~Level(void);

        /* Create a new level with the given name (file extension and user
        * level directory are automatically added).
         * returns true if successful
        */
        bool New(std::string levelname);

        /* Unload the current Level
         * if delayed is given unloads the on the next update
        */
        void Unload(bool delayed = false);

    private:
        void Build_Save_Document(xmlpp::Document& doc, time_t saved_at);
    public:
        // Save the level to a file as XML.
        // Raises xmlpp::exception on failure to write the XML file.
        boost::filesystem::path Save_To_File(boost::filesystem::path filename = boost::filesystem::path());

        // Save the Level
        bool Save(void);
        std::string Serialize_For_Backup();
        // Delete the authored file. The level manager disposes of the live scene.
        void Delete(void);
        // Reset settings data
        void Reset_Settings(void);

        // Initialize level elements on level creation/loading
        void Init(bool apply_pending_script_state = true);
        // Set this sprite manager active
        void Set_Sprite_Manager(void);
        // Enter level mode (not the level itself, see Init())
        void Enter(const GameMode old_mode = MODE_NOTHING);
        void Add_Local_Partner();
        // Leave level mode (e.g. for showing the menu), level not necessarily unloaded
        void Leave(const GameMode next_mode = MODE_NOTHING);

        // Return the level’s name, derived from the filename without its directory or extension.
        std::string Get_Level_Name() const;
        const boost::filesystem::path& Get_Filename() const { return m_level_filename; }
        const std::string& Get_Authored_Source() const { return m_authored_source; }
        const std::set<std::pair<int, int>>& Get_Authored_Object_Keys() const { return m_authored_object_keys; }
        const boost::filesystem::path& Get_Next_Level_Filename() const { return m_next_level_filename; }
        // Associate an existing path without renaming or normalizing it.
        void Set_Resolved_Filename(const boost::filesystem::path& filename) { m_level_filename = filename; }

        const std::string& Get_Author() const { return m_author; }
        const std::string& Get_Version() const { return m_version; }
        const std::string& Get_Description() const { return m_description; }
        uint8_t Get_Difficulty() const { return m_difficulty; }
        LevelLandType Get_Land_Type() const { return m_land_type; }
        int Get_Engine_Version() const { return m_engine_version; }
        time_t Get_Last_Saved() const { return m_last_saved; }
        void Set_File_Information(int engine_version, time_t saved_at);

        const std::string& Get_Script() const { return m_script; }
        void Set_Script(std::string script);
        GLPoint Get_Player_Start_Position() const { return GLPoint(m_player_start_pos_x, m_player_start_pos_y); }
        void Set_Player_Start(const GLPoint& position, ObjectDirection direction);
        const GLRect& Get_Camera_Limits() const { return m_camera_limits; }
        void Set_Camera_Limits(const GLRect& limits) { m_camera_limits = limits; }
        struct RuntimeSettings {
            float gravity_scale;
            float ambient_light;
            float camera_zoom;
            SunLight sun;
            LevelLights lights;
        };
        std::optional<RuntimeSettings> Get_Runtime_Settings() const;
        void Restore_Runtime_Settings(std::optional<RuntimeSettings> settings);

        struct FlashlightConfig {
            std::int64_t capacity;
            float range;
        };
        void Enable_Flashlight(float seconds, float range);
        std::optional<FlashlightConfig> Get_Flashlight_Config() const;
        void Restore_Flashlight_Config(std::optional<FlashlightConfig> config);
        float Get_Ambient_Light() const { return m_ambient_light; }
        void Set_Authored_Ambient_Light(float brightness);
        SunLight Get_Authored_Sun_Light() const { return m_authored_sun; }
        SunLight Get_Sun_Light() const;
        void Set_Sun_Light(float angle, float strength);
        void Set_Authored_Sun_Light(float angle, float strength);
        float Get_Authored_Ambient_Light() const { return m_authored_ambient_light; }
        void Set_Ambient_Light(float brightness) { m_ambient_light = brightness; }
        void Set_Light(unsigned int slot, const LevelLight& light) { m_lights.at(slot) = light; }
        void Dismiss_Secret_Area_Messages();
        std::optional<float> Get_Boss_Health() const { return m_boss_health; }
        void Set_Boss_Health(std::optional<float> health);
        float Get_Gravity_Scale() const;
        void Set_Gravity_Scale(float scale);
        float Get_Camera_Zoom() const { return m_camera_zoom; }
        void Set_Camera_Zoom(float zoom) { m_camera_zoom = zoom; }
        float Get_Fixed_Camera_Horizontal_Velocity() const { return m_fixed_camera_hor_vel; }
        void Set_Fixed_Camera_Horizontal_Velocity(float velocity) { m_fixed_camera_hor_vel = velocity; }
        bool Unloads_After_Exit() const { return m_unload_after_exit; }
        void Set_Unload_After_Exit(bool unload) { m_unload_after_exit = unload; }
        const CourseClearThresholds& Get_Course_Clear_Thresholds() const { return m_course_clear_thresholds; }
        void Set_Course_Clear_Threshold(std::size_t rank, int threshold);

        // update level
        void Update(void);
        /* late level update
         * needed for objects that need other objects to be already updated
        */
        void Update_Late(void);

        // Draw Layer 1 ( Backgrounds, Level objects and Animations )
        void Draw_Layer_1(LevelDrawType type = LVL_DRAW);
        // Draw Layer 2 ( Global Effects )
        void Draw_Layer_2(LevelDrawType type = LVL_DRAW, const LevelPlayer* viewer = nullptr);
        void Draw_Lighting() const;

        // Function : Process_Input
        // static input handler
        void Process_Input(void);
        /* handle key down event
         * returns true processed
        */
        void Handle_Gameplay_Input(InputIdentifier input, bool pressed, bool notify_script = true);

        bool Key_Down(const sf::Event& evt);
        /* handle key up event
         * returns true if processed
        */
        bool Key_Up(const sf::Event& evt);
        /* handle mouse button down event
         * returns true if processed
        */
        bool Mouse_Down(sf::Mouse::Button button);
        /* handle mouse button up event
         * returns true if processed
        */
        bool Mouse_Up(sf::Mouse::Button button);
        /* handle joystick button down event
         * returns true if processed
        */
        bool Joy_Button_Down(unsigned int button);
        /* handle joystick button up event
         * returns true if processed
        */
        bool Joy_Button_Up(unsigned int button);

        /* Return the current Music filename relative to the music/
         * directory.
        */
        boost::filesystem::path Get_Music_Filename() const;
        // Set the Music filename. `filename' must be relative to
        // the music/ directory.
        void Set_Music(boost::filesystem::path filename);
        void Set_Music_Volume(int percent);
        int Get_Music_Volume() const { return m_music_volume_percent; }
        bool Play_Music(bool force, unsigned int fadein_ms = 0) const;
        /* Set the filename
         * rename_old : if set also rename the level file in the user folder
        */
        void Set_Filename(boost::filesystem::path filename, bool rename_old = true);
        // Set the level author
        void Set_Author(const std::string& name);
        // Set the level version
        void Set_Version(const std::string& level_version);
        // Set the level description
        void Set_Description(const std::string& level_description);
        // Set the level difficulty ( 0 = undefined, 1 = dead easy and 100 = ultimate challenge )
        void Set_Difficulty(const uint8_t level_difficulty);
        // Set the level land type
        void Set_Land_Type(const LevelLandType level_land_type);

        // Get entry with the given name
        LevelEntry* Get_Entry(const std::string& name);
        bool Has_Entry(const std::string& name) const;
        // A startup script may still create entries before the first visit.
        bool Entries_Are_Ready() const { return m_mruby_has_been_initialized || m_script.empty(); }

        // Return true if a level is loaded
        bool Is_Loaded(void) const;

        void Count_Secrets(int& area_count, int& exit_count);

        /// Delete existing (if any) and create new mruby interpreter.
        void Reinitialize_MRuby_Interpreter();
        std::vector<ScriptData> Save_Script_State();
        void Restore_Script_State(std::vector<ScriptData> data, bool defer_until_entry);
        /// Bulk controls for pausing/continueing all scripting timers.
        /// pause: stop if true, continue if false.
        void Pause_All_Timers(bool pause = true);
        /// Convenience method for calling Pause_All_Timers(false).
        void Continue_All_Timers();

        static bool Is_Level_Object_Element(const CEGUI::String& element);

        SpriteManager* Get_Sprite_Manager() { return m_sprite_manager; }
        const SpriteManager* Get_Sprite_Manager() const { return m_sprite_manager; }
        BackgroundManager* Get_Background_Manager() { return m_background_manager; }
        AnimationManager* Get_Animation_Manager() { return m_animation_manager; }
        Scripting::MRubyInterpreter* Get_Script_Interpreter() { return m_mruby; }

        std::optional<std::int64_t> Get_Scene_Value(const std::string& key) const;
        void Set_Scene_Value(const std::string& key, std::optional<std::int64_t> value);
        const LevelValues& Get_Scene_Values() const { return m_scene_values; }
        void Restore_Scene_Values(const LevelValues& values) { m_scene_values = values; }
        void Clear_Scene_Values() { m_scene_values.clear(); }

        struct ScriptDrawing {
            std::variant<GLRect, GLLine> shape;
            Color color;
            bool world_coordinates;
        };
        void Set_Script_Drawing(int slot, ScriptDrawing drawing);
        bool Remove_Script_Drawing(int slot);

    private:
        bool m_delayed_unload;
        BackgroundManager* m_background_manager;
        AnimationManager* m_animation_manager;
        SpriteManager* m_sprite_manager;
        Scripting::MRubyInterpreter* m_mruby;
        LevelValues m_scene_values;
        std::map<int, ScriptDrawing> m_script_drawings;
        float m_cheat_counter;

        // level filename
        boost::filesystem::path m_level_filename;
        // The XML actually used to build the level, before gameplay can modify it.
        std::string m_authored_source;
        std::set<std::pair<int, int>> m_authored_object_keys;
        friend class LevelLoader;
        // if a new level should be loaded this is the next level filename
        boost::filesystem::path  m_next_level_filename;
        // MRuby script code associated with this level
        std::string m_script;
        bool m_mruby_has_been_initialized;
        std::optional<std::vector<ScriptData>> m_pending_script_state;

        // level engine version
        int m_engine_version;
        // last save time
        time_t m_last_saved;
        // author
        std::string m_author;
        // version
        std::string m_version;
        // music filename
        boost::filesystem::path m_musicfile;
        // valid music to play
        bool m_valid_music = false;
        int m_music_volume_percent = 100;
        std::optional<float> m_boss_health;
        float m_authored_ambient_light = 1.0f;
        SunLight m_authored_sun{};
        float m_ambient_light = 1.0f;
        LevelLights Get_Visible_Lights(const GLRect& view) const;
        LevelLights m_lights{};
        FlashlightBeam Get_Flashlight_Beam() const;
        void Update_Flashlight();
        std::int64_t Get_Flashlight_Battery() const;
        std::int64_t m_flashlight_capacity = 0;
        float m_flashlight_range = 240.0f;
        bool m_flashlight_key_held = false;
        std::optional<FlashlightConfig> m_pending_flashlight_config;
        std::optional<RuntimeSettings> m_pending_runtime_settings;

        CourseClearThresholds m_course_clear_thresholds = no_course_clear_thresholds;

        // description
        std::string m_description;
        // difficulty ( 0 = undefined, 1 = dead easy and 100 = ultimate challenge )
        uint8_t m_difficulty;
        // land type
        LevelLandType m_land_type;

        // player
        float m_player_start_pos_x;
        float m_player_start_pos_y;
        ObjectDirection m_player_start_direction;
        // camera
        GLRect m_camera_limits;
        float m_camera_zoom = 1.0f;
        float m_fixed_camera_hor_vel;
        // Unload after exiting (for a sublevel used from the same level more than once)
        bool m_unload_after_exit;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

// The Level
    extern Level* pActive_Level;

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
