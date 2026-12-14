/***************************************************************************
 * larry.hpp - The walking bomb.
 *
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

#ifndef TSC_LARRY_HPP
#define TSC_LARRY_HPP
#include "enemy.hpp"
#include "../scripting/objects/enemies/mrb_larry.hpp"

namespace TSC {

    class Larry: public Enemy {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_LARRY; }

        Larry(SpriteManager* p_sprite_manager);
        Larry(XmlAttributes& attributes, SpriteManager* p_sprite_manager);
        virtual ~Larry();

        Larry* Create_Copy() const override;
        virtual void Update();
        void Draw(SurfaceRequest* request = nullptr) override;
        virtual CollisionValidType Validate_Collision(Sprite* p_obj);
        virtual void Update_Normal_Dying();
    protected:
        virtual void Handle_Collision_Massive(ObjectCollision* p_collision);
        virtual void Handle_Collision_Player(ObjectCollision* p_collision);
        virtual void Handle_Collision_Enemy(ObjectCollision* p_collision);
    public:
        virtual void Handle_Ball_Hit(const Ball&, const ObjectCollision* p_collision);

        void Fuse();
        virtual void DownGrade(bool force = false);
        virtual void Set_Direction(const ObjectDirection dir, bool initial = true);
        virtual void Turn_Around(ObjectDirection col_dir = DIR_UNDEFINED);
        virtual void Set_Moving_State(MovingSpriteState new_state);

        virtual void Editor_Activate();

        virtual xmlpp::Element* Save_To_XML_Node(xmlpp::Element* p_element);
        void Load_From_Savegame(SaveLevelObject* save) override;
        bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Larry"), &Scripting::rtTSC_Scriptable, this));
        }

    protected:
        virtual std::string Get_XML_Type_Name();
        virtual void Kill_Objects_in_Explosion_Range();
        virtual void On_Fuse_Expired();
        void Explosion_Animation();

        float m_explosion_counter;
        bool m_show_explosion_warning = false;

        // image positions
        int m_walk_turn_start;
        int m_walk_turn_end;
        int m_run_turn_start;
        int m_run_turn_end;
        int m_action_start;
        int m_action_end;

    private:
        void Init();

        bool On_Editor_Direction_Select(const CEGUI::EventArgs& event);
    };

}

#endif
