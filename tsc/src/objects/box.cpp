/***************************************************************************
 * box.cpp  -  class for the basic box handler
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

#include "../objects/box.hpp"
#include "../audio/audio.hpp"
#include "../core/camera.hpp"
#include "../core/framerate.hpp"
#include "../level/level.hpp"
#include "../core/game_core.hpp"
#include "../level/level_player.hpp"
#include "../video/gl_surface.hpp"
#include "../user/savegame/save.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/math/utilities.hpp"
#include "../core/i18n.hpp"
#include "../enemies/army.hpp"
#include "../enemies/bosses/army_boss.hpp"
#include "../gui/hud.hpp"
#include "../scripting/events/activate_event.hpp"
#include "../level/level.hpp"
#include "../core/global_basic.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"

#include <algorithm>

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** *** BaseBox *** *** *** *** *** *** *** *** *** */

BaseBox::BaseBox(SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager, "box")
{
    m_type = TYPE_ACTIVE_SPRITE;
    m_sprite_array = ARRAY_ACTIVE;
    m_massive_type = MASS_MASSIVE;
    m_name = _("Box");
    m_can_be_ground = true;
    Set_Scale_Directions(true, true, true, true);

    box_type = TYPE_UNDEFINED;
    m_item_image = NULL;
    m_pos_z = 0.055f;

    m_move_col_dir = DIR_UNDEFINED;
    m_move_counter = 0.0f;
    m_move_back = false;
    // default = usable once
    m_useable_count = 1;
    m_start_useable_count = 1;

    m_box_invisible = BOX_VISIBLE;

    m_particle_counter_active = 0.0f;
}

BaseBox::~BaseBox(void)
{
    //
}

void BaseBox::Load_Box_Properties(XmlAttributes& attributes)
{
    // Position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);

    // animation (`box_type' is set by subclasses’ constructors’ as default values)
    // FIXME: This should be in the respective subclasses somehow
    if (box_type != TYPE_SPIN_BOX && box_type != TYPE_TEXT_BOX)
        Set_Animation_Type(attributes.fetch("animation", m_anim_type));

    // Invisible
    Set_Invisible(static_cast<BoxInvisibleType>(string_to_float(attributes["invisible"])));

    // Usable count
    Set_Useable_Count(attributes.fetch<int>("useable_count", m_start_useable_count), true);
}

std::string BaseBox::Get_XML_Type_Name()
{
    // return is just as good as break here
    switch (box_type) {
    case TYPE_SPIN_BOX:
        return "spin";
    case TYPE_TEXT_BOX:
        return "text";
    default:
        return "bonus";
    }
}

xmlpp::Element* BaseBox::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = MovingSprite::Save_To_XML_Node(p_element);

    if (box_type != TYPE_SPIN_BOX && box_type != TYPE_TEXT_BOX) {
        // animation type
        Add_Property(p_node, "animation", m_anim_type);
        // best possible item
        Add_Property(p_node, "item", box_type);
    }

    // invisible
    Add_Property(p_node, "invisible", m_box_invisible);
    // useable count
    Add_Property(p_node, "useable_count", m_start_useable_count);

    return p_node;
}

void BaseBox::Load_From_Savegame(SaveLevelObject* save_object)
{
    if (save_object->exists("useable_count"))
        Set_Useable_Count(string_to_int(save_object->Get_Value("useable_count")));
    MovingSprite::Load_From_Savegame(save_object);

    if (m_box_invisible == BOX_INVISIBLE_SEMI_MASSIVE && save_object->exists("box_revealed"))
        m_massive_type = save_object->Get_Value("box_revealed") == "1" ? MASS_MASSIVE : MASS_PASSIVE;

    const auto direction = save_object->Read_Int("box_bump_dir");
    if (direction && *direction >= DIR_LEFT && *direction <= DIR_DOWN) {
        Set_Bump_Direction(static_cast<ObjectDirection>(*direction));
        m_move_counter = std::clamp(save_object->Read_Float("box_bump_elapsed").value_or(0.0f), 0.0f, 1.0f);
        m_move_back = save_object->Get_Value("box_bump_returning") == "1";
        const float scale_x = save_object->Read_Float("box_bump_scale_x").value_or(1.0f);
        const float scale_y = save_object->Read_Float("box_bump_scale_y").value_or(1.0f);
        Set_Scale_X(scale_x > 0.0f ? scale_x : 1.0f);
        Set_Scale_Y(scale_y > 0.0f ? scale_y : 1.0f);
        Update_Valid_Update();
    }
    else if (m_move_col_dir != DIR_UNDEFINED) {
        Set_Bump_Direction(DIR_UNDEFINED);
        m_move_counter = 0.0f;
        m_move_back = false;
        Set_Scale(1.0f);
        Update_Valid_Update();
    }
}

bool BaseBox::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    MovingSprite::Save_To_Savegame_XML_Node(p_element);

    Add_Property(p_element, "useable_count", int_to_string(m_useable_count));
    if (m_box_invisible == BOX_INVISIBLE_SEMI_MASSIVE)
        Add_Property(p_element, "box_revealed", m_massive_type == MASS_MASSIVE);
    if (m_move_col_dir != DIR_UNDEFINED) {
        Add_Property(p_element, "box_bump_dir", static_cast<int>(m_move_col_dir));
        SaveLevelObject::Write_Float(p_element, "box_bump_elapsed", m_move_counter);
        Add_Property(p_element, "box_bump_returning", m_move_back);
        SaveLevelObject::Write_Float(p_element, "box_bump_scale_x", m_scale_x);
        SaveLevelObject::Write_Float(p_element, "box_bump_scale_y", m_scale_y);
    }

    return true;
}

void BaseBox::Set_Animation_Type(const std::string& new_anim_type)
{
    // already set
    if (m_anim_type.compare(new_anim_type) == 0) {
        return;
    }

    Clear_Images();
    m_anim_type = new_anim_type;

    if (m_anim_type.compare("Bonus") == 0) {
        // disabled image
        Add_Image_Set("disabled", "game/box/disabled.imgset");
        // animation images
        Add_Image_Set("main", "game/box/yellow/bonus/bonus.imgset");

        Set_Image_Set("main");
    }
    else if (m_anim_type.compare("Default") == 0) {
        // disabled image
        Add_Image_Set("disabled", "game/box/disabled.imgset");
        // default
        Add_Image_Set("main", "game/box/yellow/default.imgset");

        Set_Image_Set("main");
    }
    else if (m_anim_type == "Text") {
        Add_Image_Set("disabled", "game/box/disabled.imgset");
        Add_Image_Set("main", "game/box/text.imgset");
        Set_Image_Set("main");
    }
    else if (m_anim_type.compare("Power") == 0) {
        // disabled image
        Add_Image_Set("disabled", "game/box/disabled.imgset");
        // animation images
        Add_Image_Set("main", "game/box/yellow/power.imgset");

        Set_Image_Set("main");
    }
    else if (m_anim_type.compare("Spin") == 0) {
        // disabled image
        Add_Image_Set("disabled", "game/box/yellow/spin/disabled.imgset");
        // animation images
        Add_Image_Set("main", "game/box/yellow/spin/still.imgset");
        Add_Image_Set("spin", "game/box/yellow/spin/spin.imgset");

        Set_Image_Set("main");
    }
    else {
        cerr << "Warning : Unknown Box Animation Type : " << m_anim_type << endl;
        Set_Animation_Type("Bonus");
    }
}

void BaseBox::Set_Useable_Count(int count, bool new_startcount /* = false */)
{
    m_useable_count = count;

    if (new_startcount) {
        m_start_useable_count = m_useable_count;

        // unlimited
        if (m_start_useable_count < -1) {
            m_start_useable_count = -1;
        }
    }
}

void BaseBox::Set_Invisible(BoxInvisibleType type)
{
    // already set
    if (m_box_invisible == type) {
        return;
    }

    // remember old type
    BoxInvisibleType type_old = m_box_invisible;
    // set new type
    m_box_invisible = type;

    // was invisible
    if (type_old == BOX_INVISIBLE_MASSIVE || type_old == BOX_INVISIBLE_SEMI_MASSIVE) {
        // was semi massive
        if (type_old == BOX_INVISIBLE_SEMI_MASSIVE) {
            m_massive_type = MASS_MASSIVE;
        }
    }
    // was ghost
    else if (type_old == BOX_GHOST) {
        Set_Color(255, 255, 255, 255);
        Set_Color_Combine(0, 0, 0, 0);
    }

    // got invisible
    if (type == BOX_INVISIBLE_MASSIVE || type == BOX_INVISIBLE_SEMI_MASSIVE) {
        // got semi massive
        if (type == BOX_INVISIBLE_SEMI_MASSIVE) {
            m_massive_type = MASS_PASSIVE;
        }
    }
    // got ghost
    else if (type == BOX_GHOST) {
        Set_Color(192, 192, 255, 128);
        Set_Color_Combine(0.2f, 0.2f, 0.55f, GL_ADD);
    }
}

void BaseBox::Activate_Collision(ObjectDirection col_direction, LevelPlayer* player)
{
    // if already active ignore event
    if (m_move_col_dir != DIR_UNDEFINED || m_activation_in_progress) {
        return;
    }

    // not useable
    if (m_useable_count == 0) {
        return;
    }

    // if invisible go visible
    if (m_box_invisible) {
        // get massive
        if (m_box_invisible == BOX_INVISIBLE_SEMI_MASSIVE) {
            m_massive_type = MASS_MASSIVE;
        }
    }

    Set_Bump_Direction(col_direction);
    Update_Valid_Update();

    const auto source_id = Get_Collision_Id();
    player = Check_Collision(Get_Opposite_Direction(m_move_col_dir), player);
    if (Get_Collision_Id() != source_id || !m_active || m_auto_destroy)
        return;

    if (player)
        Activate_For_Player(*player);
    else
        Activate();
}

void BaseBox::Set_Bump_Direction(ObjectDirection col_direction)
{
    // set scaling based on direction
    if (col_direction == DIR_UP) {
        Set_Scale_Directions(true, false, true, true);
    }
    else if (col_direction == DIR_DOWN) {
        Set_Scale_Directions(false, true, true, true);
    }
    else if (col_direction == DIR_LEFT) {
        Set_Scale_Directions(true, false, true, false);
    }
    else if (col_direction == DIR_RIGHT) {
        Set_Scale_Directions(true, false, false, true);
    }
    else {
        Set_Scale_Directions(true, true, true, true);
    }
    m_move_col_dir = col_direction;
}

void BaseBox::Update_Collision(void)
{
    // not moving
    if (m_move_col_dir == DIR_UNDEFINED) {
        return;
    }

    // invalid direction
    if (m_move_col_dir != DIR_UP && m_move_col_dir != DIR_DOWN && m_move_col_dir != DIR_RIGHT && m_move_col_dir != DIR_LEFT) {
        cerr << "Warning : wrong box collision direction " << m_move_col_dir << endl;
        m_move_col_dir = DIR_UNDEFINED;
        Update_Valid_Update();
        return;
    }

    // speed mod
    float mod = pFramerate->m_speed_factor * 0.05f;
    // counter
    m_move_counter += pFramerate->m_speed_factor * 0.2f;

    // move into the given direction
    if (!m_move_back) {
        // scale
        Add_Scale(mod);

        // Particles
        Generate_Activation_Particles();

        // check if reached final position
        if (m_move_counter > 1.0f) {
            m_move_back = true;
            m_move_counter = 0.0f;
        }
    }
    // Return to the resting size.
    else {
        // scale
        Add_Scale(-mod);

        // Check if the return animation has finished.
        if (m_move_counter > 1.0f) {
            Set_Bump_Direction(DIR_UNDEFINED);
            Update_Valid_Update();
            m_move_back = false;
            m_move_counter = 0.0f;

            // reset rect
            m_col_pos = m_image->m_col_pos;
            // reset scale
            Set_Scale(1);
            // Refresh bounds around the current position, which may have changed during the bump.
            Update_Position_Rect();
        }
    }
}

LevelPlayer* BaseBox::Check_Collision(ObjectDirection col_direction, LevelPlayer* player)
{
    auto* scene = m_sprite_manager;
    if (!scene)
        return nullptr;

    // Actorless hits historically belong to the primary player in this scene.
    auto* scene_player = scene->Get_Scene_Player();
    auto* credited_player = player ? player : dynamic_cast<LevelPlayer*>(scene_player);
    ObjectCollision credit;
    if (credited_player)
        credit.Set_Target(*credited_player, credited_player == scene_player ? -1 : scene->Get_Array_Num(credited_player));

    // additional direction based check position
    float check_x = 0.0f;
    float check_y = 0.0f;

    // set the collision size based on the collision direction
    if (col_direction == DIR_BOTTOM) {
        check_y -= 10.0f;
    }
    else if (col_direction == DIR_TOP) {
        check_y += 10.0f;
    }
    else if (col_direction == DIR_LEFT) {
        check_x += 5.0f;
    }
    else if (col_direction == DIR_RIGHT) {
        check_x -= 5.0f;
    }

    const std::unique_ptr<ObjectCollisionType> contacts(
        Collision_Check_Relative(check_x, check_y, m_col_rect.m_w - (check_x * 0.5f),
                                 m_col_rect.m_h - (check_y * 0.5f)));

    // Earlier hits can run scripts that remove or disable a later target or the credited player.
    const auto source_id = Get_Collision_Id();
    for (auto* contact : contacts->objects) {
        if (Get_Collision_Id() != source_id || !m_active || m_auto_destroy)
            break;
        if (contact->Resolve_Target(scene))
            Dispatch_Box_Collision(*contact->m_obj, Get_Opposite_Direction(contact->m_direction),
                                   &m_col_rect, credit.Resolve_Target(scene) ? credited_player : nullptr);
    }

    return player && credit.Resolve_Target(scene) ? player : nullptr;
}

void BaseBox::Activate(void)
{
    Run_Activation();
}

bool BaseBox::Run_Activation()
{
    if (m_activation_in_progress)
        return false;

    // A Ruby activation callback can activate other boxes, including this one.
    m_activation_in_progress = true;
    struct Reset_Activation_Flag {
        bool& active;
        ~Reset_Activation_Flag() { active = false; }
    } reset{m_activation_in_progress};

    if (m_useable_count > 0 || m_useable_count == -1) {
        Scripting::ActivateEvent evt;
        evt.Fire(*this);
    }

    // set useable count
    if (m_useable_count > 0) {
        Set_Useable_Count(m_useable_count - 1);
    }
    return true;
}

void BaseBox::Activate_For_Player(LevelPlayer&)
{
    Activate();
}

bool BaseBox::Is_Visible_To_Ghost() const
{
    return m_box_invisible == BOX_GHOST && m_sprite_manager && m_sprite_manager->Has_Ghost_Player();
}

void BaseBox::Update(void)
{
    // animate only a visible box or an activated invisible box
    if (m_box_invisible == BOX_VISIBLE || Is_Visible_To_Ghost() || m_useable_count != m_start_useable_count) {
        // Set_Image in Update_Animation overwrites col_pos
        GLPoint col_pos_temp = m_col_pos;

        Update_Animation();

        // save col_pos
        m_col_pos = col_pos_temp;
    }

    Update_Collision();
}

void BaseBox::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    // editor disabled
    if (!editor_level_enabled) {
        // visible box or activated invisible box
        if (m_box_invisible == BOX_VISIBLE || Is_Visible_To_Ghost() || m_useable_count != m_start_useable_count) {
            MovingSprite::Draw(request);
        }
    }
    // editor enabled
    else {
        // draw invisible box only in editor mode
        if (m_box_invisible) {
            Color color;

            // default invisible
            if (m_box_invisible == BOX_INVISIBLE_MASSIVE) {
                color = Color(static_cast<uint8_t>(240), 0, 30, 128);
            }
            // ghost
            else if (m_box_invisible == BOX_GHOST) {
                color = Color(static_cast<uint8_t>(20), 20, 150, 128);
            }
            // invisible semi massive
            else if (m_box_invisible == BOX_INVISIBLE_SEMI_MASSIVE) {
                color = Color(static_cast<uint8_t>(180), 0, 10, 128);
            }

            pVideo->Draw_Rect(m_start_pos_x - pActive_Camera->m_x, m_start_pos_y - pActive_Camera->m_y, m_rect.m_w, m_rect.m_h, m_pos_z, &color);
        }
        // visible box
        else {
            MovingSprite::Draw(request);
        }

        // draw item image
        if (m_item_image) {
            // auto position
            m_item_image->Blit(m_start_pos_x - ((m_item_image->m_w - m_rect.m_w) / 2) - pActive_Camera->m_x, m_start_pos_y - ((m_item_image->m_h - m_rect.m_h) / 2) - pActive_Camera->m_y, m_pos_z + 0.000003f);
        }
    }
}

void BaseBox::Generate_Activation_Particles(void)
{
    // no default/unimportant boxes
    if (m_type == TYPE_SPIN_BOX || m_type == TYPE_TEXT_BOX || box_type == TYPE_JEWEL) {
        return;
    }

    m_particle_counter_active += pFramerate->m_speed_factor;

    if (m_particle_counter_active > 0.0f) {
        auto anim = std::make_unique<ParticleEmitter>(m_sprite_manager);
        if (box_type == TYPE_BERRY_POISON) {
            anim->Set_Image(pVideo->Get_Surface("animation/particles/green_ghost_light.png"));
            anim->Set_Speed(1.0f, 0.1f);
            anim->Set_Time_to_Live(1.4f);
        }
        else {
            anim->Set_Image(pVideo->Get_Surface("animation/particles/light.png"));
            anim->Set_Speed(7.0f, 0.5f);
            anim->Set_Time_to_Live(0.2f);
        }
        anim->Set_Quota(static_cast<int>(m_particle_counter_active));
        anim->Set_Emitter_Rect(m_pos_x + 4.0f, m_pos_y + 8.0f, m_rect.m_w - 8.0f, 1.0f);
        if (box_type == TYPE_UNDEFINED) {
            anim->Set_Emitter_Time_to_Live(0.2f);
            anim->Set_Scale(0.2f, 0.05f);
        }
        else {
            anim->Set_Emitter_Time_to_Live(0.5f);
            anim->Set_Scale(0.3f, 0.1f);
        }
        anim->Set_Pos_Z(m_pos_z - m_pos_z_delta);
        anim->Set_Direction_Range(260, 20);

        Color color;
        Color color_rand;

        if (box_type == TYPE_UNDEFINED) {
            color = Color(static_cast<uint8_t>(128), 128, 128, 128);
            color_rand = Color(static_cast<uint8_t>(0), 0, 0, 128);
        }
        else if (box_type == TYPE_BERRY_GROWTH) {
            color = Color(static_cast<uint8_t>(180), 140, 120);
            color_rand = Color(static_cast<uint8_t>(70), 30, 30, 0);
        }
        else if (box_type == TYPE_FIREPLANT) {
            color = Color(static_cast<uint8_t>(220), 150, 70);
            color_rand = Color(static_cast<uint8_t>(30), 10, 10, 0);
        }
        else if (box_type == TYPE_BERRY_ICE) {
            color = Color(static_cast<uint8_t>(180), 180, 240);
            color_rand = Color(static_cast<uint8_t>(40), 40, 10, 0);
        }
        else if (box_type == TYPE_BERRY_GHOST) {
            color = Color(static_cast<uint8_t>(100), 100, 100);
            color_rand = Color(static_cast<uint8_t>(10), 10, 10, 0);
        }
        else if (box_type == TYPE_BERRY_LIFE) {
            color = Color(static_cast<uint8_t>(120), 200, 120);
            color_rand = Color(static_cast<uint8_t>(20), 50, 20, 0);
        }
        else if (box_type == TYPE_LEMON) {
            color = Color(static_cast<uint8_t>(180), 150, 100);
            color_rand = Color(static_cast<uint8_t>(70), 70, 0, 0);
        }
        else if (box_type == TYPE_BERRY_POISON) {
            color = Color(static_cast<uint8_t>(80), 100, 10);
            color_rand = Color(static_cast<uint8_t>(20), 90, 20, 0);
        }
        else {
            color = white;
            color_rand = Color(static_cast<uint8_t>(0), 0, 0, 0);
        }
        anim->Set_Color(color, color_rand);

        anim->Set_Blending(BLEND_ADD);
        anim->Emit();
        if (m_sprite_manager)
            m_sprite_manager->Add_Animation(std::move(anim));

        m_particle_counter_active -= static_cast<int>(m_particle_counter_active);
    }
}

bool BaseBox::Is_Update_Valid()
{
    // if not activateable and not animating
    if (!m_useable_count && m_move_col_dir == DIR_UNDEFINED) {
        return false;
    }

    // if not active
    if (!m_active) {
        return false;
    }

    return true;
}

bool BaseBox::Is_Draw_Valid(void)
{
    // if editor not enabled
    if (!editor_enabled) {
        // if not active or no image is set
        if (!m_active || !m_image) {
            return false;
        }

        if (m_box_invisible == BOX_GHOST && !Is_Visible_To_Ghost())
            return false;
    }
    // editor enabled
    else {
        // if destroyed
        if (m_auto_destroy) {
            return false;
        }

        // no image
        if (!m_start_image && !m_box_invisible) {
            return false;
        }
    }

    // not visible on the screen
    if (!Is_Visible_On_Screen()) {
        return false;
    }

    return true;
}

CollisionValidType BaseBox::Validate_Collision(Sprite* obj)
{
    switch (obj->m_type) {
    case TYPE_BERRY_LIFE:
    case TYPE_BERRY_GROWTH:
    case TYPE_BERRY_POISON:
    case TYPE_BERRY_ICE:
    case TYPE_BERRY_GHOST:
    case TYPE_FALLING_JEWEL: {
        return COL_VTYPE_BLOCKING;
    }
    default: {
        break;
    }
    }

    if (obj->m_massive_type == MASS_MASSIVE) {
        return COL_VTYPE_BLOCKING;
    }
    else if (obj->m_massive_type == MASS_HALFMASSIVE) {
        // if moving downwards and the object is on bottom
        if (m_vely >= 0.0f && Is_On_Top(obj)) {
            return COL_VTYPE_BLOCKING;
        }
    }

    return COL_VTYPE_NOT_VALID;
}

void BaseBox::Handle_Collision_Player(ObjectCollision* collision)
{
    // Activate when the player jumps against the underside. Flight is handled by the player.
    auto* player = dynamic_cast<LevelPlayer*>(collision->m_obj);
    if (player && collision->m_direction == DIR_BOTTOM && player->m_state != STA_FLY) {
        if (m_useable_count != 0) {
            Activate_Collision(Get_Opposite_Direction(collision->m_direction), player);
        }
        else {
            if (Is_Visible_On_Screen()) {
                pAudio->Play_Sound("wall_hit.wav", RID_ALEX_WALL_HIT);
            }
        }
    }
}

void BaseBox::Handle_Collision_Enemy(ObjectCollision* collision)
{
    auto* enemy = dynamic_cast<Enemy*>(collision->m_obj);
    if (!enemy)
        return;

    // if army
    if (auto* army = dynamic_cast<Army*>(enemy)) {

        // if not shell
        if (army->m_army_state != ARMY_SHELL_RUN && army->m_army_state != ARMY_SHELL_STAND) {
            return;
        }
    }
    // if army boss
    else if (auto* armyboss = dynamic_cast<ArmyBoss*>(enemy)) {

        // if not shell
        if (armyboss->m_boss_state != ARMYBOSS_SHELL_RUN && armyboss->m_boss_state != ARMYBOSS_SHELL_STAND) {
            return;
        }
    }
    // not a valid enemy
    else {
        return;
    }

    if (collision->m_direction == DIR_RIGHT || collision->m_direction == DIR_LEFT || collision->m_direction == DIR_BOTTOM) {
        if (m_useable_count != 0 && m_type != TYPE_TEXT_BOX) {
            Activate_Collision(Get_Opposite_Direction(collision->m_direction));
        }
        else {
            if (Is_Visible_On_Screen()) {
                pAudio->Play_Sound("wall_hit.wav");
            }
        }
    }
}

void BaseBox::Editor_Activate(void)
{
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    if (m_type != TYPE_TEXT_BOX) {
        // useable count
        CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_basebox_useable_count"));
        pLevel_Editor->Add_Config_Widget(UTF8_("Useable Count"), UTF8_("Useable Count"), editbox);

        editbox->setText(int_to_string(m_start_useable_count));
        editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&BaseBox::Editor_Useable_Count_Text_Changed, this));
    }

    // Invisible
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_basebox_invisible"));

    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Disabled")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Massive")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Ghost")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Semi Massive")));

    if (m_box_invisible == BOX_INVISIBLE_MASSIVE) {
        combobox->setText(UTF8_("Massive"));
    }
    else if (m_box_invisible == BOX_GHOST) {
        combobox->setText(UTF8_("Ghost"));
    }
    else if (m_box_invisible == BOX_INVISIBLE_SEMI_MASSIVE) {
        combobox->setText(UTF8_("Semi Massive"));
    }
    else {
        combobox->setText(UTF8_("Disabled"));
    }

    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&BaseBox::Editor_Invisible_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Invisible"), UTF8_("Massive is invisible until activated.\nGhost is only visible and activateable if in ghost mode.\nSemi Massive is like Massive but only touchable in the activation direction."), combobox);

    if (m_type == TYPE_SPIN_BOX) {
        // init
        Editor_Init();
    }
}

bool BaseBox::Editor_Useable_Count_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    Set_Useable_Count(string_to_int(str_text), true);

    return true;
}

bool BaseBox::Editor_Invisible_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    if (item->getText().compare(UTF8_("Massive")) == 0) {
        Set_Invisible(BOX_INVISIBLE_MASSIVE);
    }
    else if (item->getText().compare(UTF8_("Ghost")) == 0) {
        Set_Invisible(BOX_GHOST);
    }
    else if (item->getText().compare(UTF8_("Semi Massive")) == 0) {
        Set_Invisible(BOX_INVISIBLE_SEMI_MASSIVE);
    }
    else {
        Set_Invisible(BOX_VISIBLE);
    }

    return true;
}

std::string BaseBox::Create_Name(void) const
{
    std::string name = m_name; // dup

    if (m_box_invisible == BOX_INVISIBLE_MASSIVE) {
        name += " " + std::string(_("(Invisible)"));
    }
    else if (m_box_invisible == BOX_GHOST) {
        name += " " + std::string(_("(Ghost block)"));
    }
    else if (m_box_invisible == BOX_INVISIBLE_SEMI_MASSIVE) {
        name += " " + std::string(_("(Invisible Semi Massive)"));
    }

    return name;
}

void BaseBox::Set_Massive_Type(MassiveType type)
{
    // Ignore to prevent "m" toggling in level editor
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
