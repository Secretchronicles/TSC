/***************************************************************************
 * sprite.h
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

#ifndef TSC_SPRITE_HPP
#define TSC_SPRITE_HPP

#include "../core/global_game.hpp"
#include "../core/math/rect.hpp"
#include "../video/video.hpp"
#include "../video/img_set.hpp"
#include "../core/collision.hpp"
#include "../scripting/scriptable_object.hpp"
#include "../scripting/scripting.hpp"
#include "../scripting/objects/sprites/mrb_sprite.hpp"

namespace TSC {

    class MovingSprite;
    class LevelPlayer;

    /* *** *** *** *** *** *** *** CollidingSprite *** *** *** *** *** *** *** *** *** *** */

    class CollidingSprite: public Scripting::ScriptableObject {
    public:
        CollidingSprite(SpriteManager* sprite_manager);
        CollidingSprite(const CollidingSprite&) = delete;
        CollidingSprite& operator=(const CollidingSprite&) = delete;
        virtual ~CollidingSprite(void);

        /// Set the parent sprite manager.
        virtual void Set_Sprite_Manager(SpriteManager* sprite_manager);

        // Handle collision data
        void Handle_Collisions(void);
        /* Create a collision object
         * base : base/origin object
         * col : colliding object ( needed for the collision direction )
         * valid_type : validation type
        */
        ObjectCollision* Create_Collision_Object(const Sprite* base, Sprite* col, CollisionValidType valid_type) const;
        /* Add a collision object to the collision list
         * returns true if successful
         * add_if_new : add the collision only if the collision object doesn't already collide with us and is deleted if it does
         */
        bool Add_Collision(ObjectCollision* collision, bool add_if_new = false);
        /* Add the collision objects to the collision list
         * add_if_new : add each collision only if the collision object doesn't already collide with us and is deleted if it does
         */
        void Add_Collisions(ObjectCollisionType* col_list, bool add_if_new = false);

        // Delete the given collision from the list
        void Delete_Collision(ObjectCollision* collision);
        // Delete the last collision
        void Delete_Last_Collision(void);
        /* Check if a collision is active in the given direction
         * and returns the collision object number else -1
         */
        int Is_Collision_In_Direction(const ObjectDirection dir) const;
        // Returns the first added collision
        inline ObjectCollision* Get_First_Collision(void) const
        {
            // no collision available
            if (m_collisions.empty()) {
                return NULL;
            }

            return *m_collisions.begin();
        };
        /* Returns the last added collision
         * if only_blocking is set only movement blocking collisions are returned
        */
        ObjectCollision* Get_Last_Collision(bool only_blocking = false) const;
        std::uint64_t Get_Collision_Id() const { return m_collision_id; }
        bool Is_Collision_Included(std::uint64_t id) const;
        // Clear the Collision list
        void Clear_Collisions(void);
        // Discard both outgoing and incoming contacts from before a discontinuous change.
        void Invalidate_Collisions();

        // default collision handler
        virtual void Handle_Collision(ObjectCollision* collision);
    protected:
        // collision from player
        virtual void Handle_Collision_Player(ObjectCollision* /*collision*/) {};
        // collision from an enemy
        virtual void Handle_Collision_Enemy(ObjectCollision* /*collision*/) {};
        // collision with massive
        virtual void Handle_Collision_Massive(ObjectCollision* /*collision*/) {};
        // collision with passive
        virtual void Handle_Collision_Passive(ObjectCollision* /*collision*/) {};
        // collision with lava
        virtual void Handle_Collision_Lava(ObjectCollision* /*collision*/) {};
        /**
         * \brief collision from a box below.
         *
         * This is called on your object when it
         * is on top of a box that is being activated currently; in 90%
         * of the cases `cdirection' will be DIR_BOTTOM as the box is below
         * you. Still, it moves around a little bit so you may also get
         * another direction. The player argument names the actor receiving
         * credit for the hit and can be null.
         */
        virtual void Handle_Collision_Box(ObjectDirection /*cdirection*/, GLRect* /*r2*/, LevelPlayer* /*player*/) {};

        // A box dispatches this collision to the sprite it moves against.
        static void Dispatch_Box_Collision(CollidingSprite& target, ObjectDirection direction, GLRect* bounds, LevelPlayer* player)
        {
            target.Handle_Collision_Box(direction, bounds, player);
        }

    public:
        // the parent sprite manager
        SpriteManager* m_sprite_manager;
        // object collision list
        ObjectCollisionList m_collisions;

    private:
        friend class SpriteManager;
        std::uint64_t m_collision_id;
    };

    /* *** *** *** *** *** *** *** Sprite *** *** *** *** *** *** *** *** *** *** */

    class Sprite : public CollidingSprite, public ImageSet {
    public:
        // constructor
        Sprite(SpriteManager* sprite_manager, const std::string type_name = "sprite");
        // create from stream
        Sprite(XmlAttributes& attributes, SpriteManager* sprite_manager, const std::string type_name = "sprite");
        static void Upgrade_Artwork_Paths(XmlAttributes& attributes, int engine_version);
        // Position correction for straight pipes in levels older than version 22.
        static GLPoint Legacy_Pipe_Offset(fs::path image, int engine_version);
        // Position offset applied by the pre-23 terrain loader.
        static float Legacy_Terrain_Y_Offset(const fs::path& image);
        // The extra pieces of a pre-31 jungle slope, in loader insertion order.
        static std::vector<std::pair<std::string, float>> Legacy_Jungle_Slope_Tiles(const fs::path& image, float x);
        // destructor
        virtual ~Sprite(void);
        void Set_Sprite_Manager(SpriteManager* sprite_manager) override;

        // initialize defaults
        virtual void Init(void);
        /* late initialization
         * this needs linked objects to be already loaded
        */
        virtual void Init_Links(void) {};
        /// Copy this sprite through its class-specific factory and preserve common state.
        Sprite* Copy() const;

        /// Save the level below the given XML node.
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

        // load from savegame
        virtual void Load_From_Savegame(SaveLevelObject* save_object);
        // save to savegame
        virtual bool Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const;

        // Read or change the artwork of a basic sprite.
        boost::filesystem::path Get_Artwork_Path() const;
        bool Set_Artwork(const boost::filesystem::path& filename);
        float Get_Conveyor_Speed() const { return m_conveyor_speed; }

        /// Sets the image for drawing
        virtual void Set_Image(GLSurface* new_image, bool new_start_image = false, bool del_img = false);
        virtual void Set_Image_Set_Image(GLSurface* new_image, bool new_startimage /* = false */)
        {
            Set_Image(new_image, new_startimage, false);
        }

        // Legacy numeric code for this class at the save boundary.
        virtual SpriteType Get_Save_Type() const { return TYPE_UNDEFINED; }

        virtual std::string Get_Identity()
        {
            std::stringstream ss;
            ss << "sprite type " << Get_Save_Type() << ", name " << m_name.c_str();
            return ss.str();
        }

        /* Set if the camera should be ignored
         * default : disabled
        */
        void Set_Ignore_Camera(bool enable = false);
        /* set if spawned
         * if set it is not saved in the level/world file
        */
        virtual void Set_Spawned(bool enable = false)
        {
            m_spawned = enable;
        };
        /*
         * set if suppressed on saving
         * if set it is not saved in the savegame file,
         * even if it Set_Spawned() is set.
         */
        void Set_Suppress_Save(bool suppress = false)
         {
             m_suppress_save = suppress;
         }

        // Sets the Position
        void Set_Pos(float x, float y, bool new_startpos = false);
        // Visual previews can relocate a sprite without altering ground contacts.
        void Set_Runtime_Pos(float x, float y, bool update_ground_contacts = true);
        void Set_Pos_X(float x, bool new_startpos = false);
        void Set_Pos_Y(float y, bool new_startpos = false);
        // Set if active
        virtual void Set_Active(bool enabled);
        /* Set the shadow
         * if position is set to 0 the shadow is disabled
        */
        inline void Set_Shadow(const Color& shadow, const float pos)
        {
            Set_Shadow_Pos(pos);
            Set_Shadow_Color(shadow);
        };
        /* Set the shadow position
         * if set to 0 the shadow is disabled
        */
        inline void Set_Shadow_Pos(const float pos)
        {
            m_shadow_pos = pos;
        };
        // Set the shadow color
        inline void Set_Shadow_Color(const Color& shadow)
        {
            m_shadow_color = shadow;
        };
        // Set image color
        inline void Set_Color(const uint8_t red_value, const uint8_t green_value, const uint8_t blue_value, const uint8_t alpha = 255)
        {
            m_color.red = red_value;
            m_color.green = green_value;
            m_color.blue = blue_value;
            m_color.alpha = alpha;
        };
        inline void Set_Color(const Color& col)
        {
            m_color = col;
        };

        /// Set a Color Combination ( GL_ADD, GL_MODULATE or GL_REPLACE )
        void Set_Color_Combine(const float red_value, const float green_value, const float blue_value, const GLint com_type);

        /** Set if rotation affects the collision rect
         * only supports 90° steps currently
         * if enabled col_pos, col_rect and rect must be reset manually before changing rotation
        */
        inline void Set_Rotation_Affects_Rect(bool enable = false)
        {
            m_rotation_affects_rect = enable;
        };
        /** Set the rect rotation
         * does not reset col_pos, col_rect and rect before rotation
         * default : disabled
        */
        inline void Update_Rect_Rotation(void)
        {
            // Z must be first for correct rotation ( see Eato )
            Update_Rect_Rotation_Z();
            Update_Rect_Rotation_X();
            Update_Rect_Rotation_Y();
        };
        // Set the X rect rotation
        inline void Update_Rect_Rotation_X(void)
        {
            // mirror
            if (Get_Rotation_X() >= 180.0f) {
                m_col_pos.m_y = m_rect.m_h - (m_col_rect.m_h + m_col_pos.m_y);
            }
        };
        // Set the Y rect rotation
        inline void Update_Rect_Rotation_Y(void)
        {
            // mirror
            if (Get_Rotation_Y() >= 180.0f) {
                m_col_pos.m_x = m_rect.m_w - (m_col_rect.m_w + m_col_pos.m_x);
            }
        }
        // Set the Z rect rotation
        void Update_Rect_Rotation_Z(void);

        float Get_Rotation_X() const { return m_vertical_axis.Degrees(); }
        float Get_Rotation_Y() const { return m_horizontal_axis.Degrees(); }
        float Get_Start_Rotation_X() const { return m_start_vertical_axis.Degrees(); }
        float Get_Start_Rotation_Y() const { return m_start_horizontal_axis.Degrees(); }
        bool Is_Mirrored_Horizontally() const { return m_horizontal_axis.mirrored; }
        void Set_Mirrored_Horizontally(bool mirror, bool new_start_rot = false)
        {
            Set_Rotation_Y(mirror ? 180.0f : 0.0f, new_start_rot);
        }
        void Set_Mirrored_Vertically(bool mirror, bool new_start_rot = false)
        {
            Set_Rotation_X(mirror ? 180.0f : 0.0f, new_start_rot);
        }

        // Set the X rotation
        void Set_Rotation_X(float rot, bool new_start_rot = false);
        // Set the Y rotation
        void Set_Rotation_Y(float rot, bool new_start_rot = false);
        // Set the Z rotation
        void Set_Rotation_Z(float rot, bool new_start_rot = false);
        // Set the rotation
        inline void Set_Rotation(float x, float y, float z, bool new_start_rot = false)
        {
            Set_Rotation_X(x, new_start_rot);
            Set_Rotation_Y(y, new_start_rot);
            Set_Rotation_Z(z, new_start_rot);
        };

        bool Rotate_Tile_Clockwise();

        // Add X rotation
        inline void Add_Rotation_X(float rot)
        {
            Set_Rotation_X(Get_Rotation_X() + rot);
        };
        // Add Y rotation
        inline void Add_Rotation_Y(float rot)
        {
            Set_Rotation_Y(Get_Rotation_Y() + rot);
        };
        // Add Z rotation
        inline void Add_Rotation_Z(float rot)
        {
            Set_Rotation_Z(m_rotation + rot);
        };
        // Add rotation
        inline void Add_Rotation(float x, float y, float z)
        {
            Set_Rotation_X(Get_Rotation_X() + x);
            Set_Rotation_Y(Get_Rotation_Y() + y);
            Set_Rotation_Z(m_rotation + z);
        };

        /**
         * Set if scale affects the collision rect.
         * default : disabled
         *
         * \param enable
         *   if enabled previous scale is always undone from rect before setting the new value
        */
        inline void Set_Scale_Affects_Rect(const bool enable = false)
        {
            m_scale_affects_rect = enable;
        };
        /* Set which directions of the image get scaled
         * if all are set scaling is centered and if all are not set scaling is disabled
         * todo : if enabled with scale_affects_rect it should also scale the rect position
        */
        inline void Set_Scale_Directions(const bool up = false, const bool down = true, const bool left = false, const bool right = true)
        {
            m_scale_up = up;
            m_scale_down = down;
            m_scale_left = left;
            m_scale_right = right;
        };
        // Set the scale
        void Set_Scale_X(const float scale, const bool new_startscale = false);
        void Set_Scale_Y(const float scale, const bool new_startscale = false);
        inline void Set_Scale(const float scale, const bool new_startscale = false)
        {
            Set_Scale_X(scale, new_startscale);
            Set_Scale_Y(scale, new_startscale);
        };

        // Add scale
        inline void Add_Scale_X(const float val)
        {
            Set_Scale_X(m_scale_x + val);
        };
        inline void Add_Scale_Y(const float val)
        {
            Set_Scale_Y(m_scale_y + val);
        };
        inline void Add_Scale(const float val)
        {
            Set_Scale_X(m_scale_x + val);
            Set_Scale_Y(m_scale_y + val);
        };

        // Set this sprite on top of the given one
        void Set_On_Top(const Sprite* sprite, bool optimize_hor_pos = true);

        /**
         * Return the object that will be placed in the UIDS hash
         * for this sprite. Be sure to override in relevant subclasses.
         * See mrb_uids.cpp for a lengthy explanation.
         */
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Sprite"), &Scripting::rtTSC_Scriptable, this));
        }

        /* Move this object
         * real : if set the speedfactor is not used
        */
        virtual void Move(float move_x, float move_y, const bool real = false);

        // default collision and movement handling
        virtual void Collide_Move(void) {};

        // Update the position rect values
        virtual void Update_Position_Rect(void);
        // default update, derived updates should not call this again if they also call Update_Animation()
        virtual void Update(void) { Update_Animation(); };
        /* late update
         * use if it is needed that other objects are already updated
        */
        virtual void Update_Late(void) {};
        // update drawing validation
        virtual void Update_Valid_Draw(void);
        // update updating validation
        virtual void Update_Valid_Update(void);

        /* Draw
        * if request is NULL automatically creates the request
        */
        virtual void Draw(SurfaceRequest* request = NULL);
        /* draws the image only.
         * using start/editor data if editor is enabled.
        */
        void Draw_Image(SurfaceRequest* request = NULL) const;
        /* draws the image only.
         * doesn't check if draw is valid and requires a set drawing request
         * does not use start/editor data even if editor is enabled.
        */
        void Draw_Image_Normal(SurfaceRequest* request = NULL) const;
        /* draws the image only.
         * doesn't check if draw is valid and requires a set drawing request
         * uses start/editor data even if editor is disabled.
        */
        void Draw_Image_Editor(SurfaceRequest* request = NULL) const;

        /// Set the massive type.
        virtual void Set_Massive_Type(MassiveType type);

        // Check if this sprite is on top of the given object
        bool Is_On_Top(const Sprite* obj) const;

        // if the sprite is visible on the screen
        bool Is_Visible_On_Screen(void) const;
        // if this is in range of the maximum camera distance
        bool Is_In_Range(void) const;
        // if update is valid for the current state
        virtual bool Is_Update_Valid();
        // if draw is valid for the current state and position
        virtual bool Is_Draw_Valid(void);

        // A plain Sprite is editable artwork. Specialized sprites own their appearance.
        bool Is_Basic_Sprite() const;
        // returns true if this is a sprite that is in the sprite manager
        virtual bool Is_Sprite_Managed(void) const
        {
            if (m_sprite_array == ARRAY_MASSIVE || m_sprite_array == ARRAY_PASSIVE || m_sprite_array == ARRAY_ENEMY || m_sprite_array == ARRAY_ACTIVE || m_sprite_array == ARRAY_LAVA) {
                return true;
            }

            return false;
        };

        /* set this sprite to destroyed and completely disable it
         * sprite is still in the sprite manager but only to get possibly replaced
        */
        virtual void Destroy(void);

        // editor activation
        virtual void Editor_Activate(void);
        // editor deactivation
        virtual void Editor_Deactivate(void);
        // editor init
        void Editor_Init(bool center_config = false);
        // editor state update
        virtual void Editor_State_Update(void) {};

        // editor image text changed event
        bool Editor_Image_Text_Changed(const CEGUI::EventArgs& event);

        /// current image used for drawing
        GLSurface* m_image;
        /// editor and first image
        GLSurface* m_start_image;
        /// image filename
        std::string m_image_filename;
        bool m_missing_artwork = false;

        /// complete image rect
        GLRect m_rect;
        /// editor and first image rect
        GLRect m_start_rect;
        /// collision rect
        GLRect m_col_rect;
        /// collision start point
        GLPoint m_col_pos;

        /// current position
        float m_pos_x;
        float m_pos_y;
        float m_pos_z;
        /// start position
        float m_start_pos_x;
        float m_start_pos_y;
        /** editor z position
         * it's only used if not 0
        */
        float m_editor_pos_z;

        /// if set rotation not only affects the image but also the rectangle
        bool m_rotation_affects_rect;
        /// Initial editor rotation and current rotation around the screen-normal axis.
        float m_start_rotation;
        float m_rotation;

        /// if set scale not only affects the image but also the rectangle
        bool m_scale_affects_rect;
        /** which parts of the image get scaled
         * if all are set scaling is centered
        */
        bool m_scale_up;
        bool m_scale_down;
        bool m_scale_left;
        bool m_scale_right;
        /// editor and start scale
        float m_start_scale_x;
        float m_start_scale_y;
        /// scale
        float m_scale_x;
        float m_scale_y;

        /// color
        Color m_color;
        bool m_has_cinematic_pose = false;
        /// combine type
        GLint m_combine_type;
        /// combine color
        float m_combine_color[3];

        /// internal type name
        const std::string m_type_name;
        /// sprite array type
        ArrayType m_sprite_array;
        /// massive collision type
        MassiveType m_massive_type;
        MassiveType m_start_massive_type = MASS_PASSIVE;

        /// sprite editor tags. Only populated and used in relation
        /// with the editor's object menu. See
        /// Editor::load_special_items() function. In normal
        /// gameplay, this is empty.
        std::string m_editor_tags;

        /// true if not using the camera position
        bool m_no_camera;
        /// if true we are active and can be updated and drawn
        bool m_active;
        bool m_blowable = false;
        int m_editor_group = 0;
        /// if spawned
        bool m_spawned;
        /// enable to prevent a spawned object from being saved
        bool m_suppress_save;
        /// maximum distance to the camera to get updated
        unsigned int m_camera_range;
        /// can be used as ground object
        bool m_can_be_ground;

        /// delete the given image when it gets unloaded
        bool m_delete_image;
        /// if this can not be auto-deleted because the object is controlled from elsewhere
        bool m_disallow_managed_delete;
        /** if true this sprite is not used anywhere anymore
         * and is ready to be replaced with a new sprite
         * should not be used for objects needed by the editor
         * should be used for not active spawned objects
        */
        bool m_auto_destroy;
        // Keep this deleted object in its slot until editor undo is resolved.
        bool m_editor_undo_deleted = false;
        /// shadow position
        float m_shadow_pos;
        /// shadow color
        Color m_shadow_color;

        /// if drawing is valid
        bool m_valid_draw;
        /// if updating is valid
        bool m_valid_update;

        /// ID to uniquely identify this sprite (UIDS[idhere] uses this)
        int m_uid;
        // Identity from the level XML, independent of changes made by scripts.
        int m_authored_uid = -1;
        // Position in the authored XML and in the objects emitted by that tag.
        int m_authored_tag = 0;
        int m_authored_part = 0;

        static const float m_pos_z_passive_start; ///< Start Z position for passive elements
        static const float m_pos_z_massive_start; ///< Start Z position for massive elements
        static const float m_pos_z_front_passive_start; ///< Start Z position for front passive elements
        static const float m_pos_z_halfmassive_start; ///< Start Z position for half-massive elements
        static const float m_pos_z_player; // Z position for the level player
        static const float m_pos_z_delta; // Minimum possible Z difference (i.e. one Z step).

        /// Name as shown in the editor.
        virtual std::string Create_Name() const;

    protected:
        /// Construct the class-specific copy, or return null if it cannot be copied.
        virtual Sprite* Create_Copy() const;

        bool Can_Update_In_Range() const;
        void Release_Riders();
        virtual bool Saves_Position_And_Active_State() const { return false; }
        void Restore_Saved_Position(SaveLevelObject& save);
        bool Save_Changed_Position(xmlpp::Element* node) const;

        /// visible main name component for the user.
        /// Additions such as direction are added behind this.
        std::string m_name;

        /// XML type property.
        virtual std::string Get_XML_Type_Name();

    protected:
        // Facing updates are applied before the next collision rectangle update.
        void Set_Facing_Mirror(bool mirror) { m_horizontal_axis = {mirror, 0.0f}; }
        void Remember_Facing() { m_start_horizontal_axis = m_horizontal_axis; }

    private:
        friend class MouseCursor;
        friend class SpriteManager;
        friend class MovingSprite;

        bool Draws_Cinematic_Preview() const;
        std::vector<MovingSprite*> m_ground_riders;

        SpriteManager* m_player_scene = nullptr;

        struct AxisRotation {
            bool mirrored = false;
            float tilt = 0.0f;

            float Degrees() const { return mirrored ? 180.0f : tilt; }
            static AxisRotation From_Degrees(float degrees);
        };

        AxisRotation m_vertical_axis;
        AxisRotation m_horizontal_axis;
        AxisRotation m_start_vertical_axis;
        AxisRotation m_start_horizontal_axis;

    protected:
        // Rotate the drawn sprite and its bounds together in quarter turns.
        void Set_Tile_Rotation(int degrees);

    private:
        void Update_Tile_Bounds();

        int m_tile_rotation = 0;
        float m_conveyor_speed = 0.0f;
    };

    typedef vector<Sprite*> SpriteList;

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
