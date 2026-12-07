/***************************************************************************
 * eato.cpp  -  eating static plant :P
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

#include "../level/object_factory.hpp"
#include "../enemies/eato.hpp"
#include "../core/game_core.hpp"
#include "../video/animation.hpp"
#include "../level/level_player.hpp"
#include "../video/gl_surface.hpp"
#include "../core/i18n.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/global_basic.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** Eato *** *** *** *** *** *** *** *** *** *** *** */

Eato::Eato(SpriteManager* sprite_manager)
    : Enemy(sprite_manager)
{
    Eato::Init();
}

Eato::Eato(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : Enemy(sprite_manager)
{
    Eato::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    // image directory
    Set_Image_Dir(utf8_to_path(attributes.fetch("image_dir", path_to_utf8(m_img_dir))));

    // direction
    Set_Direction(Get_Direction_Id(attributes.fetch("direction", Get_Direction_Name(m_start_direction))));
}

Eato::~Eato(void)
{
    //
}

void Eato::Init(void)
{
    m_type = TYPE_EATO;
    m_name = "Eato";
    m_camera_range = 1000;
    m_pos_z = 0.087f;
    m_can_be_on_ground = false;
    Set_Rotation_Affects_Rect(true);
    m_fire_resistant = true;

    m_state = STA_STAY;
    Set_Image_Dir(utf8_to_path("enemy/eato/brown/"));
    Set_Direction(DIR_UP_LEFT);

    m_kill_sound = "enemy/eato/die.ogg";
    m_kill_points = 150;
}

Eato* Eato::Create_Copy() const
{
    Eato* eato = new Eato(m_sprite_manager);
    eato->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    eato->Set_Image_Dir(m_img_dir);
    eato->Set_Direction(m_start_direction);
    return eato;
}

std::string Eato::Get_XML_Type_Name()
{
    return "eato";
}

xmlpp::Element* Eato::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Enemy::Save_To_XML_Node(p_element);

    Add_Property(p_node, "image_dir", path_to_utf8(m_img_dir));
    Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));

    return p_node;
}

void Eato::Set_Image_Dir(fs::path dir)
{
    if (dir.empty()) {
        return;
    }

    // if not image directory
    if (!File_Exists(pResource_Manager->Get_Game_Pixmap(path_to_utf8(dir / utf8_to_path("/main.imgset"))))) {
        cerr    << "Warning: Eato image files not found; does the eato directory "
                << path_to_utf8(dir) << " exist?" << endl;
        return;
    }

    m_img_dir = dir;

    // clear images
    Clear_Images();
    // set images
    Add_Image_Set("main", m_img_dir / utf8_to_path("main.imgset"));
    Set_Image_Set("main");
}

void Eato::Set_Direction(const ObjectDirection dir)
{
    // already set
    if (m_start_direction == dir) {
        return;
    }

    Enemy::Set_Direction(dir, true);

    // clear
    Set_Rotation(0.0f, 0.0f, 0.0f, true);

    if (m_start_direction == DIR_UP_LEFT) {
        Set_Mirrored_Horizontally(true, true);
    }
    else if (m_start_direction == DIR_UP_RIGHT) {
        // default
    }
    else if (m_start_direction == DIR_LEFT_UP) {
        Set_Rotation_Z(90.0f, true);
        Set_Mirrored_Vertically(true, true);
    }
    else if (m_start_direction == DIR_LEFT_DOWN) {
        Set_Rotation_Z(90.0f, true);
    }
    else if (m_start_direction == DIR_RIGHT_UP) {
        Set_Rotation_Z(270.0f, true);
    }
    else if (m_start_direction == DIR_RIGHT_DOWN) {
        Set_Rotation_Z(270.0f, true);
        Set_Mirrored_Vertically(true, true);
    }
    else if (m_start_direction == DIR_DOWN_LEFT) {
        Set_Mirrored_Vertically(true, true);
    }
    else if (m_start_direction == DIR_DOWN_RIGHT) {
        Set_Rotation_Z(180.0f, true);
    }
}

void Eato::DownGrade(bool force /* = false */)
{
    Set_Dead(true);
    m_massive_type = MASS_PASSIVE;
    m_counter = 0.0f;

    if (!force) {
        // animation
        auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
        Generate_Hit_Animation(anim.get());

        anim->Set_Scale(0.8f);
        anim->Set_Direction_Range(0.0f, 360.0f);
        anim->Emit();
        if (m_sprite_manager)
            m_sprite_manager->Add_Animation(std::move(anim));
    }
    else {
        Set_Rotation_Z(180.0f);
    }
}

void Eato::Update_Normal_Dying()
{
    // Immediately disappears
    Set_Active(false);
}

void Eato::Update(void)
{
    Enemy::Update();

    if (!Can_Update_In_Range()) {
        return;
    }

    Update_Animation();
}

CollisionValidType Eato::Validate_Collision(Sprite* obj)
{
    if (obj->m_massive_type == MASS_MASSIVE) {
        switch (obj->m_type) {
        case TYPE_PLAYER: {
            return COL_VTYPE_BLOCKING;
        }
        case TYPE_BALL: {
            return COL_VTYPE_BLOCKING;
        }
        default: {
            break;
        }
        }

        return COL_VTYPE_NOT_VALID;
    }

    return COL_VTYPE_NOT_VALID;
}

void Eato::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    // unknown direction
    if (!player || collision->m_direction == DIR_UNDEFINED) {
        return;
    }

    // only if not invincible
    if (player->m_invincible <= 0.0f) {
        // if player is big and not a bottom collision
        if (player->m_alex_type != ALEX_SMALL && (collision->m_direction != DIR_BOTTOM)) {
            // todo : create again
            //pAudio->PlaySound( "player/alex_au.ogg", RID_ALEX_AU );
            player->Action_Jump(true);
        }

        player->DownGrade_Player();
    }
}

void Eato::Handle_Collision_Massive(ObjectCollision* p_collision)
{
    if (m_state == STA_OBJ_LINKED)
        return;

    Send_Collision(p_collision);

    Sprite* p_colobj = m_sprite_manager->Get_Pointer(p_collision->m_number);
    if (p_colobj->m_type == TYPE_CRATE && p_collision->m_direction == DIR_TOP) {
        // Ouch. Crate from above
        DownGrade(true);
        static_cast<MovingSprite*>(p_colobj)->Reset_On_Ground();
    }
}

void Eato::Editor_Activate(void)
{
    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // direction
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_eato_direction"));

    combobox->addItem(new CEGUI::ListboxTextItem("top_left"));
    combobox->addItem(new CEGUI::ListboxTextItem("top_right"));
    combobox->addItem(new CEGUI::ListboxTextItem("bottom_left"));
    combobox->addItem(new CEGUI::ListboxTextItem("bottom_right"));
    combobox->addItem(new CEGUI::ListboxTextItem("left_top"));
    combobox->addItem(new CEGUI::ListboxTextItem("left_bottom"));
    combobox->addItem(new CEGUI::ListboxTextItem("right_top"));
    combobox->addItem(new CEGUI::ListboxTextItem("right_bottom"));

    combobox->setText(Get_Direction_Name(m_start_direction));
    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Eato::Editor_Direction_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Direction"), combobox);

    // image dir
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_eato_image_dir"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Image directory"), UTF8_("Directory containing the images"), editbox);

    editbox->setText(path_to_utf8(m_img_dir).c_str());
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Eato::Editor_Image_Dir_Text_Changed, this));
    // init
    Editor_Init();
}

bool Eato::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    Set_Direction(Get_Direction_Id(item->getText().c_str()));

    return true;
}

bool Eato::Editor_Image_Dir_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Image_Dir(utf8_to_path(str_text));

    return true;
}

std::string Eato::Create_Name(void) const
{
    std::string name = m_name; // dup
    name += " ";
    name += _(Get_Direction_Name(m_start_direction).c_str());

    if (m_start_image && !m_start_image->m_name.empty()) {
        name += " " + m_start_image->m_name;
    }

    return name;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

const bool registered_eato = Register_Level_Object<Eato>("enemy", "eato");

} // namespace
} // namespace TSC
