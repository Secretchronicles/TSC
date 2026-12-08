/***************************************************************************
 * rokko.cpp  -  giant, slow-moving bullet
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

#include "../level/object_factory.hpp"
#include "../enemies/rokko.hpp"
#include "../core/game_core.hpp"
#include "../level/level_player.hpp"
#include "../video/animation.hpp"
#include "../gui/hud.hpp"
#include "../video/gl_surface.hpp"
#include "../video/renderer.hpp"
#include "../input/mouse.hpp"
#include "../core/i18n.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/global_basic.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "../user/savegame/save_level.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** Rokko *** *** *** *** *** *** *** *** *** *** *** */

const float Rokko::m_corrected_pos_z_delta = 10 * Sprite::m_pos_z_delta;

Rokko::Rokko(SpriteManager* sprite_manager)
    : Enemy(sprite_manager)
{
    Rokko::Init();
}

Rokko::Rokko(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : Enemy(sprite_manager)
{
    Rokko::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    // direction
    Set_Direction(Get_Direction_Id(attributes.fetch("direction", Get_Direction_Name(m_start_direction))));

    // speed
    Set_Speed(attributes.fetch<float>("speed", m_speed));
}


Rokko::~Rokko(void)
{
    //
}

void Rokko::Init(void)
{
    m_type = TYPE_ROKKO;
    m_name = "Rokko";
    m_massive_type = MASS_PASSIVE;
    m_pos_z = 0.03f;
    m_gravity_max = 0;
    m_editor_pos_z = 0.09f;
    m_can_be_on_ground = false;
    m_camera_range = 4000;
    Set_Active(false);

    m_fire_resistant = true;
    m_ice_resistance = 1;
    m_can_be_hit_from_shell = false;

    Set_Direction(DIR_LEFT);
    Set_Speed(8.5f);
    m_min_distance_front = 200;
    Set_Max_Distance_Front(1000);
    Set_Max_Distance_Sides(400);
    m_state = STA_STAY;
    m_manual = false;

    m_smoke_counter = 0;

    m_kill_sound = "enemy/rokko/hit.wav";
    m_kill_points = 250;

    Add_Image_Set("fly", "enemy/rokko/yellow/fly.imgset");
    Add_Image_Set("break", "enemy/rokko/yellow/break.imgset", 0, NULL, &m_break_end);

    Set_Image_Set("fly", true);
}

Rokko* Rokko::Create_Copy() const
{
    Rokko* rokko = new Rokko(m_sprite_manager);
    rokko->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    rokko->Set_Direction(m_start_direction);
    rokko->Set_Speed(m_speed);
    return rokko;
}

std::string Rokko::Get_XML_Type_Name()
{
    return "rokko";
}

xmlpp::Element* Rokko::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = Enemy::Save_To_XML_Node(p_element);

    Add_Property(p_node, "direction", Get_Direction_Name(m_start_direction));
    Add_Property(p_node, "speed", m_speed);

    return p_node;
}


void Rokko::Load_From_Savegame(SaveLevelObject* save_object)
{
    const auto start_direction = Get_Direction_Id(save_object->Get_Value("rokko_start_direction"));
    if (start_direction >= DIR_LEFT && start_direction <= DIR_DOWN)
        Set_Direction(start_direction);
    if (const auto direction = save_object->Read_Int("direction"); direction && *direction >= DIR_LEFT && *direction <= DIR_DOWN)
        Set_Direction(static_cast<ObjectDirection>(*direction), false);

    Enemy::Load_From_Savegame(save_object);
    if (const auto speed = save_object->Read_Float("rokko_speed"))
        Set_Speed(*speed);
    if (const auto distance = save_object->Read_Float("rokko_distance_front"))
        Set_Max_Distance_Front(*distance);
    if (const auto distance = save_object->Read_Float("rokko_distance_sides"))
        Set_Max_Distance_Sides(*distance);

    m_manual = save_object->Get_Value("rokko_manual") == "1";

    const auto smoke_phase = save_object->Read_Float("rokko_smoke_phase");
    if (m_dead) {
        // Saves omit the active flag while the wreck is still visible.
        if (!save_object->exists("active"))
            Set_Active(true);
        if (m_active) {
            if (Set_Image_Set("break")) {
                const int frame = save_object->Read_Int("rokko_break_frame").value_or(0);
                if (frame >= 0 && frame <= m_anim_img_end - m_anim_img_start) {
                    Set_Image_Num(m_anim_img_start + frame);
                    m_anim_counter = std::max(0, save_object->Read_Int("rokko_break_elapsed").value_or(0));
                    if (m_curr_img == m_break_end && save_object->Get_Value("rokko_break_finished") == "1")
                        Set_Animation(false);
                }
            }
            if (!save_object->Read_Float("actor_gravity_max"))
                m_gravity_max = 26.0f;
            m_smoke_counter = std::clamp(smoke_phase.value_or(0.0f), 0.0f, 2.0f);
        }
        return;
    }

    // Don't activate if still waiting to launch.
    if (m_state != STA_FLY)
        return;

    const float vx = m_velx;
    const float vy = m_vely;
    const bool active = m_active;
    const bool has_smoke_phase = save_object->exists("rokko_smoke_phase");
    Activate(false);

    // Old saves without velocity used the default launch speed on load.
    if (has_smoke_phase || save_object->exists("velx") || save_object->exists("vely"))
        Set_Velocity(vx, vy);
    if (save_object->exists("active"))
        Set_Active(active);
    m_smoke_counter = std::clamp(smoke_phase.value_or(0.0f), 0.0f, 1.0f);
}

bool Rokko::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    if (!Enemy::Save_To_Savegame_XML_Node(element))
        return false;

    Add_Property(element, "rokko_start_direction", Get_Direction_Name(m_start_direction));
    SaveLevelObject::Write_Float(element, "rokko_speed", m_speed);
    SaveLevelObject::Write_Float(element, "rokko_distance_front", m_max_distance_front);
    SaveLevelObject::Write_Float(element, "rokko_distance_sides", m_max_distance_sides);
    if (m_manual)
        Add_Property(element, "rokko_manual", 1);
    if (m_dead ? m_active : m_state == STA_FLY)
        SaveLevelObject::Write_Float(element, "rokko_smoke_phase", m_smoke_counter);
    if (m_dead && m_active && m_curr_img >= m_anim_img_start && m_curr_img <= m_anim_img_end) {
        Add_Property(element, "rokko_break_frame", m_curr_img - m_anim_img_start);
        Add_Property(element, "rokko_break_elapsed", m_anim_counter);
        if (!m_anim_enabled && m_curr_img == m_break_end)
            Add_Property(element, "rokko_break_finished", 1);
    }
    return true;
}

void Rokko::Set_Direction(const ObjectDirection dir, bool new_start_direction /* = true */)
{
    // already set
    if (m_direction == dir && (!new_start_direction || m_start_direction == dir)) {
        return;
    }

    // clear old images
    //Clear_Images();

    Enemy::Set_Direction(dir, new_start_direction);

    if (m_direction == DIR_LEFT) {
        Set_Rotation(0.0f, 0.0f, 0.0f, new_start_direction);
    }
    else if (m_direction == DIR_RIGHT) {
        Set_Rotation(0.0f, 180.0f, 0.0f, new_start_direction);
    }
    else if (m_direction == DIR_UP) {
        Set_Rotation(0.0f, 0.0f, 90.0f, new_start_direction);
    }
    else if (m_direction == DIR_DOWN) {
        Set_Rotation(0.0f, 180.0f, 270.0f, new_start_direction);
    }
    else {
        cerr << "Warning: Unknown Rokko direction " << Get_Direction_Name(dir) << endl;
    }

    Update_Position_Rect();
}

void Rokko::Set_Speed(float nspeed)
{
    if (nspeed < 2.0f) {
        nspeed = 2.0f;
    }

    m_speed = nspeed;
}

void Rokko::Set_Max_Distance_Front(float distance)
{
    if (distance < m_min_distance_front) {
        distance = m_min_distance_front;
    }

    m_max_distance_front = distance;
}

void Rokko::Set_Max_Distance_Sides(float distance)
{
    if (distance < 50.0f) {
        distance = 50.0f;
    }

    m_max_distance_sides = distance;
}

void Rokko::Activate(bool with_sound /* = true */)
{
    if (with_sound) {
        pAudio->Play_Sound("enemy/rokko/activate.wav");
    }

    m_state = STA_FLY;
    m_massive_type = MASS_MASSIVE;
    Set_Active(true);

    if (m_direction == DIR_LEFT) {
        Set_Velocity(-m_speed, 0.0f);
    }
    else if (m_direction == DIR_RIGHT) {
        Set_Velocity(m_speed, 0.0f);
    }
    else if (m_direction == DIR_UP) {
        Set_Velocity(0.0f, -m_speed);
    }
    else if (m_direction == DIR_DOWN) {
        Set_Velocity(0.0f, m_speed);
    }
}

void Rokko::DownGrade(bool force /* = false */)
{
    Set_Dead(true);
    Set_Image_Set("break");
    m_massive_type = MASS_PASSIVE;
    m_gravity_max = 26.0f;
    m_vely = 0;

    if (!force) {
        // animation
        auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
        Generate_Hit_Animation(anim.get());

        anim->Set_Quota(8);
        anim->Set_Speed(4, 1);
        anim->Set_Scale(0.9f);
        anim->Emit();
        if (m_sprite_manager)
            m_sprite_manager->Add_Animation(std::move(anim));
    }
}

void Rokko::Update_Normal_Dying(void)
{
    Apply_Gravity(1.5f);
    if(m_curr_img == m_break_end) {
        Set_Animation(false);
    }

    Move(m_velx, m_vely);

    if (m_rotation - m_start_rotation < 90) {
        Add_Rotation_Z(pFramerate->m_speed_factor);
    }

    // generate smoke
    m_smoke_counter += pFramerate->m_speed_factor * 4;
    if (m_smoke_counter >= 2.0f) {
        Generate_Smoke(static_cast<int>(m_smoke_counter));
        Generate_Sparks(static_cast<int>(m_smoke_counter * 0.5f));
        m_smoke_counter -= static_cast<int>(m_smoke_counter);
    }

    // Stop the breaking animation below its own scene.
    if (const auto* bounds = Get_Movement_Bounds();
        !bounds || m_col_rect.m_y - 200.0f > bounds->m_y + game_res_h) {
        m_rotation = 0.0f;
        m_massive_type = MASS_PASSIVE;
        Set_Active(false);
        m_velx = 0.0f;
    }
}

void Rokko::Update_Instant_Dying()
{
    Update_Normal_Dying();
}

void Rokko::Update(void)
{
    Enemy::Update();

    if (!Can_Update_In_Range())
    {
        // Enemy::Is_Update_Valid returns false when dead, but we want
        // to continue to show the breaking animation
        Update_Animation();
        return;
    }

    // if not active
    if (m_state != STA_FLY) {
        // Wait for a non-ghost player in range unless the launch is manual.
        if (m_manual || !Has_Player_In_Region(Get_Final_Distance_Rect()))
            return;
        Activate();
    }

    Update_Animation();

    // generate smoke
    m_smoke_counter += pFramerate->m_speed_factor * 4.0f;
    if (m_smoke_counter >= 1.0f) {
        Generate_Smoke(static_cast<int>(m_smoke_counter));
        m_smoke_counter -= static_cast<int>(m_smoke_counter);
    }
}

void Rokko::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // draw distance rect
    if (editor_level_enabled) {
        GLRect final_distance = Get_Final_Distance_Rect();
        final_distance.m_x -= pActive_Camera->m_x;
        final_distance.m_y -= pActive_Camera->m_y;

        pVideo->Draw_Rect(&final_distance, m_pos_z - m_corrected_pos_z_delta, &whitealpha128);
    }

    bool create_request = false;

    if (!request) {
        create_request = true;
        // create request
        request = new SurfaceRequest();
    }

    // Draw
    Enemy::Draw(request);

    // alpha in debug mode
    if (editor_level_enabled) {
        request->m_color.alpha = 64;
    }

    if (create_request) {
        // add request
        pRenderer->Add(request);
    }
}

namespace {

GLRect Rokko_Bounds(const SurfaceRequest& image, const GLRect& rect)
{
    // Match the renderer: rotate around the center of the unrotated image,
    // apply the horizontal mirror, then scale and translate.
    const float half_w = image.m_w * 0.5f;
    const float half_h = image.m_h * 0.5f;
    float x = rect.m_x + rect.m_w * 0.5f - half_w;
    float y = rect.m_y + rect.m_h * 0.5f - half_h;
    float width = rect.m_w;
    float height = rect.m_h;
    if (image.m_rot_z == 90.0f || image.m_rot_z == 270.0f) {
        const float old_x = x;
        const float sign = image.m_rot_z == 90.0f ? 1.0f : -1.0f;
        x = -sign * y;
        y = sign * old_x;
        std::swap(width, height);
    }
    if (image.m_rot_y == 180.0f) {
        x = -x;
    }

    width *= image.m_scale_x;
    height *= image.m_scale_y;
    return GLRect(image.m_pos_x + (half_w + x) * image.m_scale_x - width * 0.5f,
                   image.m_pos_y + (half_h + y) * image.m_scale_y - height * 0.5f,
                   width, height);
}

}

void Rokko::Update_Position_Rect(void)
{
    if (!m_image || !m_start_image) {
        Sprite::Update_Position_Rect();
        return;
    }

    SurfaceRequest start_image;
    Draw_Image_Editor(&start_image);
    m_start_rect = Rokko_Bounds(start_image, GLRect(0, 0, start_image.m_w, start_image.m_h));

    SurfaceRequest current_image;
    if (editor_enabled) {
        current_image = start_image;
        m_rect = m_start_rect;
    }
    else {
        Draw_Image_Normal(&current_image);
        m_rect = Rokko_Bounds(current_image, GLRect(0, 0, current_image.m_w, current_image.m_h));
    }

    const GLSurface* surface = editor_enabled ? m_start_image : m_image;
    m_col_rect = Rokko_Bounds(current_image,
        GLRect(surface->m_col_pos.m_x, surface->m_col_pos.m_y, surface->m_col_w, surface->m_col_h));
    m_col_pos = GLPoint(m_col_rect.m_x - m_pos_x, m_col_rect.m_y - m_pos_y);

    Update_Valid_Draw();
}

GLRect Rokko::Get_Final_Distance_Rect(void) const
{
    const float width = m_max_distance_front - m_min_distance_front;
    const float side = m_max_distance_sides;
    const float x = m_col_rect.m_x + (m_col_rect.m_w - side) * 0.5f;
    const float y = m_col_rect.m_y + (m_col_rect.m_h - side) * 0.5f;
    switch (m_start_direction) {
    case DIR_LEFT:
        return GLRect(m_rect.m_x - m_max_distance_front, y, width, side);
    case DIR_RIGHT:
        return GLRect(m_rect.m_x + m_rect.m_w + m_min_distance_front, y, width, side);
    case DIR_UP:
        return GLRect(x, m_rect.m_y - m_max_distance_front, side, width);
    case DIR_DOWN:
        return GLRect(x, m_rect.m_y + m_rect.m_h + m_min_distance_front, side, width);
    default:
        return GLRect();
    }
}

void Rokko::Generate_Smoke(unsigned int amount /* = 10 */) const
{
    std::unique_ptr<ParticleEmitter> anim;

    // moving smoke particle animation
    anim = std::make_unique<ParticleEmitter>(m_sprite_manager);

    // not dead
    if (!m_dead) {
        if (m_direction == DIR_LEFT) {
            anim->Set_Emitter_Rect(m_pos_x + m_col_rect.m_w + 20, m_pos_y + 20, 6, m_rect.m_h - 40);
            anim->Set_Direction_Range(280, 100);
        }
        else if (m_direction == DIR_RIGHT) {
            anim->Set_Emitter_Rect(m_pos_x + 80, m_pos_y + 20, 6, m_rect.m_h - 40);
            anim->Set_Direction_Range(180, 100);
        }
        else if (m_direction == DIR_UP) {
            anim->Set_Emitter_Rect(m_pos_x + 150, m_pos_y + m_col_rect.m_h - 75, m_rect.m_w - 40, 6);
            anim->Set_Direction_Range(50, 80);
        }
        // down
        else {
            anim->Set_Emitter_Rect(m_pos_x + 160, m_pos_y - 30, m_rect.m_w - 40, 6);
            anim->Set_Direction_Range(240, 80);
        }

        anim->Set_Scale(0.3f, 0.4f);
    }
    // dead
    else {
        anim->Set_Emitter_Rect(m_pos_x + (m_col_rect.m_w * 0.2f), m_pos_y + (m_col_rect.m_h * 0.2f), m_col_rect.m_w * 0.3f, m_col_rect.m_h * 0.3f);
        anim->Set_Direction_Range(180, 180);
        anim->Set_Scale(0.3f, 0.6f);
    }

    // - m_pos_z_delta caused a weird graphical z pos bug with an ATI card
    anim->Set_Pos_Z(m_pos_z - m_corrected_pos_z_delta);
    anim->Set_Image(pVideo->Get_Surface("animation/particles/smoke_grey_big.png"));
    anim->Set_Quota(amount);
    anim->Set_Time_to_Live(0.8f, 0.8f);
    anim->Set_Speed(1.0f, 0.2f);
    anim->Set_Const_Rotation_Z(-1, 2);
    anim->Set_Color(Color(static_cast<uint8_t>(155), 150, 130));
    anim->Set_Fading_Alpha(true);

    anim->Emit();
    if (m_sprite_manager)
        m_sprite_manager->Add_Animation(std::move(anim));
}

void Rokko::Generate_Sparks(unsigned int amount /* = 5 */) const
{
    // animation
    auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
    anim->Set_Emitter_Rect(m_pos_x + m_col_rect.m_w * 0.2f, m_pos_y + m_rect.m_h * 0.2f, m_col_rect.m_w * 0.6f, m_rect.m_h * 0.6f);
    anim->Set_Pos_Z(m_pos_z + m_corrected_pos_z_delta);
    anim->Set_Quota(amount);
    anim->Set_Time_to_Live(0.2f, 0.1f);
    anim->Set_Speed(1.2f, 1.1f);
    anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
    anim->Set_Color(Color(static_cast<uint8_t>(250), 250, 200), Color(static_cast<uint8_t>(5), 5, 0, 0));
    anim->Set_Scale(0.3f, 0.3f);
    anim->Set_Fading_Size(true);
    anim->Set_Fading_Alpha(false);
    anim->Emit();
    if (m_sprite_manager)
        m_sprite_manager->Add_Animation(std::move(anim));
}

bool Rokko::Is_Draw_Valid(void)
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

CollisionValidType Rokko::Validate_Collision(Sprite* obj)
{
    if (obj->m_massive_type == MASS_MASSIVE) {
        switch (obj->m_type) {
        case TYPE_PLAYER: {
            return COL_VTYPE_INTERNAL;
        }
        case TYPE_BALL: {
            return COL_VTYPE_INTERNAL;
        }
        default: {
            break;
        }
        }

        return COL_VTYPE_NOT_VALID;
    }

    return COL_VTYPE_NOT_VALID;
}

void Rokko::Handle_Collision_Player(ObjectCollision* collision)
{
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    // if invalid
    if (!player || collision->m_direction == DIR_UNDEFINED) {
        return;
    }

    if (m_direction == DIR_LEFT || m_direction == DIR_RIGHT) {
        // if invincible
        if (player->m_invincible > 0.0f) {
            return;
        }

        if (collision->m_direction == DIR_TOP && player->m_state != STA_FLY) {
            gp_hud->Add_Points(m_kill_points, m_pos_x + m_rect.m_w / 3, m_pos_y - 10.0f, "", static_cast<uint8_t>(255), true);
            pAudio->Play_Sound(m_kill_sound);
            player->Action_Jump(true);

            player->Add_Kill_Multiplier();
            DownGrade();
        }
        else {
            player->DownGrade_Player();
        }
    }
    else if (m_direction == DIR_UP || m_direction == DIR_DOWN) {
        if ((collision->m_direction == DIR_LEFT || collision->m_direction == DIR_LEFT) && player->m_state == STA_FLY) {
            gp_hud->Add_Points(m_kill_points, m_pos_x, m_pos_y - 5.0f, "", static_cast<uint8_t>(255), true);
            pAudio->Play_Sound(m_kill_sound);

            player->Add_Kill_Multiplier();
            DownGrade();
        }
        else {
            player->DownGrade_Player();
        }
    }
}

void Rokko::Handle_out_of_Level(ObjectDirection dir)
{
    // fixme : needs a Handle_out_of_Level_Complete function
    //Set_Active( 0 );
}

void Rokko::Editor_Activate(void)
{
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // direction
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_rokko_direction"));

    combobox->addItem(new CEGUI::ListboxTextItem("left"));
    combobox->addItem(new CEGUI::ListboxTextItem("right"));
    combobox->addItem(new CEGUI::ListboxTextItem("up"));
    combobox->addItem(new CEGUI::ListboxTextItem("down"));

    combobox->setText(Get_Direction_Name(m_start_direction));
    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&Rokko::Editor_Direction_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Direction"), UTF8_("Direction it moves into."), combobox);

    // speed
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_rokko_speed"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Speed"), UTF8_("Speed when activated"), editbox);

    // editbox->setValidationString("[+]?[0-9]*\\.?[0-9]*");
    editbox->setText(float_to_string(m_speed, 6, false));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Rokko::Editor_Speed_Text_Changed, this));

    // init
    Editor_Init();
}

bool Rokko::Editor_Direction_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    Set_Direction(Get_Direction_Id(item->getText().c_str()));

    return true;
}

bool Rokko::Editor_Speed_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Speed(string_to_float(str_text));

    return true;
}

void Rokko::Set_Manual(bool manual)
{
    m_manual = manual;
}

bool Rokko::Get_Manual()
{
    return m_manual;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

const bool registered_rokko = Register_Level_Object<Rokko>("enemy", "rokko");

} // namespace
} // namespace TSC
