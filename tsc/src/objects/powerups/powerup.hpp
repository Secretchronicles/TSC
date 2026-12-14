/***************************************************************************
 * powerup.hpp
 *
 * Copyright © 2003 - 2011 Florian Richter
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/

#ifndef TSC_POWERUP_HPP
#define TSC_POWERUP_HPP

#include "../movingsprite.hpp"
#include "../../scripting/objects/powerups/mrb_powerup.hpp"

namespace TSC {

    class LevelPlayer;

    class PowerUp : public MovingSprite {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_POWERUP; }

        // constructor
        PowerUp(SpriteManager* sprite_manager);
        // destructor
        virtual ~PowerUp(void);

        xmlpp::Element* Save_To_XML_Node(xmlpp::Element* element) override;
        void Editor_Activate() override;
        void Collide_Move() override;
        bool Has_Wings() const { return m_winged; }

        // load from savegame
        virtual void Load_From_Savegame(SaveLevelObject* save_object);

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Berry"), &Scripting::rtTSC_Scriptable, this));
        }

        /* draw
         * a spawned powerup doesn't draw in editor mode
        */
        virtual void Draw(SurfaceRequest* request = NULL);

        // if update is valid for the current state
        virtual bool Is_Update_Valid(void);

        // Scripted activation without a collector uses the scene's primary player.
        void Activate();
        void Collect(LevelPlayer& player);

        /* Validate the given collision object
         * returns 0 if not valid
         * returns 1 if an internal collision with this object is valid
         * returns 2 if the given object collides with this object (blocking)
        */
        virtual CollisionValidType Validate_Collision(Sprite* obj);
        // handle moved out of Level event
        virtual void Handle_out_of_Level(ObjectDirection dir);
    protected:
        PowerUp(XmlAttributes& attributes, SpriteManager* sprite_manager);
        void Set_Wings(bool winged);
        virtual void Apply_To_Player(LevelPlayer& player) = 0;

        // collision from player
        virtual void Handle_Collision_Player(ObjectCollision* collision);

    public:
        float m_counter;

    private:
        bool m_winged = false;
    };

} // namespace TSC

#endif
