/***************************************************************************
 * path.h
 *
 * Copyright © 2008 - 2011 Florian Richter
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

#ifndef TSC_PATH_HPP
#define TSC_PATH_HPP

#include "../core/global_basic.hpp"
#include "../objects/sprite.hpp"
#include "../scripting/objects/specials/mrb_path.hpp"
#include <optional>

namespace TSC {

    /* *** *** *** *** *** *** *** Path state class *** *** *** *** *** *** *** *** *** *** */

// forward declaration
    class Path;

    class PathState {
    public:
        // constructor
        PathState(SpriteManager* sprite_manager);
        ~PathState(void);

        // load from savegame
        void Load_From_Savegame(SaveLevelObject* save_object);
        // save to an existing savegame object
        virtual bool Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const;
        // Set the parent sprite manager
        void Set_Sprite_Manager(SpriteManager* sprite_manager);

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Path"), &Scripting::rtTSC_Scriptable, this));
        }

        // draw current position
        void Draw(void);

        // Get the level path object with the given identifier
        Path* Get_Path_Object(const std::string& identifier) const;
        // Current position in level coordinates. Requires a linked path.
        GLPoint Get_World_Position() const;

        /* Set the parent path identifier
         * sets the position back to the start
        */
        void Set_Path_Identifier(const std::string& path);
        // Link to the current identifier during scene initialization.
        void Init_Link();
        // event if parent path got destroyed
        void Path_Destroyed_Event(void);

        // Start movement from the start of the opposite direction
        void Move_Toggle(void);
        // Move from the set start direction
        void Move_Reset(void);
        // Reverse movement direction
        void Move_Reverse(void);
        // Move from the beginning to the end
        void Move_Start_Forward(void);
        // Move from the end to the beginning
        void Move_Start_Backward(void);
        // Move from the given segment
        void Move_From_Segment(unsigned int segment);

        /* Returns true if it can move further, false if not.
         * May also return true once at end of path.
         * If distance is negative, walk backwards.
         * A cinematic camera can stop at an authored forward waypoint pause.
        */
        // A camera may collect the one-based indices of waypoints reached on this step
        // and the movement budget left when the path pauses or ends.
        bool Path_Move(float distance, float* camera_pause_seconds = nullptr,
                       std::vector<unsigned int>* camera_waypoints = nullptr,
                       float* unused_distance = nullptr);

        // the parent sprite manager
        SpriteManager* m_sprite_manager;

        // parent path identifier
        std::string m_path_identifier;
        // parent path pointer ( auto removes the link if destroyed itself )
        Path* m_path;

        // current position
        float m_pos_x;
        float m_pos_y;

        // current direction
        bool m_forward;
        // current segment position
        float m_current_segment_pos;
        // current segment
        unsigned int m_current_segment;

    private:
        bool m_saved_cursor_pending = false;
    };

    /* *** *** *** *** *** *** *** PathSegment *** *** *** *** *** *** *** *** *** *** */

    class PathSegment {
    public:
        // constructor
        PathSegment(void);
        // destructor
        ~PathSegment(void);

        // Set position
        void Set_Pos(float x1, float y1, float x2, float y2);
        // Set start position
        void Set_Pos_Start(float x1, float y1);
        // Set end position
        void Set_Pos_End(float x2, float y2);
        // Set start x1 position
        void Set_Pos_Start_X(float x1);
        // Set start y1 position
        void Set_Pos_Start_Y(float y1);
        // Set end x2 position
        void Set_Pos_End_X(float x2);
        // Set end y2 position
        void Set_Pos_End_Y(float y2);

        // update unit vector and distance
        void Update(void);

        // start point
        float m_x1;
        float m_y1;
        // end point
        float m_x2;
        float m_y2;
        // unit vector from point 1 to point 2
        float m_ux;
        float m_uy;
        // total distance
        float m_distance;
        // Hold the cinematic camera at this segment's end.
        float m_camera_pause_seconds = 0.0f;
        bool m_camera_ease_in = false;
        bool m_camera_ease_out = false;
        int m_camera_speed_percent = 100;
        std::string m_camera_caption;
        std::string m_camera_cue;
        std::string m_camera_sound;
        int m_camera_sound_percent = 100;
        int m_camera_actor_uid = -1;
        bool m_camera_actor_follows = false;
        bool m_camera_actor_group = false;
        std::string m_camera_actor_path;
        struct ActorTrack {
            int uid = -1;
            std::string path;
            bool follows = true;
        };
        std::vector<ActorTrack> m_camera_actor_tracks;
        std::optional<float> m_camera_actor_rotation;
        std::optional<float> m_camera_actor_scale;
        std::optional<float> m_camera_actor_opacity;
    };

    /* *** *** *** *** *** *** *** Path class *** *** *** *** *** *** *** *** *** *** */

    class Path : public Sprite {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_PATH; }

        // constructor
        Path(SpriteManager* sprite_manager);
        // create from stream
        Path(XmlAttributes& attributes, SpriteManager* sprite_manager);
        static void Normalize_Segment_Sound_Paths(XmlAttributes& attributes);
        // destructor
        virtual ~Path(void);

        // initialize defaults
        void Init(void);
        // copy this sprite
        Path* Create_Copy() const override;

        void Load_From_Savegame(SaveLevelObject* save_object) override;
        bool Save_To_Savegame_XML_Node(xmlpp::Element* node) const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Path"), &Scripting::rtTSC_Scriptable, this));
        }

    private:
        bool Load_Segments(XmlAttributes& attributes);
        void Save_Path_Properties(xmlpp::Element* node) const;

    public:
        // Set the identifier
        void Set_Identifier(const std::string& identifier);
        // Set the showing of the line
        void Set_Show_Line(bool show);
        // Set if we move from the beginning again if reached the end instead of turning around
        void Set_Rewind(bool rewind);

        // Add a link to a path state
        void Create_Link(PathState* path_state);
        // Remove a link to a path state
        void Remove_Link(PathState* path_state);
        // Remove all links
        void Remove_Links(void);

        // Add a segment to the path. Note the segment will be copied
        // and the copy will be used, so Path doesn't take control of
        // your memory management.
        void Add_Segment(PathSegment segment);
        GLPoint Position_At_Progress(float progress) const;

        // update
        virtual void Update(void);
        // draw
        virtual void Draw(SurfaceRequest* request /* = NULL */);

        // if draw is valid for the current state and position
        virtual bool Is_Draw_Valid(void);

        // level editor activation
        static void Add_Editor_Path_Items(CEGUI::Combobox& chooser, const SpriteManager& sprites);
        static void Add_Editor_Actor_Items(CEGUI::Combobox& chooser, const SpriteManager& sprites, const Sprite* excluded);
        static void Select_Editor_Actor(CEGUI::Combobox& chooser, int uid);
        virtual void Editor_Activate(void);
        // level editor deactivation
        virtual void Editor_Deactivate(void);
        // editor state update
        virtual void Editor_State_Update(void);
        // editor identifier text changed event
        bool Editor_Commit_Identifier(const CEGUI::EventArgs& event);
        // editor show line option selected event
        bool Editor_Show_Line_Select(const CEGUI::EventArgs& event);
        // editor move type option selected event
        bool Editor_Move_Type_Select(const CEGUI::EventArgs& event);
        bool Select_Editor_Segment(unsigned int segment);
        // editor selected segment option selected event
        bool Editor_Selected_Segment_Select(const CEGUI::EventArgs& event);
        // button add segment clicked event
        bool Editor_Button_Add_Segment_Clicked(const CEGUI::EventArgs& event);
        // button delete segment clicked event
        bool Editor_Button_Delete_Segment_Clicked(const CEGUI::EventArgs& event);
        // position x1 text changed event
        bool Editor_Pos_X1_Text_Changed(const CEGUI::EventArgs& event);
        // position y1 text changed event
        bool Editor_Pos_Y1_Text_Changed(const CEGUI::EventArgs& event);
        // position x2 text changed event
        bool Editor_Pos_X2_Text_Changed(const CEGUI::EventArgs& event);
        // position y2 text changed event
        bool Editor_Pos_Y2_Text_Changed(const CEGUI::EventArgs& event);
        // set linked path states to move again from start of the current segment
        bool Editor_Set_Segment_Coordinate(const CEGUI::EventArgs& event, void (PathSegment::*setter)(float));

        CEGUI::Combobox* mp_segment_box;
        CEGUI::PushButton* mp_previous_waypoint = nullptr;
        CEGUI::PushButton* mp_next_waypoint = nullptr;
        CEGUI::Editbox* mp_x1_box;
        CEGUI::Editbox* mp_x2_box;
        CEGUI::Editbox* mp_y1_box;
        CEGUI::Editbox* mp_y2_box;
        CEGUI::Spinner* mp_camera_pause = nullptr;
        CEGUI::ToggleButton* mp_camera_ease_in = nullptr;
        CEGUI::ToggleButton* mp_camera_ease_out = nullptr;
        CEGUI::Spinner* mp_camera_speed_percent = nullptr;
        CEGUI::Editbox* mp_camera_caption = nullptr;
        CEGUI::Editbox* mp_camera_cue = nullptr;
        CEGUI::Editbox* mp_camera_sound = nullptr;
        CEGUI::Spinner* mp_camera_sound_percent = nullptr;
        CEGUI::Spinner* mp_camera_actor = nullptr;
        CEGUI::ToggleButton* mp_camera_actor_follows = nullptr;
        CEGUI::ToggleButton* mp_camera_actor_group = nullptr;
        CEGUI::Editbox* mp_camera_actor_path = nullptr;
        CEGUI::Editbox* mp_camera_actor_rotation = nullptr;
        CEGUI::Editbox* mp_camera_actor_scale = nullptr;
        CEGUI::Editbox* mp_camera_actor_opacity = nullptr;

        // string identifier (so objects can link to us)
        std::string m_identifier;
        // move from the beginning again if reached the end instead of turning around
        bool m_rewind;
        // show moving lines ingame if set
        bool m_show_line;

        // line segments
        typedef vector<PathSegment> PathList;
        PathList m_segments;

        // linked path states
        typedef vector<PathState*> PathStateList;
        PathStateList m_linked_path_states;

        // Save to XML node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

    protected:
        virtual std::string Get_XML_Type_Name();

    private:
        // editor color
        Color m_editor_color;
        // editor selected segment
        unsigned int m_editor_selected_segment;
    };


    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
