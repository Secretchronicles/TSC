/***************************************************************************
 * thromp.cpp  -  falling stone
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
#include "../enemies/thromp.hpp"
#include "spikeball.hpp"
#include "../objects/ball.hpp"
#include "../objects/crate.hpp"
#include "../core/game_core.hpp"
#include "../video/animation.hpp"
#include "../level/level_player.hpp"
#include "../level/level.hpp"
#include "../gui/hud.hpp"
#include "../video/gl_surface.hpp"
#include "../user/savegame/save.hpp"
#include "../core/sprite_manager.hpp"
#include "../input/mouse.hpp"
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

namespace {
constexpr int default_max_distance = 200;
}

/* *** *** *** *** *** *** Thromp *** *** *** *** *** *** *** *** *** *** *** */

Thromp::Thromp(SpriteManager* sprite_manager)
    : Enemy(sprite_manager)
{
    Thromp::Init();
}

Thromp::Thromp(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : Enemy(sprite_manager)
{
    Thromp::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    // image directory
    Set_Image_Dir(utf8_to_path(attributes.fetch("image_dir", path_to_utf8(m_img_dir))));

    // direction
    Set_Direction(Get_Direction_Id(attributes.fetch("direction", Get_Direction_Name(m_start_direction))));

    // max distance
    Set_Max_Distance(attributes.fetch<int>("max_distance", static_cast<int>(m_max_distance)));

    // speed
    Set_Speed(attributes.fetch<float>("speed", m_speed));
}


Thromp::~Thromp(void)
{
    //
}

void Thromp::Init(void)
{
    m_type = TYPE_THROMP;
    m_name = "Thromp";
    m_pos_z = 0.093f;
    m_camera_range = 1000;
    m_can_be_on_ground = false;
    m_fire_resistant = true;

    m_state = STA_STAY;
    m_move_back = false;
    m_dest_velx = 0;
    m_dest_vely = 0;
    m_img_dir = utf8_to_path("enemy/thromp/");
    Set_Direction(DIR_DOWN);
    Set_Speed(7);
    Set_Max_Distance(default_max_distance);

    m_kill_sound = "enemy/thromp/die.ogg";
    m_kill_points = 200;
}

Thromp* Thromp::Create_Copy() const
{
    Thromp* thromp = new Thromp(m_sprite_manager);
    thromp->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    thromp->Set_Image_Dir(m_img_dir);
    thromp->Set_Direction(m_start_direction);
    thromp->Set_Max_Distance(m_max_distance);
    thromp->Set_Speed(m_speed);
    return thromp;
}

std::string Thromp::Get_XML_Type_Name()
{
    return "thromp";
}

xmlpp::Element* Thromp::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Enemy::Save_To_XML_Node(p_element);

    Add_Property(p_node, "image_dir", path_to_utf8(m_img_dir));
    Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));
    Add_Property(p_node, "max_distance", static_cast<int>(m_max_distance));
    Add_Property(p_node, "speed", m_speed);

    return p_node;
}

void Thromp::Load_From_Savegame(SaveLevelObject* save_object)
{
    const auto direction = Get_Direction_Id(save_object->Get_Value("thromp_start_direction"));
    if (direction == DIR_UP || direction == DIR_DOWN || direction == DIR_LEFT || direction == DIR_RIGHT)
        Set_Direction(direction);

    const auto image_dir = save_object->Get_Value("thromp_image_dir");
    if (!image_dir.empty() && image_dir != path_to_utf8(m_img_dir))
        Set_Image_Dir(utf8_to_path(image_dir));

    Enemy::Load_From_Savegame(save_object);
    Set_Speed(save_object->Read_Float("thromp_speed").value_or(m_speed));
    Set_Max_Distance(save_object->Read_Float("thromp_max_distance").value_or(m_max_distance));

    // Restore the attack image without activating or changing the saved velocity.
    if (!m_dead) {
        m_move_back = save_object->Read_Int("move_back").value_or(0) > 0;
        Set_Image_Set(m_state == STA_FLY && !m_move_back ? "active" : "main");
    }
}

bool Thromp::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    Enemy::Save_To_Savegame_XML_Node(p_element);

    Add_Property(p_element, "thromp_start_direction", Get_Direction_Name(m_start_direction));
    Add_Property(p_element, "thromp_image_dir", path_to_utf8(m_img_dir));
    SaveLevelObject::Write_Float(p_element, "thromp_speed", m_speed);
    SaveLevelObject::Write_Float(p_element, "thromp_max_distance", m_max_distance);

    // move_back ( only save if needed )
    if (m_move_back) {
        Add_Property(p_element, "move_back", int_to_string(m_move_back));
    }

    return true;
}

void Thromp::Set_Image_Dir(fs::path dir)
{
    if (dir.empty()) {
        return;
    }

    // if not image directory
    if (!File_Exists(pResource_Manager->Get_Game_Pixmap(path_to_utf8(dir / utf8_to_path("/up.settings")))) && !File_Exists(pResource_Manager->Get_Game_Pixmap(path_to_utf8(dir /  utf8_to_path("/up.png"))))) {
        cerr << "Warning: Thromp image files not found; does the thromp directory "
             << path_to_utf8(dir) << " exist?" << endl;
        return;
    }

    m_img_dir = dir;

    Update_Images();
}

void Thromp::Set_Direction(const ObjectDirection dir, bool initial /* = true */)
{
    // already set
    if (m_start_direction == dir) {
        return;
    }

    Enemy::Set_Direction(dir, initial);

    Update_Distance_Rect();
    Update_Dest_Vel();
    Update_Images();
}

float Thromp::Upgrade_Legacy_Max_Distance(XmlAttributes& attributes)
{
    const auto distance = attributes.fetch<int>("max_distance", default_max_distance);
    return static_cast<float>(std::max(0, distance)) + 36.0f;
}

void Thromp::Set_Max_Distance(float nmax_distance)
{
    m_max_distance = nmax_distance;

    if (m_max_distance < 0) {
        m_max_distance = 0;
    }

    Update_Distance_Rect();
}

void Thromp::Set_Speed(float val)
{
    if (val < 0.1f) {
        val = 0.1f;
    }

    m_speed = val;

    Update_Dest_Vel();
}

void Thromp::Activate(void)
{
    if (m_state == STA_FLY) {
        return;
    }

    m_state = STA_FLY;

    m_velx = m_dest_velx;
    m_vely = m_dest_vely;
    m_move_back = false;

    // active image
    Set_Image_Set("active");
}

bool Thromp::Move_Back(void)
{
    if (m_state == STA_STAY || m_move_back) {
        return false;
    }

    m_velx = -m_dest_velx * 0.01f;
    m_vely = -m_dest_vely * 0.01f;

    m_move_back = true;

    // default image
    Set_Image_Set("main");

    return true;
}

void Thromp::DownGrade(bool force /* = false */)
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

void Thromp::Update_Normal_Dying()
{
    Set_Active(false);
}

void Thromp::Update(void)
{
    Enemy::Update();


    if (!Can_Update_In_Range()) {
        return;
    }

    Update_Animation();

    // standing ( waiting )
    if (m_state == STA_STAY) {
        GLRect final_distance = Get_Final_Distance_Rect();

        // if player is in front then activate
        if (Has_Player_In_Region(final_distance)) {
            Activate();
        }
    }
    // flying ( moving into the destination direction )
    else {
        // distance to final position
        float dist_to_final_pos = 0;
        // multiplier for the minimal velocity
        float vel_mod_min = 1;

        /* slow down
         * only if the velocity is not too small for the given distance to the final position
         * final velocity should not get smaller on the last 10% to the final position
        */
        if (m_direction == DIR_LEFT) {
            dist_to_final_pos = m_max_distance - (m_start_pos_x - m_pos_x);

            // move back
            if (m_move_back) {
                vel_mod_min = (dist_to_final_pos + (m_max_distance * 0.1f)) / m_max_distance;
                if (-m_velx > m_dest_velx * vel_mod_min) {
                    m_velx *= 1 + (0.2f * pFramerate->m_speed_factor);
                }
            }

        }
        else if (m_direction == DIR_RIGHT) {
            dist_to_final_pos = m_max_distance + (m_start_pos_x - m_pos_x);

            // move back
            if (m_move_back) {
                vel_mod_min = (dist_to_final_pos + (m_max_distance * 0.1f)) / m_max_distance;
                if (-m_velx < m_dest_velx * vel_mod_min) {
                    m_velx *= 1 + (0.2f * pFramerate->m_speed_factor);
                }
            }
        }
        else if (m_direction == DIR_UP) {
            dist_to_final_pos = m_max_distance - (m_start_pos_y - m_pos_y);

            // move back
            if (m_move_back) {
                vel_mod_min = (dist_to_final_pos + (m_max_distance * 0.1f)) / m_max_distance;
                if (-m_vely > m_dest_vely * vel_mod_min) {
                    m_vely *= 1 + (0.2f * pFramerate->m_speed_factor);
                }
            }
        }
        else if (m_direction == DIR_DOWN) {
            dist_to_final_pos = m_max_distance + (m_start_pos_y - m_pos_y);

            // move back
            if (m_move_back) {
                vel_mod_min = (dist_to_final_pos + (m_max_distance * 0.1f)) / m_max_distance;
                if (-m_vely < m_dest_vely * vel_mod_min) {
                    m_vely *= 1 + (0.2f * pFramerate->m_speed_factor);
                }
            }
        }

        // reached final position move back
        if (!m_move_back && dist_to_final_pos < 0.0f) {
            Move_Back();
        }
        // reached original position
        else if (m_move_back && dist_to_final_pos > m_max_distance) {
            m_state = STA_STAY;
            Set_Pos(m_start_pos_x, m_start_pos_y);
            // unset velocity
            Set_Velocity(0, 0);

            m_move_back = false;
        }
    }
}

void Thromp::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // draw distance rect
    if (editor_level_enabled) {
        GLRect final_distance = Get_Final_Distance_Rect();
        final_distance.m_x -= pActive_Camera->m_x;
        final_distance.m_y -= pActive_Camera->m_y;

        pVideo->Draw_Rect(&final_distance, m_pos_z - m_pos_z_delta, &whitealpha128);
    }

    Enemy::Draw(request);
}

void Thromp::Update_Images(void)
{
    // clear images
    Clear_Images();
    // set images
    Add_Image_Set("main", m_img_dir / utf8_to_path(Get_Direction_Name(m_start_direction) + ".imgset"));
    Add_Image_Set("active", m_img_dir / utf8_to_path(Get_Direction_Name(m_start_direction) + "_active.imgset"));
    // set start image
    Set_Image_Set("main", true);

    // set active image
    if (m_state == STA_FLY) {
        Set_Image_Set("active");
    }
}

void Thromp::Update_Dest_Vel(void)
{
    if (m_start_direction == DIR_UP) {
        m_dest_velx = 0;
        m_dest_vely = -m_speed;
    }
    else if (m_start_direction == DIR_DOWN) {
        m_dest_velx = 0;
        m_dest_vely = m_speed;
    }
    else if (m_start_direction == DIR_LEFT) {
        m_dest_velx = -m_speed;
        m_dest_vely = 0;
    }
    else if (m_start_direction == DIR_RIGHT) {
        m_dest_velx = m_speed;
        m_dest_vely = 0;
    }
    else {
        m_dest_velx = 0;
        m_dest_vely = 0;
    }
}

void Thromp::Update_Distance_Rect(void)
{
    if (m_start_direction == DIR_UP) {
        m_distance_rect.m_x = m_col_pos.m_x;
        m_distance_rect.m_y = -m_max_distance;
        m_distance_rect.m_w = m_col_rect.m_w;
        m_distance_rect.m_h = m_max_distance;
    }
    else if (m_start_direction == DIR_DOWN) {
        m_distance_rect.m_x = m_col_pos.m_x;
        m_distance_rect.m_y = 0;
        m_distance_rect.m_w = m_col_rect.m_w;
        m_distance_rect.m_h = m_max_distance;
    }
    else if (m_start_direction == DIR_LEFT) {
        m_distance_rect.m_x = -m_max_distance;
        m_distance_rect.m_y = m_col_pos.m_y;
        m_distance_rect.m_w = m_max_distance;
        m_distance_rect.m_h = m_col_rect.m_h;
    }
    else if (m_start_direction == DIR_RIGHT) {
        m_distance_rect.m_x = 0;
        m_distance_rect.m_y = m_col_pos.m_y;
        m_distance_rect.m_w = m_max_distance;
        m_distance_rect.m_h = m_col_rect.m_h;
    }
}

GLRect Thromp::Get_Final_Distance_Rect(void) const
{
    GLRect final_distance = m_distance_rect;

    final_distance.m_x += m_rect.m_x;
    final_distance.m_y += m_rect.m_y;

    if (m_start_direction == DIR_LEFT || m_start_direction == DIR_RIGHT) {
        final_distance.m_x += m_rect.m_w;
        final_distance.m_w -= m_rect.m_w;
    }
    else if (m_start_direction == DIR_UP || m_start_direction == DIR_DOWN) {
        final_distance.m_y += m_rect.m_h;
        final_distance.m_h -= m_rect.m_h;
    }

    return final_distance;
}

bool Thromp::Is_Draw_Valid(void)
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

void Thromp::Generate_Smoke(unsigned int amount /* = 20 */) const
{
    // smoke on the destination direction
    float smoke_x;
    float smoke_y;
    float smoke_width;
    float smoke_height;

    if (m_direction == DIR_DOWN) {
        smoke_x = m_pos_x;
        smoke_y = m_pos_y + m_rect.m_h - 5;
        smoke_width = m_col_rect.m_w;
        smoke_height = 1;
    }
    else if (m_direction == DIR_UP) {
        smoke_x = m_pos_x;
        smoke_y = m_pos_y + 5;
        smoke_width = m_col_rect.m_w;
        smoke_height = 1;
    }
    else if (m_direction == DIR_LEFT) {
        smoke_x = m_pos_x + 5;
        smoke_y = m_pos_y;
        smoke_width = 1;
        smoke_height = m_col_rect.m_h;
    }
    else if (m_direction == DIR_RIGHT) {
        smoke_x = m_pos_x + m_rect.m_w - 5;
        smoke_y = m_pos_y;
        smoke_width = 1;
        smoke_height = m_col_rect.m_h;
    }
    else {
        return;
    }

    // animation
    auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
    anim->Set_Emitter_Rect(smoke_x, smoke_y, smoke_width, smoke_height);
    anim->Set_Image(pVideo->Get_Surface("animation/particles/smoke.png"));
    anim->Set_Quota(amount);
    anim->Set_Pos_Z(m_pos_z + m_pos_z_delta);
    anim->Set_Time_to_Live(1, 1);
    anim->Set_Direction_Range(180, 180);
    anim->Set_Speed(0.05f, 0.4f);
    anim->Set_Fading_Alpha(true);
    anim->Set_Const_Rotation_Z(-2, 4);
    anim->Emit();
    if (m_sprite_manager)
        m_sprite_manager->Add_Animation(std::move(anim));
}

CollisionValidType Thromp::Validate_Collision(Sprite* obj)
{
    // basic validation checking
    CollisionValidType basic_valid = Validate_Collision_Ghost(obj);

    // found valid collision
    if (basic_valid != COL_VTYPE_NOT_POSSIBLE) {
        return basic_valid;
    }

    // On the return stroke, contact with a rider doesn't block travel.
    const auto fallback = m_massive_type == MASS_MASSIVE || m_move_back ? COL_VTYPE_INTERNAL : COL_VTYPE_BLOCKING;
    const auto validation = Validate_Rider_Collision(obj, fallback);
    if (validation != COL_VTYPE_NOT_POSSIBLE)
        return validation;

    // Enemy riders have already been handled above.
    if (obj->m_massive_type == MASS_MASSIVE) {
        return COL_VTYPE_INTERNAL;
    }
    if (obj->m_massive_type == MASS_HALFMASSIVE) {
        // if moving downwards and the object is on bottom
        if (m_vely >= 0 && Is_On_Top(obj)) {
            // if moving back collide with nothing
            if (!m_move_back) {
                return COL_VTYPE_BLOCKING;
            }
        }
    }

    return COL_VTYPE_NOT_VALID;
}

void Thromp::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (!player)
        return;

    if (player->m_invincible) {
        DownGrade(true);
        return;
    }

    // front
    if (collision->m_direction == m_direction) {
        player->DownGrade_Player();

        if (Move_Back()) {
            pAudio->Play_Sound("enemy/thromp/hit.ogg");
            Generate_Smoke();
        }
    }
    else {
        Handle_Move_Object_Collision(collision);
    }
    // left/right of front direction doesn't harm
}

void Thromp::Handle_Collision_Enemy(ObjectCollision* collision)
{
    // destination direction collision
    if (collision->m_direction == m_direction) {
        // if active
        if (m_state == STA_FLY) {
            auto* enemy = dynamic_cast<Enemy*>(collision->m_obj);
            if (!enemy)
                return;

            // enemies that only hit us
            if (dynamic_cast<Spikeball*>(enemy)) {
                // hits us
                DownGrade(true);
            }
            // kill enemy
            else {
                pAudio->Play_Sound(enemy->m_kill_sound);
                gp_hud->Add_Points(enemy->m_kill_points, m_pos_x + m_image->m_w / 3, m_pos_y - 5, "", static_cast<uint8_t>(255), true);
                enemy->DownGrade(true);

                if (!m_move_back) {
                    Generate_Smoke();
                }
            }

        }
    }
    else {
        Handle_Move_Object_Collision(collision);
    }
}

void Thromp::Handle_Collision_Massive(ObjectCollision* collision)
{
    Send_Collision(collision);

    // Ignore balls.
    if (dynamic_cast<Ball*>(collision->m_obj))
        return;

    if (auto* crate = dynamic_cast<Crate*>(collision->m_obj); crate && collision->m_direction == DIR_TOP) {
        // Ouch. Crate from above.
        DownGrade(true);
        crate->Reset_On_Ground();
    }

    if (Move_Back()) {
        pAudio->Play_Sound("enemy/thromp/hit.ogg");
        Generate_Smoke();
    }
}

void Thromp::Handle_out_of_Level(ObjectDirection dir)
{
    if (Move_Back()) {
        pAudio->Play_Sound("enemy/thromp/hit.ogg");
        Generate_Smoke();
    }
}

void Thromp::Editor_Activate(void)
{
    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // direction
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_thromp_direction"));

    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("up"), DIR_UP));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("down"), DIR_DOWN));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("left"), DIR_LEFT));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("right"), DIR_RIGHT));

    combobox->setText(UTF8_(Get_Direction_Name(m_start_direction).c_str()));
    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Thromp::Editor_Direction_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Direction it moves into."), combobox);

    // image dir
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_thromp_image_dir"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Image directory"), UTF8_("Directory containing the images"), editbox);

    editbox->setText(path_to_utf8(m_img_dir).c_str());
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Thromp::Editor_Image_Dir_Text_Changed, this));

    // max distance
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_thromp_max_distance"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Distance"), UTF8_("Detection distance into its direction"), editbox);

    // editbox->setValidationString("^[+]?\\d*$");
    editbox->setText(int_to_string(static_cast<int>(m_max_distance)));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Thromp::Editor_Max_Distance_Text_Changed, this));

    // speed
    editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_thromp_speed"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Speed"), UTF8_("Speed when activated"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_speed, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Thromp::Editor_Speed_Text_Changed, this));

    // init
    Editor_Init();
}

bool Thromp::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    Set_Direction(static_cast<ObjectDirection>(item->getID()));

    return true;
}

bool Thromp::Editor_Image_Dir_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Image_Dir(utf8_to_path(str_text));

    return true;
}

bool Thromp::Editor_Max_Distance_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Max_Distance(static_cast<float>(string_to_int(str_text)));

    return true;
}

bool Thromp::Editor_Speed_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Speed(string_to_float(str_text));

    return true;
}

std::string Thromp::Create_Name(void) const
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

const bool registered_thromp = Register_Level_Object("enemy", "thromp",
    [](XmlAttributes& attributes, int engine_version, SpriteManager* manager) -> std::vector<Sprite*> {
        auto* thromp = new Thromp(attributes, manager);
        if (engine_version < 25)
            thromp->Set_Max_Distance(Thromp::Upgrade_Legacy_Max_Distance(attributes));
        return {thromp};
    });

} // namespace
} // namespace TSC
