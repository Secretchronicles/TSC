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

    class cPowerUp : public cMovingSprite {
    public:
        // constructor
        cPowerUp(cSprite_Manager* sprite_manager);
        // destructor
        virtual ~cPowerUp(void);

        // load from savegame
        virtual void Load_From_Savegame(cSave_Level_Object* save_object);

        // Create the MRuby object for this
        virtual mrb_value Create_MRuby_Object(mrb_state* p_state)
        {
            return mrb_obj_value(Data_Wrap_Struct(p_state, mrb_class_get(p_state, "Berry"), &Scripting::rtTSC_Scriptable, this));
        }

        /* draw
         * a spawned powerup doesn't draw in editor mode
        */
        virtual void Draw(cSurface_Request* request = NULL);

        // if update is valid for the current state
        virtual bool Is_Update_Valid(void);

        // Activate this powerup
        virtual void Activate(void);

        /* Validate the given collision object
         * returns 0 if not valid
         * returns 1 if an internal collision with this object is valid
         * returns 2 if the given object collides with this object (blocking)
        */
        virtual Col_Valid_Type Validate_Collision(cSprite* obj);
        // handle moved out of Level event
        virtual void Handle_out_of_Level(ObjectDirection dir);
    protected:
        // collision from player
        virtual void Handle_Collision_Player(cObjectCollision* collision);

    public:
        float m_counter;

        // node saving inherited
    };

} // namespace TSC

#endif
