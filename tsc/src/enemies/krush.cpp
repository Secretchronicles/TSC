/***************************************************************************
 * krush.cpp  -  The little dinosaur
 *
 * Copyright © 2004 - 2011 Florian Richter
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
#include "../enemies/krush.hpp"
#include "../core/game_core.hpp"
#include "../video/animation.hpp"
#include "../gui/hud.hpp"
#include "../level/level_player.hpp"
#include "../video/gl_surface.hpp"
#include "../user/savegame/save.hpp"
#include "../core/i18n.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "../scripting/events/downgrade_event.hpp"

namespace TSC {

/* *** *** *** *** *** Krush *** *** *** *** *** *** *** *** *** *** *** *** */

Krush::Krush(SpriteManager* sprite_manager)
    : Enemy(sprite_manager)
{
    Krush::Init();
}

Krush::Krush(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : Enemy(sprite_manager)
{
    Krush::Init();

    Set_Start_Small(attributes.fetch<bool>("start_small", false));

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    // direction
    Set_Direction(Get_Direction_Id(attributes.fetch("direction", Get_Direction_Name(m_start_direction))));
}


Krush::~Krush(void)
{
    //
}

void Krush::Init(void)
{
    m_type = TYPE_KRUSH;
    m_name = "Krush";
    m_pos_z = 0.093f;
    m_gravity_max = 27.0f;

    Add_Image_Set("big", "enemy/krush/big.imgset", 0, NULL, &m_big_end);
    Add_Image_Set("small", "enemy/krush/small.imgset", 0, &m_small_start);

    m_state = STA_FALL;
    Set_Moving_State(STA_WALK);
    Set_Direction(DIR_RIGHT);

    m_kill_sound = "enemy/krush/die.ogg";
}

Krush* Krush::Create_Copy() const
{
    Krush* krush = new Krush(m_sprite_manager);
    krush->Set_Start_Small(m_start_small);
    krush->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    krush->Set_Direction(m_start_direction);
    return krush;
}

std::string Krush::Get_XML_Type_Name()
{
    return "krush";
}

xmlpp::Element* Krush::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Enemy::Save_To_XML_Node(p_element);

    Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));
    if (m_start_small) {
        Add_Property(p_node, "start_small", m_start_small);
    }

    return p_node;
}


void Krush::Load_From_Savegame(SaveLevelObject* save_object)
{
    // krush_state
    if (save_object->exists("state")) {
        MovingSpriteState mov_state = static_cast<MovingSpriteState>(string_to_int(save_object->Get_Value("state")));

        if (mov_state == STA_RUN) {
            Set_Moving_State(mov_state);
        }
    }

    Enemy::Load_From_Savegame(save_object);

    Update_Rotation_Hor();
}

void Krush::Set_Direction(const ObjectDirection dir)
{
    // already set
    if (m_start_direction == dir) {
        return;
    }

    Enemy::Set_Direction(dir, true);

    Update_Rotation_Hor(true);
}

void Krush::Turn_Around(ObjectDirection col_dir /* = DIR_UNDEFINED */)
{
    Enemy::Turn_Around(col_dir);

    if (col_dir == DIR_LEFT || col_dir == DIR_RIGHT || col_dir == DIR_UNDEFINED) {
        m_velx *= 0.5f;
        Update_Rotation_Hor();
    }
}

void Krush::DownGrade(bool force /* = false */)
{
    // default stomp downgrade
    if (!force) {
        // big to small walking
        if (m_state == STA_WALK) {
            Scripting::DowngradeEvent evt(1, 2);
            evt.Fire(*this);

            Set_Moving_State(STA_RUN);

            if(m_big_end >= 0 && m_small_start >= 0)
                Col_Move(0.0f, m_images[m_big_end].m_image->m_col_h - m_images[m_small_start].m_image->m_col_h, true, true);

            // animation
            auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
            Generate_Hit_Animation(anim.get());
            anim->Set_Speed(3.5f, 0.6f);
            anim->Set_Fading_Alpha(true);
            anim->Emit();
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(anim));
        }
        else if (m_state == STA_RUN) {
            Scripting::DowngradeEvent evt(2, 2);
            evt.Fire(*this);

            Set_Scale_Directions(true, false, true, true);
            Set_Dead(true);

            // animation
            auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
            Generate_Hit_Animation(anim.get());
            anim->Set_Speed(4.5f, 1.6f);
            anim->Set_Scale(0.6f);
            anim->Emit();
            if (m_sprite_manager)
                m_sprite_manager->Add_Animation(std::move(anim));
        }
    }
    // falling death
    else {
        Set_Dead(true);
        Set_Rotation_Z(180.0f);
    }

    if (m_dead) {
        m_massive_type = MASS_PASSIVE;
        m_velx = 0.0f;
        m_vely = 0.0f;
    }
}

void Krush::Set_Start_Small(bool small)
{
    if (m_start_small == small) {
        return;
    }

    m_start_small = small;
    const float x = m_pos_x;
    const float y = m_pos_y;
    Set_Moving_State(small ? STA_RUN : STA_WALK, true);
    // Keep the placement when swapping between images with different collision offsets.
    Set_Pos(x, y);
}

void Krush::Set_Moving_State(MovingSpriteState new_state, bool new_start_image)
{
    if (new_state == m_state && !new_start_image) {
        return;
    }

    if (new_state == STA_WALK) {
        Set_Image_Set("big", new_start_image);

        m_kill_points = 20;
    }
    else if (new_state == STA_RUN) {
        Set_Image_Set("small", new_start_image);

        m_kill_points = 40;
    }

    m_state = new_state;

    Update_Velocity_Max();
}

void Krush::Update(void)
{
    Enemy::Update();

    if (!Can_Update_In_Range()) {
        return;
    }

    Update_Velocity();
    Update_Animation();
}

void Krush::Update_Velocity_Max(void)
{
    if (m_state == STA_WALK) {
        m_velx_max = 3.0f;
        m_velx_gain = 0.2f;
    }
    else if (m_state == STA_RUN) {
        m_velx_max = 5.5f;
        m_velx_gain = 0.4f;
    }
}

CollisionValidType Krush::Validate_Collision(Sprite* obj)
{
    // basic validation checking
    CollisionValidType basic_valid = Validate_Collision_Ghost(obj);

    // found valid collision
    if (basic_valid != COL_VTYPE_NOT_POSSIBLE) {
        return basic_valid;
    }

    if (obj->m_massive_type == MASS_MASSIVE) {
        switch (obj->m_type) {
        case TYPE_FLYON: {
            return COL_VTYPE_NOT_VALID;
        }
        case TYPE_ROKKO: {
            return COL_VTYPE_NOT_VALID;
        }
        case TYPE_GEE: {
            return COL_VTYPE_NOT_VALID;
        }
        default: {
            break;
        }
        }

        return COL_VTYPE_BLOCKING;
    }
    else if (obj->m_massive_type == MASS_HALFMASSIVE) {
        // if moving downwards and the object is on bottom
        if (m_vely >= 0.0f && Is_On_Top(obj)) {
            return COL_VTYPE_BLOCKING;
        }
    }
    else if (obj->m_massive_type == MASS_PASSIVE) {
        switch (obj->m_type) {
        case TYPE_ENEMY_STOPPER: {
            return COL_VTYPE_BLOCKING;
        }
        default: {
            break;
        }
        }
    }

    return COL_VTYPE_NOT_VALID;
}

void Krush::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (!player || collision->m_direction == DIR_UNDEFINED)
        return;

    if (collision->m_direction == DIR_TOP && player->m_state != STA_FLY) {
        gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y - 5.0f, "", static_cast<uint8_t>(255), true);
        pAudio->Play_Sound(m_kill_sound);

        // big walking
        if (m_state == STA_WALK) {
            DownGrade();
        }
        // small walking
        else if (m_state == STA_RUN) {
            DownGrade();
            player->Add_Kill_Multiplier();
        }

        player->Action_Jump(true);
    }
    else {
        if (player->m_invincible) {
            DownGrade(true);
        }
        else {
            player->DownGrade_Player();
            Turn_Around(collision->m_direction);
        }
    }
}

void Krush::Handle_Collision_Enemy(ObjectCollision* collision)
{
    if (collision->m_direction == DIR_RIGHT || collision->m_direction == DIR_LEFT) {
        Turn_Around(collision->m_direction);
    }

    Send_Collision(collision);
}

void Krush::Handle_Collision_Massive(ObjectCollision* collision)
{
    if (m_state == STA_OBJ_LINKED) {
        return;
    }

    Send_Collision(collision);

    // get colliding object
    Sprite* col_object = m_sprite_manager->Get_Pointer(collision->m_number);

    if (col_object->m_type == TYPE_BALL) {
        return;
    }
    else if (col_object->m_type == TYPE_CRATE && collision->m_direction == DIR_TOP) {
        // Ouch. Crate from above
        DownGrade(true);
        static_cast<MovingSprite*>(col_object)->Reset_On_Ground();
    }

    if (collision->m_direction == DIR_TOP) {
        if (m_vely < 0.0f) {
            m_vely = 0.0f;
        }
    }
    else if (collision->m_direction == DIR_BOTTOM) {
        if (m_vely > 0.0f) {
            m_vely = 0.0f;
        }
    }
    else if (collision->m_direction == DIR_RIGHT || collision->m_direction == DIR_LEFT) {
        Turn_Around(collision->m_direction);
    }
}

void Krush::Handle_Collision_Box(ObjectDirection cdirection, GLRect* r2, LevelPlayer* player)
{
    pAudio->Play_Sound(m_kill_sound);
    gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y - 5.0f, "", static_cast<uint8_t>(255), true );
    if (player)
        player->Add_Kill_Multiplier();
    DownGrade(true);
}

void Krush::Editor_Activate(void)
{
    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // direction
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_krush_direction"));

    combobox->addItem(new CEGUI::ListboxTextItem("left"));
    combobox->addItem(new CEGUI::ListboxTextItem("right"));

    combobox->setText(Get_Direction_Name(m_start_direction));

    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Krush::Editor_Direction_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Starting direction."), combobox);

    auto* starts_small = static_cast<CEGUI::ToggleButton*>(wmgr.createWindow("TSCLook256/Checkbox", "editor_krush_start_small"));
    starts_small->setSelected(m_start_small);
    starts_small->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged, CEGUI::Event::Subscriber(&Krush::Editor_Start_Small_Changed, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Start small"), UTF8_("Start in the smaller, faster form."), starts_small);

    // init
    Editor_Init();
}

bool Krush::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    Set_Direction(Get_Direction_Id(item->getText().c_str()));

    return true;
}

bool Krush::Editor_Start_Small_Changed(const CEGUI::EventArgs& event)
{
    const auto& args = static_cast<const CEGUI::WindowEventArgs&>(event);
    Set_Start_Small(static_cast<CEGUI::ToggleButton*>(args.window)->isSelected());
    return true;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

const bool registered_krush = Register_Level_Object<Krush>("enemy", "krush");

} // namespace
} // namespace TSC
