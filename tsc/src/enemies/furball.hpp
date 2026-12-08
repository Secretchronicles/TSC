/***************************************************************************
 * furball.h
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

#ifndef TSC_FURBALL_HPP
#define TSC_FURBALL_HPP

#include "../enemies/enemy.hpp"
#include "../scripting/objects/enemies/mrb_furball.hpp"

namespace TSC {

    /* *** *** *** *** *** *** Furball *** *** *** *** *** *** *** *** *** *** *** */
    /* Secret attacks: Lulls you into a false sense of security so that you will
     * forget to do anything and just stupidly run into them.
     * Don't fall for it! Take them very seriously! Pay attention!
     */
    class FurballVariant;
    class FurballBossVariant;

    class Furball : public Enemy {
    public:
        // constructor
        Furball(SpriteManager* sprite_manager);
        // Read old level and editor records through the shared Furball XML format.
        static Furball* Create_From_XML(XmlAttributes& attributes, SpriteManager* sprite_manager);
        // destructor
        virtual ~Furball(void);

        bool Set_Gravity_Direction(ObjectDirection direction) override;
        // copy
        Furball* Create_Copy() const override;

        // load from savegame
        virtual void Load_From_Savegame(SaveLevelObject* save_object);

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Furball"), &Scripting::rtTSC_Scriptable, this));
        }


        // Durability of the regular variants against player stomps.
        void Set_Stomp_Hits(int hits);
        int Get_Stomp_Hits_Left() const { return m_stomp_hits_left; }
        bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;

        // maximum downgrades until death
        void Set_Max_Downgrade_Count(int max_downgrade_count);
        inline int Get_Max_Downgrade_Count()
        {
            return m_max_downgrade_count;
        }

        // Set if the level ends when killed
        void Set_Level_Ends_If_Killed(bool level_ends_if_killed);
        inline bool Level_Ends_If_Killed()
        {
            return m_level_ends_if_killed;
        }

        // Number of times already downgaded
        inline int Get_Downgrade_Count()
        {
            return m_downgrade_count;
        }

        // Set Direction
        virtual void Set_Direction(const ObjectDirection dir);
        /* set color
         * brown = normal, blue = ice, black = boss
        */
        void Set_Color(const DefaultColor& col);
        bool Is_Boss() const;

        /* Move into the opposite Direction
         * if col_dir is given only turns around if the collision direction is in front
         */
        virtual void Turn_Around(ObjectDirection col_dir = DIR_UNDEFINED);

        /* downgrade state ( if already weakest state : dies )
         * force : usually dies or a complete downgrade
        */
        virtual void DownGrade(bool force = false);
        // Special normal dying for furball boss
        virtual void Update_Normal_Dying(void);

        // set the moving state
        void Set_Moving_State(MovingSpriteState new_state);

        // update
        virtual void Update(void);

        // Generates Star Particles (only used if boss)
        void Generate_Smoke(unsigned int amount = 1, float particle_scale = 0.4f) const;

        // update maximum velocity values
        void Update_Velocity_Max(void);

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
        virtual void Handle_Collision_Box(ObjectDirection cdirection, GLRect* r2, LevelPlayer* player);

    public:
        // editor activation
        virtual void Editor_Activate(void);
        // editor direction option selected event
        bool Editor_Direction_Select(const CEGUI::EventArgs& event);
        // editor max downgrades text changed event
        bool Editor_Max_Downgrade_Count_Text_Changed(const CEGUI::EventArgs& event);
        // editor level ends if killed
        bool Editor_Level_Ends_If_Killed(const CEGUI::EventArgs& event);

        // Color
        DefaultColor m_color_type;

        // Save to XML node
        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);
        virtual std::string Create_Name(void) const;

    protected:
        Furball(SpriteManager* sprite_manager, DefaultColor color);

        virtual std::string Get_XML_Type_Name();

    private:
        // Initialize common state before applying the selected variant.
        void Init(DefaultColor color);
        static std::unique_ptr<Furball> Create_Authored(SpriteManager* manager, DefaultColor color);

        friend class FurballVariant;
        friend class FurballBossVariant;
        const FurballVariant* m_variant = nullptr;

        // counter if hit (only used if boss)
        float m_counter_hit;
        // counter if running (only used if boss)
        float m_counter_running;
        // particle counter if running (only used if boss)
        float m_running_particle_counter;

        int m_stomp_hits_left = 1;

        // times downgraded (only used if boss)
        int m_downgrade_count;
        // maximum downgrades until death (only used if boss)
        int m_max_downgrade_count;
        // if the level ends when killed (only used if boss)
        bool m_level_ends_if_killed;

        // images offsets
        int m_turn_start;
        int m_turn_end;
    };

    class LandFurball final : public Furball {
    public:
        explicit LandFurball(SpriteManager* manager) : Furball(manager, COL_BROWN) {}
    };

    class IceFurball final : public Furball {
    public:
        explicit IceFurball(SpriteManager* manager) : Furball(manager, COL_BLUE) {}

    private:
        friend class Furball;
        IceFurball(SpriteManager* manager, DefaultColor initial_color) : Furball(manager, initial_color) {}
    };

    class FurballBoss final : public Furball {
    public:
        explicit FurballBoss(SpriteManager* manager) : Furball(manager, COL_BLACK) {}

    private:
        friend class Furball;
        FurballBoss(SpriteManager* manager, DefaultColor initial_color) : Furball(manager, initial_color) {}
    };

    /* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

#endif
