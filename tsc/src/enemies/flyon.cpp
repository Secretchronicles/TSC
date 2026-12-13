/***************************************************************************
 * flyon.cpp  -  flying plant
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

#include "../core/math/random.hpp"
#include "../level/object_factory.hpp"
#include "../enemies/flyon.hpp"
#include "../core/game_core.hpp"
#include "../level/level_player.hpp"
#include "../video/animation.hpp"
#include "../user/savegame/save.hpp"
#include "../core/math/utilities.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../input/mouse.hpp"
#include "../video/gl_surface.hpp"
#include "../core/i18n.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/global_basic.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** Flyon *** *** *** *** *** *** *** *** *** *** *** */

Flyon::Flyon(SpriteManager* sprite_manager)
    : Enemy(sprite_manager)
{
    Flyon::Init();
}

Flyon::Flyon(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : Enemy(sprite_manager)
{
    Flyon::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    // image directory
    Set_Image_Dir(utf8_to_path(attributes.fetch("image_dir", path_to_utf8(m_img_dir))));

    // direction
    Set_Direction(Get_Direction_Id(attributes.fetch("direction", Get_Direction_Name(m_start_direction))));

    // max distance
    Set_Max_Distance(attributes.fetch<int>("max_distance", m_max_distance));

    // speed
    Set_Speed(attributes.fetch<float>("speed", m_speed));
}

Flyon::~Flyon(void)
{
    //
}

void Flyon::Init(void)
{
    m_type = TYPE_FLYON;
    m_name = "Flyon";
    m_pos_z = 0.06f;
    Set_Rotation_Affects_Rect(true);
    m_editor_pos_z = 0.089f;
    m_camera_range = 1000;
    m_can_be_on_ground = false;
    m_can_be_ground = false;

    m_state = STA_STAY;
    Set_Direction(DIR_UP);
    Set_Image_Dir(utf8_to_path("enemy/flyon/orange/"));
    Set_Max_Distance(200);
    Set_Speed(5.8f);

    m_kill_sound = "enemy/flyon/die.ogg";
    m_kill_points = 100;

    m_wait_time = Gameplay_Random_Float(0.0f, 70.0f);
    m_move_back = false;
}

Flyon* Flyon::Create_Copy() const
{
    Flyon* flyon = new Flyon(m_sprite_manager);
    flyon->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    flyon->Set_Direction(m_start_direction);
    flyon->Set_Image_Dir(m_img_dir);
    flyon->Set_Max_Distance(m_max_distance);
    flyon->Set_Speed(m_speed);
    return flyon;
}

std::string Flyon::Get_XML_Type_Name()
{
    return "flyon";
}

xmlpp::Element* Flyon::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Enemy::Save_To_XML_Node(p_element);

    Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));
    Add_Property(p_node, "image_dir", path_to_utf8(m_img_dir));
    Add_Property(p_node, "max_distance", static_cast<int>(m_max_distance));
    Add_Property(p_node, "speed", m_speed);

    return p_node;
}

void Flyon::Load_From_Savegame(SaveLevelObject* save_object)
{
    const auto direction = Get_Direction_Id(save_object->Get_Value("flyon_start_direction"));
    if (direction == DIR_UP || direction == DIR_DOWN || direction == DIR_LEFT || direction == DIR_RIGHT)
        Set_Direction(direction);

    const auto image_dir = save_object->Get_Value("flyon_image_dir");
    if (!image_dir.empty() && image_dir != path_to_utf8(m_img_dir))
        Set_Image_Dir(utf8_to_path(image_dir));

    Enemy::Load_From_Savegame(save_object);
    Set_Speed(save_object->Read_Float("flyon_speed").value_or(m_speed));
    if (const auto distance = save_object->Read_Float("flyon_max_distance"))
        Set_Max_Distance(*distance);

    // Select the restored state's images without resetting the saved velocity.
    if (!m_dead) {
        if (m_state == STA_STAY) {
            Set_Image_Set("still");
            if (const auto wait = save_object->Read_Float("flyon_wait"))
                m_wait_time = std::max(0.0f, *wait);
        }
        else if (m_state == STA_FLY) {
            Set_Image_Set("fly");
        }
    }

    m_move_back = save_object->Read_Int("move_back").value_or(0) > 0;
}

bool Flyon::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    if (!Enemy::Save_To_Savegame_XML_Node(p_element))
        return false;

    Add_Property(p_element, "flyon_start_direction", Get_Direction_Name(m_start_direction));
    Add_Property(p_element, "flyon_image_dir", path_to_utf8(m_img_dir));
    SaveLevelObject::Write_Float(p_element, "flyon_speed", m_speed);
    SaveLevelObject::Write_Float(p_element, "flyon_max_distance", m_max_distance);
    if (!m_dead && m_state == STA_STAY)
        SaveLevelObject::Write_Float(p_element, "flyon_wait", m_wait_time);

    // move_back ( only save if needed )
    if (m_move_back) {
        Add_Property(p_element, "move_back", int_to_string(m_move_back));
    }

    return true;
}

void Flyon::Set_Image_Dir(fs::path dir)
{
    if (dir.empty()) {
        return;
    }

    // if not image directory
    if (!File_Exists(pResource_Manager->Get_Game_Pixmap(path_to_utf8(dir / utf8_to_path("/still.imgset"))))) {
        cerr    << "Warning: Flyon image files not found; does the flyon directory "
                << path_to_utf8(dir) << " exist?" << endl;
        return;
    }

    m_img_dir = dir;

    // clear images
    Clear_Images();
    // set images
    Add_Image_Set("still", m_img_dir / utf8_to_path("still.imgset"));
    Add_Image_Set("fly", m_img_dir / utf8_to_path("fly.imgset"));
    Set_Image_Set("fly", true);
}

void Flyon::Set_Direction(const ObjectDirection dir)
{
    // already set
    if (dir == m_direction) {
        return;
    }

    if (dir != DIR_UP && dir != DIR_DOWN && dir != DIR_LEFT && dir != DIR_RIGHT) {
        cerr << "Error : Unknown Flyon direction " << m_direction << endl;
        return;
    }

    Enemy::Set_Direction(dir, true);

    // clear
    Set_Rotation(0.0f, 0.0f, 0.0f, true);

    if (m_start_direction == DIR_UP) {
        // default
    }
    else if (m_start_direction == DIR_LEFT) {
        Set_Rotation_Z(270.0f, true);
    }
    else if (m_start_direction == DIR_RIGHT) {
        Set_Rotation_Z(90.0f, true);
    }
    else if (m_start_direction == DIR_DOWN) {
        Set_Rotation_Z(180.0f, true);
    }

    Set_Velocity(0.0f, 0.0f);
    Update_Dest_Vel();
}

void Flyon::Set_Max_Distance(float nmax_distance)
{
    m_max_distance = nmax_distance;

    if (m_max_distance < 0.0f) {
        m_max_distance = 0.0f;
    }
}

void Flyon::Set_Speed(float val)
{
    if (m_speed < 0.1f) {
        m_speed = 0.1f;
    }

    m_speed = val;

    Update_Dest_Vel();
}

void Flyon::DownGrade(bool force /* = false */)
{
    Set_Dead(true);
    m_massive_type = MASS_PASSIVE;
    m_counter = 0.0f;
    m_velx = 0.0f;
    m_vely = 0.0f;

    if (!force) {
        // animation
        auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
        Generate_Hit_Animation(anim.get());

        anim->Set_Speed(5.0f, 0.6f);
        anim->Set_Scale(0.8f);
        anim->Emit();
        if (m_sprite_manager)
            m_sprite_manager->Add_Animation(std::move(anim));
    }
    else {
        Set_Rotation_Z(180.0f);
    }
}

void Flyon::Update_Normal_Dying()
{
    // Immediately disappears
    Set_Active(false);
}

void Flyon::Set_Moving_State(MovingSpriteState new_state)
{
    if (new_state == m_state) {
        return;
    }

    if (new_state == STA_STAY) {
        m_velx = 0.0f;
        m_vely = 0.0f;

        m_move_back = false;

        Set_Image_Set("still");
    }
    else if (new_state == STA_FLY) {
        m_velx = m_dest_velx;
        m_vely = m_dest_vely;
        m_move_back = false;

        Set_Image_Set("fly");
    }

    m_state = new_state;
}

void Flyon::Update(void)
{
    Enemy::Update();

    if (!Can_Update_In_Range()) {
        return;
    }

    Update_Animation();

    // standing ( waiting )
    if (m_state == STA_STAY) {
        // if waiting time
        if (m_wait_time > 0.0f) {
            m_wait_time -= pFramerate->m_speed_factor;

            if (m_wait_time < 0.0f) {
                m_wait_time = 0.0f;
            }
        }
        // no more waiting try to jump out
        else {
            GLRect rect1 = m_col_rect;

            if (m_direction == DIR_UP) {
                rect1.m_y -= 40.0f;
                rect1.m_h += 40.0f;
            }
            else if (m_direction == DIR_DOWN) {
                rect1.m_y += 40.0f;
                rect1.m_h -= 40.0f;
            }
            else if (m_direction == DIR_LEFT) {
                rect1.m_x -= 35.0f;
                rect1.m_w += 35.0f;
            }
            else if (m_direction == DIR_RIGHT) {
                rect1.m_x += 35.0f;
                rect1.m_w += 35.0f;
            }

            // if player is in front: wait again
            if (Has_Player_In_Region(rect1)) {
                m_wait_time = speedfactor_fps * 2;
            }
            // if not: jump out
            else {
                Set_Moving_State(STA_FLY);
            }
        }
    }
    // flying ( moving into the destination direction )
    else {
        // distance to final position
        float dist_to_final_pos = Get_End_Distance();
        // multiplier for the minimal velocity
        float vel_mod_min = (dist_to_final_pos + (m_max_distance * 0.1f)) / m_max_distance;

        // if behind max distance
        if (vel_mod_min <= 0.1f) {
            vel_mod_min = 0.1f;
        }

        /* slow down
         * with the velocity mod which is calculated from the distance to the final position
        */
        switch (m_direction) {
        case DIR_LEFT: {
            // move forward
            if (!m_move_back) {
                m_velx = m_dest_velx * vel_mod_min;
            }
            // move back
            else {
                m_velx = -m_dest_velx * vel_mod_min;
            }
            break;
        }
        case DIR_RIGHT: {
            // move forward
            if (!m_move_back) {
                m_velx = m_dest_velx * vel_mod_min;
            }
            // move back
            else {
                m_velx = -m_dest_velx * vel_mod_min;
            }
            break;
        }
        case DIR_UP: {
            // move forward
            if (!m_move_back) {
                m_vely = m_dest_vely * vel_mod_min;
            }
            // move back
            else {
                m_vely = -m_dest_vely * vel_mod_min;
            }
            break;
        }
        case DIR_DOWN: {
            // move forward
            if (!m_move_back) {
                m_vely = m_dest_vely * vel_mod_min;
            }
            // move back
            else {
                m_vely = -m_dest_vely * vel_mod_min;
            }
            break;
        }
        default: {
            break;
        }
        }

        // moving forward
        if (!m_move_back) {
            // reached final position move back
            if (dist_to_final_pos < 0.0f) {
                m_velx = -m_dest_velx * 0.01f;
                m_vely = -m_dest_vely * 0.01f;

                m_move_back = true;
            }
        }
        // moving back
        else {
            // reached original position
            if (dist_to_final_pos > m_max_distance) {
                Set_Pos(m_start_pos_x, m_start_pos_y);
                m_wait_time = speedfactor_fps * 2;

                Set_Moving_State(STA_STAY);
            }
        }
    }
}

void Flyon::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // draw distance rect
    if (editor_level_enabled) {
        if (m_start_direction == DIR_RIGHT) {
            pVideo->Draw_Rect(m_start_pos_x - pActive_Camera->m_x, m_start_pos_y + (m_rect.m_h * 0.5f) - 5.0f - pActive_Camera->m_y, m_max_distance + m_rect.m_w, 10.0f, m_editor_pos_z - m_pos_z_delta, &whitealpha128);
        }
        else if (m_start_direction == DIR_LEFT) {
            pVideo->Draw_Rect(m_start_pos_x - pActive_Camera->m_x + m_rect.m_w, m_start_pos_y + (m_rect.m_h * 0.5f) - 5.0f - pActive_Camera->m_y, -(m_rect.m_w + m_max_distance), 10.0f, m_editor_pos_z - m_pos_z_delta, &whitealpha128);
        }
        else if (m_start_direction == DIR_DOWN) {
            pVideo->Draw_Rect(m_start_pos_x + (m_rect.m_w * 0.5f) - 5.0f - pActive_Camera->m_x, m_start_pos_y - pActive_Camera->m_y, 10.0f, m_max_distance + m_rect.m_h, m_editor_pos_z - m_pos_z_delta, &whitealpha128);
        }
        else if (m_start_direction == DIR_UP) {
            pVideo->Draw_Rect(m_start_pos_x + (m_rect.m_w * 0.5f) - 5.0f - pActive_Camera->m_x, m_start_pos_y - pActive_Camera->m_y + m_rect.m_h, 10.0f, -(m_rect.m_h + m_max_distance), m_editor_pos_z - m_pos_z_delta, &whitealpha128);
        }
    }

    Enemy::Draw(request);
}

float Flyon::Get_End_Distance(void) const
{
    switch (m_direction) {
    case DIR_LEFT: {
        return m_max_distance - (m_start_pos_x - m_pos_x);
    }
    case DIR_RIGHT: {
        return m_max_distance + (m_start_pos_x - m_pos_x);
    }
    case DIR_UP: {
        return m_max_distance - (m_start_pos_y - m_pos_y);
    }
    case DIR_DOWN: {
        return m_max_distance + (m_start_pos_y - m_pos_y);
    }
    default: {
        break;
    }
    }

    return 0;
}

void Flyon::Update_Dest_Vel(void)
{
    if (m_direction == DIR_UP) {
        m_dest_velx = 0.0f;
        m_dest_vely = -m_speed;
    }
    else if (m_direction == DIR_DOWN) {
        m_dest_velx = 0.0f;
        m_dest_vely = m_speed;
    }
    else if (m_direction == DIR_LEFT) {
        m_dest_velx = -m_speed;
        m_dest_vely = 0.0f;
    }
    else if (m_direction == DIR_RIGHT) {
        m_dest_velx = m_speed;
        m_dest_vely = 0.0f;
    }
    else {
        m_dest_velx = 0.0f;
        m_dest_vely = 0.0f;
    }
}

bool Flyon::Is_Draw_Valid(void)
{
    bool valid = Enemy::Is_Draw_Valid();

    // if editor enabled
    if (editor_enabled) {
        // if active mouse object
        if (pMouseCursor->m_active_object == this) {
            return true;
        }
    }

    return valid;
}

CollisionValidType Flyon::Validate_Collision(Sprite* obj)
{
    if (obj->m_massive_type != MASS_MASSIVE)
        return COL_VTYPE_NOT_VALID;
    if (dynamic_cast<const LevelPlayer*>(obj))
        return COL_VTYPE_INTERNAL;
    if (dynamic_cast<const Ball*>(obj))
        return COL_VTYPE_BLOCKING;
    return COL_VTYPE_NOT_VALID;
}

void Flyon::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    // unknown direction
    if (!player || collision->m_direction == DIR_UNDEFINED) {
        return;
    }
    if (player->m_invincible) {
        DownGrade(true);
        return;
    }

    if (player->m_alex_type != ALEX_SMALL && !player->m_invincible && collision->m_direction == m_direction) {
        // todo : create again
        //pAudio->PlaySound( "player/alex_au.ogg", RID_ALEX_AU );
        player->Action_Jump(true);
    }

    player->DownGrade_Player();
}

void Flyon::Handle_out_of_Level(ObjectDirection dir)
{
    // Flyons don’t die in abyss.
    if (dir == DIR_BOTTOM)
        return;
    else
        Enemy::Handle_out_of_Level(dir);
}

void Flyon::Editor_Activate(void)
{
    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // direction
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_flyon_direction"));

    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("up"), DIR_UP));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("down"), DIR_DOWN));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("left"), DIR_LEFT));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("right"), DIR_RIGHT));

    combobox->setText(UTF8_(Get_Direction_Name(m_start_direction).c_str()));
    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Flyon::Editor_Direction_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Direction it moves into."), combobox);

    // image dir
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_flyon_image_dir"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Image directory"), UTF8_("Directory containing the images"), editbox);

    editbox->setText(path_to_utf8(m_img_dir).c_str());
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Flyon::Editor_Image_Dir_Text_Changed, this));

    // max distance
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_flyon_max_distance"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Distance"), _("Movable Distance into its direction"), editbox);

    // editbox->setValidationString("^[+]?\\d*$");
    editbox->setText(int_to_string(static_cast<int>(m_max_distance)));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Flyon::Editor_Max_Distance_Text_Changed, this));

    // speed
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_flyon_speed"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Speed"), UTF8_("Initial speed when jumping out"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_speed, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Flyon::Editor_Speed_Text_Changed, this));

    // init
    Editor_Init();
}

bool Flyon::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    Set_Direction(static_cast<ObjectDirection>(item->getID()));

    return true;
}

bool Flyon::Editor_Image_Dir_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Image_Dir(utf8_to_path(str_text));

    return true;
}

bool Flyon::Editor_Max_Distance_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Max_Distance(static_cast<float>(string_to_int(str_text)));

    return true;
}

bool Flyon::Editor_Speed_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Speed(string_to_float(str_text));

    return true;
}

std::string Flyon::Create_Name(void) const
{
    std::string name = "Flyon "; // dup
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

const bool registered_flyon = Register_Level_Object<Flyon>("enemy", "flyon");

} // namespace
} // namespace TSC
