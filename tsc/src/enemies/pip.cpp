/***************************************************************************
 * pip.cpp  -  The worm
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

#include "../level/object_factory.hpp"
#include "../core/global_game.hpp"
#include "../core/game_core.hpp"
#include "../core/errors.hpp"
#include "../core/property_helper.hpp"
#include "../core/i18n.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../video/animation.hpp"
#include "../video/gl_surface.hpp"
#include "../gui/hud.hpp"
#include "../level/level_player.hpp"
#include "../user/savegame/save.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "pip.hpp"

using namespace TSC;

/* *** *** *** *** *** Pip *** *** *** *** *** *** *** *** *** *** *** *** */

Pip::Pip(SpriteManager* p_sprite_manager)
    : Enemy(p_sprite_manager)
{
    Pip::Init();
}

Pip::Pip(XmlAttributes& attributes, SpriteManager* p_sprite_manager)
    : Enemy(p_sprite_manager)
{
    Pip::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    // direction
    Set_Direction(Get_Direction_Id(attributes.fetch("direction", Get_Direction_Name(m_start_direction))));
}

Pip::~Pip()
{
    //
}

void Pip::Init()
{
    m_type = TYPE_PIP;
    m_name = "Pip";
    m_pos_z = 0.093f;
    m_gravity_max = 13.0f;

    Add_Image_Set("big", "enemy/pip/big.imgset", 0, &m_big_start);
    Add_Image_Set("small", "enemy/pip/small.imgset", 0, &m_small_start);

    m_state = STA_FALL;
    Set_Moving_State(STA_WALK);
    Set_Direction(DIR_RIGHT);

    // FIXME: Own die sound
    m_kill_sound = "enemy/krush/die.ogg";
}

Pip* Pip::Create_Copy() const
{
    Pip* p_pip = new Pip(m_sprite_manager);
    p_pip->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    p_pip->Set_Direction(m_start_direction);
    return p_pip;
}

std::string Pip::Get_XML_Type_Name()
{
    return "pip";
}

xmlpp::Element* Pip::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Enemy::Save_To_XML_Node(p_element);

    Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));

    return p_node;
}

void Pip::Load_From_Savegame(SaveLevelObject* p_save_object)
{
    // pip_state
    if (p_save_object->exists("state")) {
        MovingSpriteState mov_state = static_cast<MovingSpriteState>(string_to_int(p_save_object->Get_Value("state")));

        if (mov_state == STA_RUN)
            Set_Moving_State(mov_state);
    }

    Enemy::Load_From_Savegame(p_save_object);

    Update_Rotation_Hor();
}

void Pip::Set_Direction(const ObjectDirection dir)
{
    // already set
    if (m_start_direction == dir)
        return;

    Enemy::Set_Direction(dir, true);
    Update_Rotation_Hor(true);
}

void Pip::Turn_Around(ObjectDirection col_dir /* DIR_UNDEFINED */)
{
    Enemy::Turn_Around(col_dir);

    if (col_dir == DIR_LEFT || col_dir == DIR_RIGHT || col_dir == DIR_UNDEFINED) {
        m_velx *= 0.5f;
        Update_Rotation_Hor();
    }
}

void Pip::DownGrade(bool force /* = false */)
{
    if (force) { // Falling death
        Set_Dead(true);
        Set_Rotation_Z(180.0f);
    }
    else {
        /* Note: Issueing a Downgrade event for Pip is difficult, because
         * Pip gets split into two after the first hit. What shall happen
         * to event handlers registered to Pip before it split? Invoking
         * them for both small Pips on the second hit seems not right. */

        if (m_state == STA_WALK) { // Split big up into two small ones
            Set_Moving_State(STA_RUN);

            int big_pip_width = 0;
            if(m_big_start >= 0)
                big_pip_width = m_images[m_big_start].m_image->m_col_w; //Image width of a big pip

            // Spawn a second pip so it looks as if cut in two
            auto* p_newpip = static_cast<Pip*>(Copy());
            p_newpip->Set_Spawned(true); // Do not save into level file when editor is activated + saved!
            p_newpip->Set_Moving_State(STA_RUN);
            p_newpip->m_pos_x = m_pos_x + big_pip_width / 2; //Stay within bounds of original big pip
            p_newpip->m_pos_y = m_pos_y;

            //We just changed pips' positions.  Update the collision rectangles accordingly.
            Update_Position_Rect();
            p_newpip ->Update_Position_Rect();

            // Accelerate us up-left
            m_velx = -15.0f;
            m_vely = -15.0f;

            // Accelerate the new one up-right
            p_newpip->m_velx = 15.0f; // Opposite direction than above!
            p_newpip->m_vely = -15.0f;
            m_sprite_manager->Add(p_newpip);

            // animation
            auto p_anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
            Generate_Hit_Animation(p_anim.get());
            p_anim->Set_Speed(3.5f, 0.6f);
            p_anim->Set_Fading_Alpha(true);
            p_anim->Emit();
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(p_anim));
        }
        else { // == STA_RUN
            Set_Scale_Directions(true, false, true, true);
            Set_Dead(true);
            auto p_anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
            Generate_Hit_Animation(p_anim.get());
            p_anim->Set_Speed(4.5f, 1.6f);
            p_anim->Set_Scale(0.6f);
            p_anim->Emit();
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(p_anim));
        }
    }

    if (m_dead) {
        m_massive_type = MASS_PASSIVE;
        m_velx = 0.0f;
        m_vely = 0.0f;
    }
}

void Pip::Set_Moving_State(MovingSpriteState new_state)
{
    if (new_state == m_state)
        return;

    if (new_state == STA_WALK) {
        Set_Image_Set("big");
        m_kill_points = 35;
    }
    else if (new_state == STA_RUN) {
        Set_Image_Set("small");
        m_kill_points = 70;
    }

    m_state = new_state;
    Update_Velocity_Max();
}

void Pip::Update()
{
    Enemy::Update();

    if (!Can_Update_In_Range())
        return;

    Update_Velocity();
    Update_Animation();
}

void Pip::Update_Velocity_Max()
{
    if (m_state == STA_WALK) {
        m_velx_max = 2.0f;
        m_velx_gain = 0.2f;
    }
    else if (m_state == STA_RUN) {
        m_velx_max = 7.0f;
        m_velx_gain = 0.5f;
    }
}

CollisionValidType Pip::Validate_Collision(Sprite* p_obj)
{
    // basic validation checking
    CollisionValidType basic_valid = Validate_Collision_Ghost(p_obj);

    // found valid collision
    if (basic_valid != COL_VTYPE_NOT_POSSIBLE)
        return basic_valid;

    if (p_obj->m_massive_type == MASS_MASSIVE) {
        switch (p_obj->m_type) {
        case TYPE_FLYON:
        case TYPE_ROKKO: // fallthrough
        case TYPE_GEE:   // fallthrough
            return COL_VTYPE_NOT_VALID;
        default:
            return COL_VTYPE_BLOCKING;
        }
    }
    else if (p_obj->m_massive_type == MASS_HALFMASSIVE) {
        // if moving downwards and the object is on bottom
        if (m_vely >= 0.0f && Is_On_Top(p_obj))
            return COL_VTYPE_BLOCKING;
    }
    else if (p_obj->m_massive_type == MASS_PASSIVE) {
        if (p_obj->m_type == TYPE_ENEMY_STOPPER)
            return COL_VTYPE_BLOCKING;
    }

    return COL_VTYPE_NOT_VALID;
}

void Pip::Handle_Collision_Player(ObjectCollision* p_collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(p_collision->m_obj);
    if (!player || p_collision->m_direction == DIR_UNDEFINED)
        return;

    if (player->m_invincible) {
        DownGrade(true);
        return;
    }

    // Hit from the top. Downgrade if the player is not small.
    if (p_collision->m_direction == DIR_TOP && player->m_state != STA_FLY) {
        if (player->m_alex_type == ALEX_SMALL) {
            pAudio->Play_Sound("wall_hit.wav");
            player->Action_Jump(true);
            return;
        }

        gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y - 5.0f, "", static_cast<uint8_t>(255), true);
        pAudio->Play_Sound(m_kill_sound);

        // big walking
        if (m_state == STA_WALK) {
            DownGrade();
            player->Action_Jump(true);

            // Lift the player to prevent immediately stomping on a small Pip.
            player->m_pos_y -= 10;
            player->Update_Position_Rect();

            // It is very hard to not get hit by the two resulting small pips. Thus,
            // grant the player a short period of invincibility.
            player->m_invincible = speedfactor_fps;
            player->m_invincible_mod = 0.0f;
        }
        else if (m_state == STA_RUN) { // small walking
            DownGrade();
            player->Add_Kill_Multiplier();
            // Whoooohooooo!  Shoot the player up high!
            player->m_vely = -60.0f;
            pAudio->Play_Sound("player/jump_big_power.ogg");
        }
    }
    else { // Otherwise downgrade the player
        player->DownGrade_Player();
        Turn_Around(p_collision->m_direction);
    }
}

void Pip::Handle_Collision_Enemy(ObjectCollision* p_collision)
{
    if (p_collision->m_direction == DIR_RIGHT || p_collision->m_direction == DIR_LEFT)
        Turn_Around(p_collision->m_direction);

    Send_Collision(p_collision);
}

void Pip::Handle_Collision_Massive(ObjectCollision* p_collision)
{
    if (m_state == STA_OBJ_LINKED)
        return;

    Send_Collision(p_collision);

    // get colliding object
    Sprite* p_colobj = m_sprite_manager->Get_Pointer(p_collision->m_number);
    if (p_colobj->m_type == TYPE_BALL)
        return;
    else if (p_colobj->m_type == TYPE_CRATE && p_collision->m_direction == DIR_TOP) {
        // Ouch. Crate from above
        DownGrade(true);
        static_cast<MovingSprite*>(p_colobj)->Reset_On_Ground();
    }

    if (p_collision->m_direction == DIR_TOP && m_vely < 0.0f)
        m_vely = 0.0f;
    else if (p_collision->m_direction == DIR_BOTTOM && m_vely > 0.0f)
        m_vely = 0.0f;
    else if (p_collision->m_direction == DIR_RIGHT || p_collision->m_direction == DIR_LEFT)
        Turn_Around(p_collision->m_direction);
}

void Pip::Editor_Activate()
{
    CEGUI::WindowManager& wm = CEGUI::WindowManager::getSingleton();

    // direction
    CEGUI::Combobox* p_combo = static_cast<CEGUI::Combobox*>(wm.createWindow("TSCLook256/Combobox", "editor_pip_direction"));

    p_combo->addItem(new CEGUI::ListboxTextItem("left"));
    p_combo->addItem(new CEGUI::ListboxTextItem("right"));
    p_combo->setText(Get_Direction_Name(m_start_direction));
    p_combo->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Pip::Editor_Direction_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Starting direction"), p_combo);

    // init
    Editor_Init();
}

bool Pip::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& args = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* p_item = static_cast<CEGUI::Combobox*>(args.window)->getSelectedItem();

    Set_Direction(Get_Direction_Id(p_item->getText().c_str()));
    return true;
}

namespace TSC {
namespace {

const bool registered_pip = Register_Level_Object<Pip>("enemy", "pip");

} // namespace
} // namespace TSC
