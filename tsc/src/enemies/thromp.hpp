/***************************************************************************
 * thromp.h
 *
 * Copyright © 2006 - 2011 Florian Richter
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

#ifndef TSC_THROMP_HPP
#define TSC_THROMP_HPP

#include "../enemies/enemy.hpp"
#include "../scripting/objects/enemies/mrb_thromp.hpp"

namespace TSC {

    /* *** *** *** *** *** Thromp *** *** *** *** *** *** *** *** *** *** *** *** */
    /* The Falling Stones
    */
    class Thromp : public Enemy {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_THROMP; }

        // constructor
        Thromp(SpriteManager* sprite_manager);
        // create from stream
        Thromp(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~Thromp(void);

        // init defaults
        void Init(void);
        // copy
        Thromp* Create_Copy() const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Thromp"), &Scripting::rtTSC_Scriptable, this));
        }


        // load from savegame
        virtual void Load_From_Savegame(SaveLevelObject* save_object);
        // save to savegame
        virtual bool Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const;

        // Set the image directory. `dir' must be relative to the pixmaps/ directory.
        void Set_Image_Dir(boost::filesystem::path dir);
        // Set Direction
        virtual void Set_Direction(const ObjectDirection dir, bool initial = true);
        // Formats before 25 allowed additional travel after clamping the authored distance.
        static float Upgrade_Legacy_Max_Distance(XmlAttributes& attributes);
        // Set Max Distance
        void Set_Max_Distance(float nmax_distance);
        // Set the Speed
        void Set_Speed(float val);

        // Move to destination direction
        void Activate(void);
        // Move back to the original position
        bool Move_Back(void);

        /* downgrade state ( if already the weakest state it dies )
         * force : usually dies or a complete downgrade
        */
        virtual void DownGrade(bool force = false);
        // special normal dying animation
        virtual void Update_Normal_Dying(void);

        // update
        virtual void Update(void);
        // draw
        virtual void Draw(SurfaceRequest* request = NULL);

        // update images
        void Update_Images(void);
        // update destination velocity from the speed
        void Update_Dest_Vel(void);
        // update the distance rect
        void Update_Distance_Rect(void);
        // Get the final distance rect
        GLRect Get_Final_Distance_Rect(void) const;

        // Generates Smoke Particles
        void Generate_Smoke(unsigned int amount = 20) const;

        // if draw is valid for the current state and position
        virtual bool Is_Draw_Valid(void);

        /* Validate the given collision object
         * returns 0 if not valid
         * returns 1 if an internal collision with this object is valid
         * returns 2 if the given object collides with this object (blocking)
        */
        virtual CollisionValidType Validate_Collision(Sprite* obj);
    protected:
        // collision from player
        virtual void Handle_Collision_Player(ObjectCollision* collision);
        // collision from an enemy
        virtual void Handle_Collision_Enemy(ObjectCollision* collision);
        // collision with massive
        virtual void Handle_Collision_Massive(ObjectCollision* collision);
    public:
        // handle moved out of Level event
        virtual void Handle_out_of_Level(ObjectDirection dir);

        // editor activation
        virtual void Editor_Activate(void);
        // editor direction option selected event
        bool Editor_Direction_Select(const CEGUI::EventArgs& event);
        // editor image dir text changed event
        bool Editor_Image_Dir_Text_Changed(const CEGUI::EventArgs& event);
        // editor max distance text changed event
        bool Editor_Max_Distance_Text_Changed(const CEGUI::EventArgs& event);
        // editor speed text changed event
        bool Editor_Speed_Text_Changed(const CEGUI::EventArgs& event);

        // image directory
        boost::filesystem::path m_img_dir;
        // speed
        float m_speed;
        // destination direction velocity
        float m_dest_velx, m_dest_vely;
        // maximum distance from the startposition
        float m_max_distance;

        // moving back to the original position
        bool m_move_back;
        // distance rect to end position
        GLRect m_distance_rect;

        // Save to XML node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);
        virtual std::string Create_Name(void) const;

    protected:

        virtual std::string Get_XML_Type_Name();
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
