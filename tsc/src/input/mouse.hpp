/***************************************************************************
 * mouse.h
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

#ifndef TSC_MOUSE_HPP
#define TSC_MOUSE_HPP

#include "../core/global_basic.hpp"
#include "menu_button.hpp"
#include "../objects/movingsprite.hpp"
#include "../core/math/rect.hpp"
#include "../core/math/vector.hpp"
#include <functional>
#include <optional>

namespace TSC {

    /**
     * Determines what happens when the user leftclicks and starts
     * dragging.
     */
    enum DragMode {
        DRAGMODE_SELECTION, //< Select objects.
        DRAGMODE_SECRETAREA //< Draw a secret area,
    };

    /* *** *** *** *** *** *** SelectedObject *** *** *** *** *** *** *** *** *** *** *** */

    class SelectedObject {
    public:
        SelectedObject(void);
        ~SelectedObject(void);

        // base object
        Sprite* m_obj;
        // additional selection mouse position
        int m_mouse_offset_x;
        int m_mouse_offset_y;

        // if user controlled
        bool m_user;
    };

    typedef vector<SelectedObject*> SelectedObjectList;

    /* *** *** *** *** *** *** CopyObject *** *** *** *** *** *** *** *** *** *** *** */

    class CopyObject {
    public:
        CopyObject(void);
        ~CopyObject(void);

        // base object
        Sprite* m_obj;
        int m_editor_group = 0;
    };

    typedef vector<CopyObject*> CopyObjectList;

    /* *** *** *** *** *** *** MouseCursor *** *** *** *** *** *** *** *** *** *** *** */

    class MouseCursor : public MovingSprite {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_MOUSECURSOR; }

        MouseCursor(SpriteManager* sprite_manager);
        virtual ~MouseCursor(void);

        // Bind editor hit-testing and edits to the current scene.
        void Set_Editor_Sprite_Manager(SpriteManager* sprites);
        SpriteManager* Get_Editor_Sprite_Manager() const { return m_editor_sprites; }

        // Set active/visible
        virtual void Set_Active(bool enabled);
        // resets editor features
        void Reset(bool clear_copy_buffer = true);
        // only reset buttons
        inline void Reset_Keys(void)
        {
            m_left = false;
            m_right = false;
            m_middle = false;
        }

        // Handles the Mouse events
        bool Handle_Event(const sf::Event& ev);
        /* GUI handle mouse down function
         * Returns true if GUI handled the event
        */
        bool Handle_Mouse_Down(sf::Mouse::Button button);
        /* GUI handle mouse up function
         * Returns true if GUI handled the event
        */
        bool Handle_Mouse_Up(sf::Mouse::Button button);
        void Lose_Focus();
        /* GUI handle mouse wheel function
         * Returns true if GUI handled the event
         */
        bool Handle_Mouse_Wheel(float delta);
        /* GUI handle mouse move function
         * Returns true if GUI handled the event
         */
        bool Handle_Mouse_Move(const sf::Event& evt);

        /* Set what happens when the user leftclicks and
         * drags.
         */
        void Set_Drag_Mode(DragMode mode);

        // Find an editable sprite at the cursor or the supplied position.
        Sprite* Get_Editor_Sprite_Under_Cursor(float px = 0.0f, float py = 0.0f);

        // Update
        virtual void Update(void);
        // Draw
        virtual void Draw(void);

        // Update the Mouse Position
        void Update_Position(void);
        void Refresh_Position_From_Last_Input();
        // Update the Double Click event
        void Update_Doubleclick(void);

        // Editor left click
        void Left_Click_Down(void);
        // Editor default double left click
        void Double_Click(bool activate = true);

        // ## Hovered Object
        // Set new hovered object
        void Set_Hovered_Object(Sprite* sprite);
        // update the hovered object position
        void Update_Hovered_Object(void);

        // clear hovered object
        inline void Clear_Hovered_Object(void)
        {
            Set_Hovered_Object(NULL);
        }

        // ## Copy Objects
        // Add new copy object
        void Add_Copy_Object(Sprite* sprite);
        void Add_Copy_Objects(SpriteList& spritelist);
        /* Remove a copy_object
         * returns true if removed
        */
        bool Remove_Copy_Object(const Sprite* sprite);
        // clear copy object list
        void Clear_Copy_Objects(void);
        /* returns the position of the first top left copy object
         * if no copy_objects returns 0, 0
        */
        GLVector Get_Copy_Object_Base(float px, float py);
        // paste copy object list
        void Paste_Copy_Objects(float px, float py);

        // ## Selected Objects
        /* Add new selected_object
         * from_user : if the user selected this object
         * Returns true if object got added or changed to user object
        */
        bool Add_Selected_Object(Sprite* sprite, bool from_user = false);
        bool Group_Selected_Objects(bool ungroup);
        void Add_Selected_Objects(SpriteList& spritelist, bool from_user = false);
        /* Remove a selected_object
         * returns true if found and removed
        */
        bool Remove_Selected_Object(const Sprite* sprite, bool no_user = false);
        // Returns all selected objects
        SpriteList Get_Selected_Objects(void);
        /* Gets the area enclosing all selected objects
         * if no objects are selected the rect is empty
        */
        GLRect Get_Selected_Objects_Rect(void);
        // clear selected object list
        void Clear_Selected_Objects(void);
        // updates the selected objects positions
        SpriteList Editor_Group_Members(Sprite* sprite) const;
        bool Add_Selection_Member(Sprite* sprite, bool from_user);
        int Next_Editor_Group() const;
        void Update_Selected_Objects(void);
        // updates the selected object offset to the mouse position
        void Update_Selected_Object_Offset(SelectedObject* obj);

        /* returns true if the given object is a selected_object
         * if only_user is given only check user objects
        */
        bool Is_Selected_Object(const Sprite* sprite, bool only_user = false);
        // deletes the selected objects
        void Delete_Selected_Objects(void);
        // returns the selected objects size
        inline unsigned int Get_Selected_Object_Size(void) const
        {
            return m_selected_objects.size();
        }

        // ## Snap Object
        /* set new_pos of the nearest object in the snap range using the given object as the source
         * returns 0 if no object found
        */
        bool Get_Snap_Pos(GLPoint& new_pos, float snap, SelectedObject* src_obj);
        // update the snap position
        void Update_Snap_Pos(void);
        // Toggle Snap mode
        void Toggle_Snap_Mode(void);

        // ## Active Object
        // Set new active object
        void Set_Active_Object(Sprite* sprite);
        // clear active object
        void Clear_Active_Object(void);

        /* Copies the given object to the given position
         * object is automatically added to the object manager
         * returns the new object
        */
        Sprite* Copy(const Sprite* copy_object, float px, float py) const;
        // Deletes the given Object
        void Delete(Sprite* sprite, bool batch = false);
        // Set the mouse position to the given object
        void Set_Object_Position(SelectedObject* sel_obj);
        bool Undo_Object_Edit();
        bool Toggle_Tile_Paint();
        bool Is_Tile_Paint_Enabled() const { return bool(m_paint_brush); }
        void Move_Selected_Objects(int dx, int dy);
        bool Rotate_Selected_Tiles();
        void Cycle_Selected_Massive_Type();
        bool Replace_Artwork(const SpriteList& sprites, const fs::path& filename);
        void Record_Added_Objects(const SpriteList& objects, Sprite* placing = nullptr);
        void Record_Added_Object_With_Link(Sprite& added, Sprite& owner,
                                           std::function<void(Sprite&, const Sprite&)> restore_link);

        // Draws a rect around the m_hovering_object and selected objects
        void Draw_Object_Rects(void);

        // Start selection mode
        void Start_Selection(void);
        // End selection mode
        void End_Selection(void);
        // update selection mode
        void Update_Selection(void);

        // Toggle Mover mode
        void Toggle_Mover_Mode(void);
        // Updates the Mover Mode
        void Mover_Update(int move_x, int move_y);
        // Updates the editor Mouse
        void Editor_Update(void);

        // current internal mouse position
        // (this is the on-screen coordinate pair, use
        // the inherited m_pos_x and m_pos_y for the in-level coordinates)
        float m_x;
        float m_y;

        // if object selection mode is active
        bool m_selection_mode;
        // selection rect
        GLRect m_selection_rect;
        // Same as selection rect, but no negative dimensions
        GLRect m_normalized_selection_rect;

        // if activated the mouse cursor movement moves the screen
        bool m_mover_mode;
        // The position of the cursor when it entered mover mode
        int m_mover_center_x;
        int m_mover_center_y;
        // fast copy mode
        bool m_fastcopy_mode;

        // if activated the selected object(s) snap to the nearest object
        bool m_snap_to_object_mode;
        // if a snap position was found
        bool m_snap_pos_available;
        // position that is currently being snapped to
        GLPoint m_snap_pos;

        /* selected objects
         * the mouse object is also always a selected object
        */
        SelectedObjectList m_selected_objects;
        // currently colliding object with the mouse
        SelectedObject* m_hovering_object;
        // objects selected for copying
        CopyObjectList m_copy_objects;
        // settings activated object
        Sprite* m_active_object;

        // buttons pressed state
        bool m_left;
        bool m_right;
        bool m_middle;

        // last clicked object
        Sprite* m_last_clicked_object;
        // counter for catching double-clicks
        float m_click_counter;
        // Dragging mode (what happens if dragged)
        DragMode m_dragmode;

    private:
        void Update_Position(sf::Vector2i window_position);
        sf::Vector2i m_last_window_position;
#ifdef __APPLE__
        MenuButton m_menu_left;
#endif
        Sprite* Find_Editor_Sprite(const GLRect& mouse_rect);
        SpriteManager* m_editor_sprites;

        enum class EditKind { Move, Delete, Add, Rotate, MassiveType, Artwork };

        struct CollisionState {
            MassiveType type = MASS_PASSIVE;
            ArrayType array = ARRAY_UNDEFINED;
            float depth = 0.0f;
            float editor_depth = 0.0f;
            bool can_be_ground = false;
            std::size_t order = 0;

            bool Matches(const Sprite& sprite) const;
        };

        struct ArtworkState {
            explicit ArtworkState(const Sprite& sprite);
            void Restore(Sprite& sprite) &&;

            GLSurface* image;
            GLSurface* start_image;
            float start_width;
            float start_height;
            ImageSet::SurfaceList frames;
            ImageSet::NameMap ranges;
            std::string filename;
            std::string name;
            std::string editor_tags;
            int current_frame;
            int first_frame;
            int last_frame;
            uint32_t animation_counter;
            uint32_t animation_update;
            bool animated;
            bool missing_artwork;
        };

        struct AddedObjectLink {
            Sprite* owner;
            int uid;
            std::function<void(Sprite&, const Sprite&)> restore;
        };

        struct ObjectEdit {
            Sprite* sprite;
            int uid;
            GLPoint before;
            GLPoint after;
            EditKind kind = EditKind::Move;
            bool was_active = false;
            int old_rotation = 0;
            int new_rotation = 0;
            CollisionState old_collision{};
            CollisionState new_collision{};
            std::unique_ptr<ArtworkState> old_artwork{};
            std::string new_artwork{};
            std::optional<AddedObjectLink> added_link{};
        };

        bool Is_Edit_Object_Present(const Sprite* sprite, int uid) const;
        void Finalize_Deleted_Objects(const std::vector<ObjectEdit>& edit);
        void Record_Object_Edit(std::vector<ObjectEdit>& edit);
        bool Finish_Left_Button_Action();
        void Finish_Object_Drag();
        void Paint_To_Cursor();
        void Paint_Cell(sf::Vector2i cell);

        std::unique_ptr<Sprite> m_paint_brush;
        bool m_painting = false;
        bool m_has_paint_cell = false;
        sf::Vector2i m_paint_cell{};
        std::vector<ObjectEdit> m_paint_edit;

        void Detach_Editor_Object(Sprite* sprite);
        Sprite* m_placing_object = nullptr;
        std::vector<ObjectEdit> m_current_drag;
        std::vector<ObjectEdit> m_current_deletion;
        std::vector<std::vector<ObjectEdit>> m_drag_history;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

// The Mouse
    extern MouseCursor* pMouseCursor;

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
