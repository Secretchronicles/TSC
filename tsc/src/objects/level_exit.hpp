/***************************************************************************
 * level_exit.h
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

#ifndef TSC_LEVEL_EXIT_HPP
#define TSC_LEVEL_EXIT_HPP

#include <memory>

#include "../core/global_basic.hpp"
#include "../objects/movingsprite.hpp"
#include "../core/camera.hpp"
#include "../scripting/objects/specials/mrb_level_exit.hpp"

namespace TSC {

    /* *** *** *** *** *** *** *** Level Exit types *** *** *** *** *** *** *** *** *** *** */

    enum LevelExitType {
        LEVEL_EXIT_BEAM = 0,    // no animation ( f.e. a door or hole )
        LEVEL_EXIT_WARP = 1,    // rotated player moves slowly into the destination direction
        LEVEL_EXIT_TELEPORT = 2
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

    /* Level exit
     * or if a destination or entry is given it gets you there
    */
    class LevelExit : public MovingSprite {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_LEVEL_EXIT; }

        // constructor
        LevelExit(SpriteManager* sprite_manager);
        // create from stream
        LevelExit(XmlAttributes& attributes, SpriteManager* sprite_manager);
        static void Upgrade_Camera_Motion(XmlAttributes& attributes, int engine_version);
        // destructor
        virtual ~LevelExit(void);

        // init defaults
        void Init(void);
        // copy this sprite
        LevelExit* Create_Copy() const override;

        // Set direction
        virtual void Set_Direction(const ObjectDirection dir, bool initial = true);

        virtual void Set_Massive_Type(MassiveType type);

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "LevelExit"), &Scripting::rtTSC_Scriptable, this));
        }

        // draw
        virtual void Draw(SurfaceRequest* request = NULL);

        // Activate
        void Activate(void);
        bool Can_Activate() const;
        std::weak_ptr<LevelExit*> Get_Activation_Handle();

        // Set the type
        void Set_Type(LevelExitType exit_type);
        // Set the camera motion (only used when destination level is the same level)
        void Set_Camera_Motion(CameraMovement camera_motion);

        // Set the destination level
        void Set_Level(std::string filename);
        // Return the destination level name
        std::string Get_Level() const;
        // Return the destination level's file path
        boost::filesystem::path Get_Level_Path();

        // Set the destination entry
        void Set_Entry(const std::string& entry_name);

        // Set the return level
        void Set_Return_Level(const std::string& filename);
        // Set the return entry
        void Set_Return_Entry(const std::string& entry);
        // Set name of the exit
        void Set_Exit_Name(const std::string& name);

        /* Set the path identifier
         * only used if motion type is path
        */
        void Set_Path_Identifier(const std::string& identifier);
        void Update_Local_Path_Reference(const std::string& level, const std::string& previous,
                                         const std::string& identifier);

        // if draw is valid for the current state and position
        virtual bool Is_Draw_Valid(void);

        // editor activation
        virtual void Editor_Activate(void);
        // editor deactivation
        virtual void Editor_Deactivate(void);
        // editor state update
        virtual void Editor_State_Update(void);
        bool Editor_Type_Select(const CEGUI::EventArgs& event);
        // editor direction option selected event
        bool Editor_Direction_Select(const CEGUI::EventArgs& event);
        // editor motion option selected event
        bool Editor_Motion_Select(const CEGUI::EventArgs& event);
        // editor destination level text changed event
        bool Editor_Destination_Level_Text_Changed(const CEGUI::EventArgs& event);
        // editor destination entry text changed event
        bool Editor_Destination_Entry_Text_Changed(const CEGUI::EventArgs& event);
        // editor return level text changed event
        bool Editor_Return_Level_Text_Changed(const CEGUI::EventArgs& event);
        // editor return entry text changed event
        bool Editor_Return_Entry_Text_Changed(const CEGUI::EventArgs& event);
        // editor level exit name text changed event
        bool Editor_Exit_Name_Text_Changed(const CEGUI::EventArgs& event);
        // editor path identifier text changed event
        bool Editor_Path_Identifier_Text_Changed(const CEGUI::EventArgs& event);

        CEGUI::Editbox* mp_path_ident_box;
        CEGUI::Editbox* mp_destination_level_box;

        // level exit type
        LevelExitType m_exit_type;
        // motion type
        CameraMovement m_exit_motion;
        // destination level name (not path)
        std::string m_dest_level;
        // destination entry
        std::string m_dest_entry;
        // return level name
        std::string m_return_level;
        // return entry
        std::string m_return_entry;
        // string identifier of the linked path
        std::string m_path_identifier;
        // Name of the exit itself (used to determine path on the world map)
        std::string m_exit_name;

        // editor type color
        Color m_editor_color;

        // Save to node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);
        virtual std::string Create_Name(void) const;

    private:
        std::shared_ptr<LevelExit*> m_activation_handle;
        bool m_activation_in_progress = false;
        void Play_Finish_Animation() const;

        void Refresh_Color(void);

    protected:
        // save to stream
        virtual std::string Get_XML_Type_Name();
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
