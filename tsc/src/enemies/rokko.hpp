/***************************************************************************
 * rokko.h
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

#ifndef TSC_ROKKO_HPP
#define TSC_ROKKO_HPP

#include "../enemies/enemy.hpp"
#include "../scripting/objects/enemies/mrb_rokko.hpp"

namespace TSC {

    /* *** *** *** *** *** *** Rokko *** *** *** *** *** *** *** *** *** *** *** */
    /*  A giant, slow-moving bullet
     */
    class Rokko : public Enemy {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_ROKKO; }

        // constructor
        Rokko(SpriteManager* sprite_manager);
        // create from stream
        Rokko(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~Rokko(void);

        // init defaults
        void Init(void);
        // copy
        Rokko* Create_Copy() const override;

        // load from savegame
        virtual void Load_From_Savegame(SaveLevelObject* save_object);
        bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Rokko"), &Scripting::rtTSC_Scriptable, this));
        }


        // Set Direction
        virtual void Set_Direction(const ObjectDirection dir, bool new_start_direction = true);
        // set flying speed
        void Set_Speed(float nspeed);
        // Set max detection distance for the front
        void Set_Max_Distance_Front(float distance);
        // Set max detection distance for the sides
        void Set_Max_Distance_Sides(float distance);
        // Set if Rokko self-activates if Alex is nearby
        // (default is to self-activate).
        void Set_Manual(bool manual);
        bool Get_Manual();
        // activate
        void Activate(bool with_sound = true);

        /* downgrade state ( if already weakest state : dies )
         * force : usually dies or a complete downgrade
        */
        virtual void DownGrade(bool force = false);
        // special dying animations
        virtual void Update_Normal_Dying(void);
        virtual void Update_Instant_Dying(void);

        // update
        virtual void Update(void);
        // draw
        virtual void Draw(SurfaceRequest* request = NULL);

        // Get the final distance rect
        GLRect Get_Final_Distance_Rect(void) const;

        // Generates Smoke Particles
        void Generate_Smoke(unsigned int amount = 10) const;
        // Generates Spark Particles
        void Generate_Sparks(unsigned int amount = 5) const;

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
    public:
        // handle moved out of Level event
        virtual void Handle_out_of_Level(ObjectDirection dir);

        // editor activation
        virtual void Editor_Activate(void);
        // editor direction option selected event
        bool Editor_Direction_Select(const CEGUI::EventArgs& event);
        // editor speed text changed event
        bool Editor_Speed_Text_Changed(const CEGUI::EventArgs& event);

        // smoke particle counter
        float m_smoke_counter;
        // flying speed
        float m_speed;
        // maximum and minimum detection distance for the front
        float m_max_distance_front;
        float m_min_distance_front;
        // maximum detection distance for the sides
        float m_max_distance_sides;

        // Save to XML node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);

    protected:

        virtual std::string Get_XML_Type_Name();
    private:
        void Update_Position_Rect(void) override;

        // If this is set, Rokko won’t go off if Alex comes.
        // You have to call Activate() manually.
        bool m_manual;

        // image indexes
        int m_break_end;

        // m_pos_z_delta caused a weird graphical z pos bug with an ATI card.
        // This variable corrects for that.
        static const float m_corrected_pos_z_delta;
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
