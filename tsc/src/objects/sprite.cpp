/***************************************************************************
 * sprite.cpp  -  basic sprite class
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
#include "../objects/sprite.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <typeinfo>
#include "../objects/movingsprite.hpp"
#include "../core/game_core.hpp"
#include "../core/framerate.hpp"
#include "../level/level_player.hpp"
#include "../gui/hud.hpp"
#include "../input/mouse.hpp"
#include "../video/gl_surface.hpp"
#include "../video/renderer.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/editor/editor.hpp"
#include "../core/i18n.hpp"
#include "../scripting/events/touch_event.hpp"
#include "../level/level_settings.hpp"
#include "../level/level_editor.hpp"
#include "../enemies/enemy.hpp"
#include "../overworld/world_editor.hpp"
#include "../core/file_parser.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/global_basic.hpp"
#include "../user/savegame/save.hpp"
#include "../user/savegame/save_level.hpp"

using namespace std;

namespace TSC {

namespace {

std::uint64_t Next_Collision_Id()
{
    static std::atomic<std::uint64_t> next_id{1};
    return next_id.fetch_add(1, std::memory_order_relaxed);
}

std::string Artwork_Path_Text(const fs::path& path)
{
    if (path.is_absolute()) {
        const auto pixmaps = pResource_Manager->Get_Game_Pixmaps_Directory().lexically_normal();
        const auto relative = path.lexically_normal().lexically_relative(pixmaps);
        // Keep bundled artwork portable and retain the actual path of external files.
        if (!relative.empty() && !relative.is_absolute() && *relative.begin() != "..")
            return path_to_utf8(relative.generic_path());
    }
    return path_to_utf8(path.generic_path());
}

} // namespace

/* *** *** *** *** *** *** *** *** CollidingSprite *** *** *** *** *** *** *** *** *** */

CollidingSprite::CollidingSprite(SpriteManager* sprite_manager)
    : m_sprite_manager(sprite_manager), m_collision_id(Next_Collision_Id())
{
}

CollidingSprite::~CollidingSprite(void)
{
    Clear_Collisions();
}

void CollidingSprite::Set_Sprite_Manager(SpriteManager* sprite_manager)
{
    if (m_sprite_manager != sprite_manager)
        Invalidate_Collisions();
    m_sprite_manager = sprite_manager;
}

void CollidingSprite::Invalidate_Collisions()
{
    Clear_Collisions();
    m_collision_id = Next_Collision_Id();
}

void CollidingSprite::Handle_Collisions(void)
{
    // get collision list
    ObjectCollisionList col_list;
    m_collisions.swap(col_list);

    if (col_list.empty())
        return;

    const auto* source = dynamic_cast<const Sprite*>(this);
    auto* scene = m_sprite_manager;
    const auto source_id = Get_Collision_Id();
    for (auto* collision : col_list) {
        // A handler can change the moving object's active state or scene.
        if (Get_Collision_Id() != source_id || (source && (!source->m_active || source->m_auto_destroy)))
            break;
        if (collision->Resolve_Target(scene))
            Handle_Collision(collision);
    }

    // clear
    for (ObjectCollisionList::iterator itr = col_list.begin(); itr != col_list.end(); ++itr) {
        delete *itr;
    }

    col_list.clear();
}

ObjectCollision* CollidingSprite::Create_Collision_Object(const Sprite* base, Sprite* col, CollisionValidType valid_type) const
{
    // if invalid
    if (!base || valid_type == COL_VTYPE_NOT_VALID) {
        return NULL;
    }

    // create
    ObjectCollision* collision = new ObjectCollision();

    // if col object is available
    if (col) {
        // The scene player has no object-array slot, but additional players do.
        const bool scene_player = col->m_sprite_array == ARRAY_PLAYER && m_sprite_manager &&
            m_sprite_manager->Get_Scene_Player() == col;
        collision->Set_Target(*col, m_sprite_manager && !scene_player ? m_sprite_manager->Get_Array_Num(col) : -1);
        // direction
        collision->Set_Direction(base, col);
    }

    // valid type
    collision->m_valid_type = valid_type;

    return collision;
}

bool CollidingSprite::Add_Collision(ObjectCollision* collision, bool add_if_new /* = false */)
{
    // invalid collision data
    if (!collision) {
        return false;
    }

    // check if collision data is new
    if (add_if_new) {
        // already in list
        if (Is_Collision_Included(collision->m_target_id)) {
            delete collision;
            return false;
        }
    }

    m_collisions.push_back(collision);

    return true;
}

void CollidingSprite::Add_Collisions(ObjectCollisionType* col_list, bool add_if_new /* = false */)
{
    // insert all objects
    for (ObjectCollisionList::iterator itr = col_list->objects.begin(); itr != col_list->objects.end(); ++itr) {
        ObjectCollision* col = (*itr);

        Add_Collision(col, add_if_new);
    }

    col_list->objects.clear();
}

void CollidingSprite::Delete_Collision(ObjectCollision* collision)
{
    if (!collision) {
        return;
    }

    // get iterator
    ObjectCollisionList::iterator itr = std::find(m_collisions.begin(), m_collisions.end(), collision);

    // not available
    if (itr == m_collisions.end()) {
        return;
    }

    // erase from list
    m_collisions.erase(itr);
    // delete
    delete collision;
}

void CollidingSprite::Delete_Last_Collision(void)
{
    if (m_collisions.empty()) {
        return;
    }

    ObjectCollisionList::iterator end_itr = m_collisions.end() - 1;

    delete *end_itr;
    m_collisions.erase(end_itr);
}

int CollidingSprite::Is_Collision_In_Direction(const ObjectDirection dir) const
{
    int pos = 0;

    for (ObjectCollisionList::const_iterator itr = m_collisions.begin(); itr != m_collisions.end(); ++itr) {
        ObjectCollision* col = (*itr);

        if (col->m_direction == dir) {
            return pos;
        }

        pos++;
    }

    return -1;
}

ObjectCollision* CollidingSprite::Get_Last_Collision(bool only_blocking /* = false */) const
{
    // no collisions available
    if (m_collisions.empty()) {
        return NULL;
    }

    if (only_blocking) {
        for (ObjectCollisionList::const_reverse_iterator itr = m_collisions.rbegin(); itr != m_collisions.rend(); ++itr) {
            // get object pointer
            ObjectCollision* col = (*itr);

            if (!col->Resolve_Target(m_sprite_manager))
                continue;
            Sprite* col_obj = col->m_obj;

            // ignore passive
            if (col_obj->m_massive_type == MASS_PASSIVE) {
                continue;
            }
            // if active check if not climbable
            if (col->m_array == ARRAY_ACTIVE) {
                // not a valid object
                if (col_obj->m_massive_type == MASS_CLIMBABLE) {
                    continue;
                }
            }

            // is blocking
            return col;
        }

        // not found
        return NULL;
    }

    return *(m_collisions.end() - 1);
}

bool CollidingSprite::Is_Collision_Included(std::uint64_t id) const
{
    return std::any_of(m_collisions.begin(), m_collisions.end(), [id](const ObjectCollision* collision) {
        return collision->m_target_id == id;
    });
}

void CollidingSprite::Clear_Collisions(void)
{
    for (ObjectCollisionList::iterator itr = m_collisions.begin(); itr != m_collisions.end(); ++itr) {
        delete *itr;
    }

    m_collisions.clear();
}

void CollidingSprite::Handle_Collision(ObjectCollision* collision)
{
    // Only scenes with an interpreter can dispatch touch events. Suppress
    // events while the level editor is active.
    auto* scene = m_sprite_manager;
    auto* interpreter = scene ? scene->Get_Script_Interpreter() : nullptr;
    if (!collision->m_touch_notified && interpreter && pLevel_Editor && !pLevel_Editor->m_enabled) {
        // Only concrete sprites can be passed as Ruby touch arguments.
        if (auto* sprite = dynamic_cast<Sprite*>(this)) {
            // Each callback can deactivate either participant or move it to another scene.
            const auto source_id = Get_Collision_Id();
            const auto still_colliding = [&] {
                return sprite->m_active && !sprite->m_auto_destroy && Get_Collision_Id() == source_id &&
                    scene->Get_Script_Interpreter() == interpreter && collision->Resolve_Target(scene);
            };

            collision->m_touch_notified = true;
            // Fire the event for both objects, eases registering
            Scripting::TouchEvent evt1(collision->m_obj);
            evt1.Fire(interpreter, sprite);
            if (!still_colliding())
                return;

            Scripting::TouchEvent evt2(sprite);
            evt2.Fire(interpreter, collision->m_obj);
            if (!still_colliding())
                return;
        }
    }

    // player
    if (collision->m_array == ARRAY_PLAYER) {
        Handle_Collision_Player(collision);
    }
    // enemy
    else if (collision->m_array == ARRAY_ENEMY) {
        Handle_Collision_Enemy(collision);
    }
    // massive
    else if (collision->m_array == ARRAY_MASSIVE || collision->m_array == ARRAY_ACTIVE) {
        Handle_Collision_Massive(collision);
    }
    // passive
    else if (collision->m_array == ARRAY_PASSIVE) {
        Handle_Collision_Passive(collision);
    }
    // Lava
    else if (collision->m_array == ARRAY_LAVA) {
        Handle_Collision_Lava(collision);
    }
}

/* *** *** *** *** *** *** *** Sprite *** *** *** *** *** *** *** *** *** *** */

const float Sprite::m_pos_z_passive_start = 0.01f;
const float Sprite::m_pos_z_massive_start = 0.08f;
const float Sprite::m_pos_z_front_passive_start = 0.1f;
const float Sprite::m_pos_z_halfmassive_start = 0.04f;
const float Sprite::m_pos_z_player = 0.0999f;
const float Sprite::m_pos_z_delta = 0.000001f;

Sprite::Sprite(SpriteManager* sprite_manager, const std::string type_name /* = "sprite" */)
    : CollidingSprite(sprite_manager), m_type_name(type_name)
{
    Sprite::Init();
}

Sprite::Sprite(XmlAttributes& attributes, SpriteManager* sprite_manager, const std::string type_name /* = "sprite" */)
    : CollidingSprite(sprite_manager), m_type_name(type_name)
{
    Sprite::Init();

    // position
    Set_Pos(string_to_float(attributes["posx"]), string_to_float(attributes["posy"]), true);
    const auto artwork = utf8_to_path(attributes["image"]);
    if (!Set_Artwork(artwork)) {
        std::cerr << "Warning: Sprite artwork does not load: " << artwork << std::endl;
        Set_Artwork("game/image_not_found.png");
    }
    // Massivity.
    // FIXME: Should be separate "massivity" attribute or so.
    Set_Massive_Type(Get_Massive_Type_Id(attributes["type"]));
    m_start_massive_type = m_massive_type;
    const float conveyor_speed = attributes.fetch<float>("conveyor_speed", 0.0f);
    if (std::isfinite(conveyor_speed))
        m_conveyor_speed = std::clamp(conveyor_speed, -12.0f, 12.0f);
    Set_Tile_Rotation(attributes.fetch<int>("tile_rotation", 0));
    m_editor_group = std::max(0, attributes.fetch<int>("editor_group", 0));
}

Sprite::~Sprite(void)
{
    Release_Riders();

    if (m_player_scene)
        m_player_scene->Set_Scene_Player(nullptr);

    if (m_delete_image && m_image) {
        delete m_image;
        m_image = NULL;
    }
}

void Sprite::Release_Riders()
{
    while (!m_ground_riders.empty())
        m_ground_riders.back()->Reset_On_Ground();
}

void Sprite::Set_Sprite_Manager(SpriteManager* sprite_manager)
{
    if (m_sprite_manager != sprite_manager)
        Release_Riders();
    CollidingSprite::Set_Sprite_Manager(sprite_manager);
}

void Sprite::Init(void)
{
    // undefined
    m_type = TYPE_UNDEFINED;
    m_sprite_array = ARRAY_UNDEFINED;

    // animation data
    m_curr_img = -1;
    m_anim_enabled = false;
    m_anim_img_start = 0;
    m_anim_img_end = 0;
    m_anim_time_default = 1000;
    m_anim_counter = 0;
    m_anim_last_update = pFramerate->m_update_serial - 1;
    m_anim_mod = 1.0f;

    // collision data
    m_col_pos.m_x = 0.0f;
    m_col_pos.m_y = 0.0f;
    m_col_rect.m_x = 0.0f;
    m_col_rect.m_y = 0.0f;
    m_col_rect.m_w = 0.0f;
    m_col_rect.m_h = 0.0f;
    // image data
    m_rect.m_x = 0.0f;
    m_rect.m_y = 0.0f;
    m_rect.m_w = 0.0f;
    m_rect.m_h = 0.0f;
    m_start_rect.clear();

    m_start_pos_x = 0.0f;
    m_start_pos_y = 0.0f;

    m_start_image = NULL;
    m_image = NULL;
    m_auto_destroy = false;
    m_delete_image = false;
    m_shadow_pos = 0.0f;
    m_shadow_color = black;
    m_no_camera = false;

    m_color = static_cast<uint8_t>(255);

    m_combine_type = 0;
    m_combine_color[0] = 0.0f;
    m_combine_color[1] = 0.0f;
    m_combine_color[2] = 0.0f;

    m_pos_x = 0.0f;
    m_pos_y = 0.0f;
    m_pos_z = 0.0f;
    m_editor_pos_z = 0.0f;

    m_massive_type = MASS_PASSIVE;
    m_active = true;
    m_spawned = false;
    m_suppress_save = false;
    m_camera_range = 1000;
    m_can_be_ground = false;
    m_disallow_managed_delete = false;

    // rotation
    m_rotation_affects_rect = false;
    m_start_vertical_axis = {};
    m_start_horizontal_axis = {};
    m_start_rotation = 0.0f;
    m_vertical_axis = {};
    m_horizontal_axis = {};
    m_rotation = 0.0f;
    // scale
    m_scale_affects_rect = false;
    m_scale_up = false;
    m_scale_down = true;
    m_scale_left = false;
    m_scale_right = true;
    m_start_scale_x = 1.0f;
    m_start_scale_y = 1.0f;
    m_scale_x = 1.0f;
    m_scale_y = 1.0f;

    m_valid_draw = true;
    m_valid_update = true;

    m_uid = -1;
}

Sprite* Sprite::Copy() const
{
    Sprite* copy = Create_Copy();
    if (copy) {
        copy->m_uid = -1;
        copy->Set_Active(m_active);
        copy->m_blowable = m_blowable;
        if (const auto* enemy = dynamic_cast<const Enemy*>(this)) {
            if (auto* enemy_copy = dynamic_cast<Enemy*>(copy))
                enemy->Copy_Ghost_Settings_To(*enemy_copy);
        }
    }
    return copy;
}

Sprite* Sprite::Create_Copy() const
{
    Sprite* basic_sprite = new Sprite(m_sprite_manager);
 
    // current image
    basic_sprite->m_image_filename = m_image_filename;
    basic_sprite->Set_Image(m_start_image, true);

    // animation details
    basic_sprite->m_curr_img = m_curr_img;
    basic_sprite->m_anim_enabled = m_anim_enabled;
    basic_sprite->m_anim_img_start = m_anim_img_start;
    basic_sprite->m_anim_img_end = m_anim_img_end;
    basic_sprite->m_anim_time_default = m_anim_time_default;
    basic_sprite->m_anim_counter = m_anim_counter;
    basic_sprite->m_anim_last_update = m_anim_last_update;
    basic_sprite->m_anim_mod = m_anim_mod;
    basic_sprite->m_images = m_images;
    basic_sprite->m_named_ranges = m_named_ranges;

    // basic settings
    basic_sprite->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    basic_sprite->m_type = m_type;
    basic_sprite->m_sprite_array = m_sprite_array;
    basic_sprite->Set_Massive_Type(m_massive_type);
    basic_sprite->m_start_massive_type = m_massive_type;
    basic_sprite->m_can_be_ground = m_can_be_ground;
    basic_sprite->Set_Rotation_Affects_Rect(m_rotation_affects_rect);
    basic_sprite->Set_Scale_Affects_Rect(m_scale_affects_rect);
    basic_sprite->Set_Scale_Directions(m_scale_up, m_scale_down, m_scale_left, m_scale_right);
    basic_sprite->Set_Ignore_Camera(m_no_camera);
    basic_sprite->Set_Shadow_Pos(m_shadow_pos);
    basic_sprite->Set_Shadow_Color(m_shadow_color);
    basic_sprite->Set_Spawned(m_spawned);
    basic_sprite->Set_Suppress_Save(m_suppress_save);

    basic_sprite->m_conveyor_speed = m_conveyor_speed;
    basic_sprite->Set_Tile_Rotation(m_tile_rotation);

    return basic_sprite;
}
/**
 * This method saves the object into XML for saving it inside a level
 * XML file. Subclasses should override this *and* call the base class
 * method.  The subclasses should then add attributes to the node the
 * baseclass method returned and return that node themselves again.
 *
 * \param p_element libxml2’s node we are in currently.
 *
 * \return Exactly `p_element`.
 *
*/
xmlpp::Element* Sprite::Save_To_XML_Node(xmlpp::Element* p_element)
{
#ifdef USE_LIBXMLPP3
    xmlpp::Element* p_node = p_element->add_child_element(m_type_name);
#else
    xmlpp::Element* p_node = p_element->add_child(m_type_name);
#endif

    // position
    Add_Property(p_node, "posx", static_cast<int>(m_start_pos_x));
    Add_Property(p_node, "posy", static_cast<int>(m_start_pos_y));
    // UID
    Add_Property(p_node, "uid", m_uid);
    if (m_editor_group > 0)
        Add_Property(p_node, "editor_group", m_editor_group);

    // image
    const auto img_filename = Get_Artwork_Path();
    if (img_filename.empty())
        cerr << "Warnung: Sprite::Save_To_XML_Node() no image from type '" << m_type << "'" << endl;

    Add_Property(p_node, "image", Artwork_Path_Text(img_filename));

    if (m_conveyor_speed != 0.0f)
        Add_Property(p_node, "conveyor_speed", m_conveyor_speed);

    // Only placed tile artwork has an authored rotation. Actor orientation is runtime state.
    if (m_tile_rotation != 0 && Is_Basic_Sprite()) {
        Add_Property(p_node, "tile_rotation", m_tile_rotation);
    }

    // type (only if Get_XML_Type_Name() returns something meaningful)
    // type is massive type in real. Should probably have an own XML attribute.
    std::string type = Get_XML_Type_Name();
    if (type.empty())
        Add_Property(p_node, "type", Get_Massive_Type_Name(m_massive_type));
    else
        Add_Property(p_node, "type", type);

    return p_node;
}

void Sprite::Load_From_Savegame(SaveLevelObject* save)
{
    const bool basic = Is_Basic_Sprite();
    if (!basic && !Saves_Position_And_Active_State())
        return;

    if (basic) {
        const auto collision_mode = save->Get_Value("sprite_massivity");
        if (!collision_mode.empty()) {
            const auto massivity = Get_Massive_Type_Id(collision_mode);
            if (Get_Massive_Type_Name(massivity) == collision_mode && massivity != m_massive_type)
                Set_Massive_Type(massivity);
        }

        const auto image_path = save->Get_Value("sprite_image");
        if (!image_path.empty()) {
            if (auto* image = pVideo->Get_Surface(utf8_to_path(image_path), false))
                Set_Image(image);
        }
    }
    Restore_Saved_Position(*save);
    if (save->exists("active"))
        Set_Active(save->Get_Value("active") != "0");
}

void Sprite::Restore_Saved_Position(SaveLevelObject& save)
{
    const auto x = save.Read_Float("new_posx");
    const auto y = save.Read_Float("new_posy");
    if (x || y)
        Set_Runtime_Pos(x.value_or(m_pos_x), y.value_or(m_pos_y));
}

bool Sprite::Save_Changed_Position(xmlpp::Element* node) const
{
    if (m_pos_x == m_start_pos_x && m_pos_y == m_start_pos_y)
        return false;

    SaveLevelObject::Write_Float(node, "new_posx", m_pos_x);
    SaveLevelObject::Write_Float(node, "new_posy", m_pos_y);
    return true;
}

/**
 * This method saves the sprite to the given savegame XML node.
 * It is intended to be called only inside the savegame mechanism.
 * Subclasses can add their own attributes and return true when
 * the record should be kept. Plain sprites only keep runtime changes.
 *
 * "posx" and "posy" attributes for the initial position (m_start_pos*
 * attributes) are also saved.
 */
bool Sprite::Save_To_Savegame_XML_Node(xmlpp::Element* p_element) const
{
    const bool basic = Is_Basic_Sprite();
    Add_Property(p_element, "type", basic && m_type == TYPE_UNDEFINED ? TYPE_SPRITE : m_type);
    Add_Property(p_element, "posx", int_to_string(static_cast<int>(m_start_pos_x)));
    Add_Property(p_element, "posy", int_to_string(static_cast<int>(m_start_pos_y)));
    if (!basic && !Saves_Position_And_Active_State())
        return false;

    const bool moved = Save_Changed_Position(p_element);
    if (!m_active)
        Add_Property(p_element, "active", 0);
    if (!basic)
        return moved || !m_active;

    const bool replaced_image = !m_anim_enabled && m_image && m_image != m_start_image && !m_image->m_path.empty();
    if (replaced_image)
        Add_Property(p_element, "sprite_image", Artwork_Path_Text(m_image->m_path));
    // Spawned sprite definitions already contain their current collision mode.
    const bool changed_collision = !m_spawned && m_massive_type != m_start_massive_type;
    if (changed_collision)
        Add_Property(p_element, "sprite_massivity", Get_Massive_Type_Name(m_massive_type));
    return moved || !m_active || replaced_image || changed_collision;
}

/**
 * This method specifies the image that is used for
 * drawing the sprite by default (you can override this
 * by overriding the Draw() method).
 *
 * \param new_image The image to switch to now.
 * \param new_start_image
 *   The default start_image will be set to the given image,
 *   i.e. not only the active image is changed, but the image
 *   to return to after changes. This is also the image shown
 *   in the editor.
 * \param del_img The given image will be deleted.
 */
void Sprite::Set_Image(GLSurface* new_image, bool new_start_image /* = false */, bool del_img /* = false */)
{
    if (m_delete_image) {
        if (m_image) {
            // if same image reset start_image
            if (m_start_image == m_image) {
                m_start_image = NULL;
            }

            delete m_image;
            m_image = NULL;
        }

        m_delete_image = false;
    }

    m_image = new_image;

    if (m_image) {
        // collision data
        m_col_pos = m_image->m_col_pos;
        // scale affects the rect
        if (m_scale_affects_rect) {
            m_col_rect.m_w = m_image->m_col_w * m_scale_x;
            m_col_rect.m_h = m_image->m_col_h * m_scale_y;
            // image data
            m_rect.m_w = m_image->m_w * m_scale_x;
            m_rect.m_h = m_image->m_h * m_scale_y;
        }
        // scale does not affect the rect
        else {
            m_col_rect.m_w = m_image->m_col_w;
            m_col_rect.m_h = m_image->m_col_h;
            // image data
            m_rect.m_w = m_image->m_w;
            m_rect.m_h = m_image->m_h;
        }
        // rotation affects the rect
        if (m_rotation_affects_rect) {
            Update_Rect_Rotation();
        }

        m_delete_image = del_img;

        // if no name is set use the first image name
        if (m_name.empty()) {
            m_name = m_image->m_name;
        }
        // if no editor tags are set use the first image editor tags
        if (m_editor_tags.empty()) {
            m_editor_tags = m_image->m_editor_tags;
        }
    }
    else {
        // clear image data
        m_col_pos.m_x = 0.0f;
        m_col_pos.m_y = 0.0f;
        m_col_rect.m_w = 0.0f;
        m_col_rect.m_h = 0.0f;
        m_rect.m_w = 0.0f;
        m_rect.m_h = 0.0f;
    }

    if (!m_start_image || new_start_image) {
        m_start_image = new_image;

        if (m_start_image) {
            m_start_rect.m_w = m_start_image->m_w;
            m_start_rect.m_h = m_start_image->m_h;

            // always set the image name for basic sprites
            if (Is_Basic_Sprite()) {
                m_name = m_start_image->m_name;
            }
        }
        else {
            m_start_rect.m_w = 0.0f;
            m_start_rect.m_h = 0.0f;
        }
    }

    // because col_pos could have changed
    Update_Position_Rect();
}

void Sprite::Set_Sprite_Type(SpriteType type)
{
    m_type = type;
}

/**
 * Returns the string to use for the XML `type` property of
 * the sprite. Override in subclasses and do not call
 * the parent method. Returning an empty string causes
 * no `type` property to be written.
 */
std::string Sprite::Get_XML_Type_Name()
{
    if (m_sprite_array == ARRAY_UNDEFINED) {
        return "undefined";
    }
    else if (m_sprite_array == ARRAY_HUD) {
        return "hud";
    }
    else if (m_sprite_array == ARRAY_ANIM) {
        return "animation";
    }
    else {
        cerr << "Warning : Sprite unknown array " << m_sprite_array << endl;
    }

    return "";
}

void Sprite::Set_Ignore_Camera(bool enable /* = false */)
{
    // already set
    if (m_no_camera == enable) {
        return;
    }

    m_no_camera = enable;

    Update_Valid_Draw();
}

void Sprite::Set_Pos(float x, float y, bool new_startpos /* = false */)
{
    if (new_startpos || (Is_Float_Equal(m_start_pos_x, 0.0f) && Is_Float_Equal(m_start_pos_y, 0.0f))) {
        m_start_pos_x = x;
        m_start_pos_y = y;
    }

    Set_Runtime_Pos(x, y);
}

void Sprite::Set_Runtime_Pos(float x, float y)
{
    const bool relocated = m_pos_x != x || m_pos_y != y;
    m_pos_x = x;
    m_pos_y = y;
    Update_Position_Rect();

    if (!relocated)
        return;

    // A direct relocation bypasses movement collision checks.
    if (auto* moving = dynamic_cast<MovingSprite*>(this); moving && moving->Has_Ground_Contact())
        moving->Check_on_Ground();

    // Rechecking a rider may remove it from this list or assign it to another sprite.
    const auto riders = m_ground_riders;
    for (auto* rider : riders)
        rider->Check_on_Ground();
}

void Sprite::Set_Pos_X(float x, bool new_startpos /* = false */)
{
    if (new_startpos) {
        m_start_pos_x = x;
    }

    Set_Runtime_Pos(x, m_pos_y);
}

void Sprite::Set_Pos_Y(float y, bool new_startpos /* = false */)
{
    if (new_startpos) {
        m_start_pos_y = y;
    }

    Set_Runtime_Pos(m_pos_x, y);
}

void Sprite::Set_Active(bool enabled)
{
    // already set
    if (m_active == enabled) {
        return;
    }

    if (!enabled)
        Release_Riders();
    Invalidate_Collisions();
    m_active = enabled;

    Update_Valid_Draw();
    Update_Valid_Update();
}

/** Set a Color Combination ( GL_ADD, GL_MODULATE or GL_REPLACE ).
 * Addition ( adds white to color )
 * 1.0 is the maximum and the given color will be white
 * 0.0 is the minimum and the color will have the default color
 * Modulation ( adds black to color )
 * 1.0 is the maximum and the color will have the default color
 * 0.0 is the minimum and the given color will be black
 * Replace ( replaces color value )
 * 1.0 is the maximum and the given color has maximum value
 * 0.0 is the minimum and the given color has minimum value
 */
void Sprite::Set_Color_Combine(const float red, const float green, const float blue, const GLint com_type)
{
    m_combine_type = com_type;
    m_combine_color[0] = Clamp(red, 0.000001f, 1.0f);
    m_combine_color[1] = Clamp(green, 0.000001f, 1.0f);
    m_combine_color[2] = Clamp(blue, 0.000001f, 1.0f);
}

void Sprite::Update_Rect_Rotation_Z(void)
{
    // rotate 270°
    if (m_rotation >= 270.0f) {
        // rotate collision position
        float orig_x = m_col_pos.m_x;
        m_col_pos.m_x = m_col_pos.m_y;
        m_col_pos.m_y = orig_x;

        // switch width and height
        float orig_w = m_rect.m_w;
        m_rect.m_w = m_rect.m_h;
        m_rect.m_h = orig_w;
        // switch collision width and height
        float orig_col_w = m_col_rect.m_w;
        m_col_rect.m_w = m_col_rect.m_h;
        m_col_rect.m_h = orig_col_w;
    }
    // mirror
    else if (m_rotation >= 180.0f) {
        m_col_pos.m_x = m_rect.m_w - (m_col_rect.m_w + m_col_pos.m_x);
        m_col_pos.m_y = m_rect.m_h - (m_col_rect.m_h + m_col_pos.m_y);
    }
    // rotate 90°
    else if (m_rotation >= 0.00001f) {
        // rotate collision position
        float orig_x = m_col_pos.m_x;
        m_col_pos.m_x = m_rect.m_h - (m_col_rect.m_h + m_col_pos.m_y);
        m_col_pos.m_y = orig_x;

        // switch width and height
        float orig_w = m_rect.m_w;
        m_rect.m_w = m_rect.m_h;
        m_rect.m_h = orig_w;
        // switch collision width and height
        float orig_col_w = m_col_rect.m_w;
        m_col_rect.m_w = m_col_rect.m_h;
        m_col_rect.m_h = orig_col_w;
    }
}

Sprite::AxisRotation Sprite::AxisRotation::From_Degrees(float degrees)
{
    const float angle = std::fmod(degrees, 360.0f);
    if (angle == 180.0f)
        return {true, 0.0f};
    return {false, angle};
}

void Sprite::Set_Rotation_X(float rot, bool new_start_rot /* = false */)
{
    m_vertical_axis = AxisRotation::From_Degrees(rot);

    if (new_start_rot) {
        m_start_vertical_axis = m_vertical_axis;
    }

    if (m_rotation_affects_rect) {
        Update_Rect_Rotation_X();
    }
}

void Sprite::Set_Rotation_Y(float rot, bool new_start_rot /* = false */)
{
    m_horizontal_axis = AxisRotation::From_Degrees(rot);

    if (new_start_rot) {
        m_start_horizontal_axis = m_horizontal_axis;
    }

    if (m_rotation_affects_rect) {
        Update_Rect_Rotation_Y();
    }
}

void Sprite::Set_Rotation_Z(float rot, bool new_start_rot /* = false */)
{
    m_rotation = fmod(rot, 360.0f);

    if (new_start_rot) {
        m_start_rotation = m_rotation;
    }

    if (m_rotation_affects_rect) {
        Update_Rect_Rotation_Z();
    }
}
void Sprite::Set_Scale_X(const float scale, const bool new_startscale /* = false */)
{
    // invalid value
    if (Is_Float_Equal(scale, 0.0f)) {
        return;
    }

    // undo previous scale from rect
    if (m_scale_affects_rect && m_scale_x != 1.0f) {
        m_col_rect.m_w /= m_scale_x;
        m_rect.m_w /= m_scale_x;
    }

    m_scale_x = scale;

    // set new scale to rect
    if (m_scale_affects_rect && m_scale_x != 1.0f) {
        m_col_rect.m_w *= m_scale_x;
        m_rect.m_w *= m_scale_x;
    }

    if (new_startscale) {
        m_start_scale_x = m_scale_x;
    }
}

void Sprite::Set_Scale_Y(const float scale, const bool new_startscale /* = false */)
{
    // invalid value
    if (Is_Float_Equal(scale, 0.0f)) {
        return;
    }

    // undo previous scale from rect
    if (m_scale_affects_rect && m_scale_y != 1.0f) {
        m_col_rect.m_h /= m_scale_y;
        m_rect.m_h /= m_scale_y;
    }

    m_scale_y = scale;

    // set new scale to rect
    if (m_scale_affects_rect && m_scale_y != 1.0f) {
        m_col_rect.m_h *= m_scale_y;
        m_rect.m_h *= m_scale_y;
    }

    if (new_startscale) {
        m_start_scale_y = m_scale_y;
    }
}
void Sprite::Set_On_Top(const Sprite* sprite, bool optimize_hor_pos /* = true */)
{
    // set ground position 0.1f over it
    m_pos_y = sprite->m_col_rect.m_y - m_col_pos.m_y - m_col_rect.m_h - 0.1f;

    // optimize the horizontal position if given
    if (optimize_hor_pos && (m_pos_x < sprite->m_pos_x || m_pos_x > sprite->m_pos_x + sprite->m_col_rect.m_w)) {
        m_pos_x = sprite->m_pos_x + sprite->m_col_rect.m_w / 3;
    }

    Update_Position_Rect();
}

void Sprite::Move(float move_x, float move_y, const bool real /* = false */)
{
    if (Is_Float_Equal(move_x, 0.0f) && Is_Float_Equal(move_y, 0.0f)) {
        return;
    }

    if (!real) {
        move_x *= pFramerate->m_speed_factor;
        move_y *= pFramerate->m_speed_factor;
    }

    m_pos_x += move_x;
    m_pos_y += move_y;

    Update_Position_Rect();
}

namespace {

GLRect Rotate_Tile_Rect(const GLRect& rect, float pivot_x, float pivot_y, int degrees)
{
    const float left = rect.m_x - pivot_x;
    const float top = rect.m_y - pivot_y;
    const float right = left + rect.m_w;
    const float bottom = top + rect.m_h;

    switch (degrees) {
    case 90:
        return GLRect(pivot_x - bottom, pivot_y + left, rect.m_h, rect.m_w);
    case 180:
        return GLRect(pivot_x - right, pivot_y - bottom, rect.m_w, rect.m_h);
    case 270:
        return GLRect(pivot_x + top, pivot_y - right, rect.m_h, rect.m_w);
    default:
        return rect;
    }
}

}

bool Sprite::Rotate_Tile_Clockwise()
{
    // Static tiles are Sprite objects. Other objects manage their own rotation.
    if (typeid(*this) != typeid(Sprite) || !m_start_image || m_conveyor_speed != 0.0f) {
        return false;
    }

    Set_Tile_Rotation(m_tile_rotation + 90);
    return true;
}

void Sprite::Set_Tile_Rotation(int degrees)
{
    if (degrees % 90 != 0 || (degrees != 0 && m_conveyor_speed != 0.0f)) {
        return;
    }

    const int rotation = (degrees % 360 + 360) % 360;
    if (rotation == m_tile_rotation) {
        return;
    }
    m_tile_rotation = rotation;

    if (rotation == 0 && m_image && m_start_image) {
        // Restore the same unrotated dimensions Set_Image established.
        m_col_pos = m_image->m_col_pos;
        m_col_rect.m_w = m_image->m_col_w * (m_scale_affects_rect ? m_scale_x : 1.0f);
        m_col_rect.m_h = m_image->m_col_h * (m_scale_affects_rect ? m_scale_y : 1.0f);
        m_rect.m_w = m_image->m_w * (m_scale_affects_rect ? m_scale_x : 1.0f);
        m_rect.m_h = m_image->m_h * (m_scale_affects_rect ? m_scale_y : 1.0f);
        m_start_rect.m_w = m_start_image->m_w;
        m_start_rect.m_h = m_start_image->m_h;
    }

    Update_Position_Rect();
}

void Sprite::Update_Tile_Bounds()
{
    SurfaceRequest start;
    Draw_Image_Editor(&start);
    const float start_pivot_x = start.m_pos_x + start.m_w * start.m_scale_x * 0.5f;
    const float start_pivot_y = start.m_pos_y + start.m_h * start.m_scale_y * 0.5f;
    const float start_width = m_start_image->m_w * start.m_scale_x;
    const float start_height = m_start_image->m_h * start.m_scale_y;
    m_start_rect = Rotate_Tile_Rect(GLRect(start_pivot_x - start_width * 0.5f, start_pivot_y - start_height * 0.5f,
                                           start_width, start_height), start_pivot_x, start_pivot_y, m_tile_rotation);

    SurfaceRequest current;
    Draw_Image_Normal(&current);
    const float pivot_x = current.m_pos_x + current.m_w * current.m_scale_x * 0.5f;
    const float pivot_y = current.m_pos_y + current.m_h * current.m_scale_y * 0.5f;
    const float width = m_image->m_w * current.m_scale_x;
    const float height = m_image->m_h * current.m_scale_y;
    m_rect = editor_enabled ? m_start_rect :
        Rotate_Tile_Rect(GLRect(pivot_x - width * 0.5f, pivot_y - height * 0.5f, width, height),
                         pivot_x, pivot_y, m_tile_rotation);

    const float collision_width = m_image->m_col_w * (m_scale_affects_rect ? m_scale_x : 1.0f);
    const float collision_height = m_image->m_col_h * (m_scale_affects_rect ? m_scale_y : 1.0f);
    m_col_rect = Rotate_Tile_Rect(GLRect(m_pos_x + m_image->m_col_pos.m_x, m_pos_y + m_image->m_col_pos.m_y,
                                         collision_width, collision_height), pivot_x, pivot_y, m_tile_rotation);
    m_col_pos = GLPoint(m_col_rect.m_x - m_pos_x, m_col_rect.m_y - m_pos_y);
}

void Sprite::Update_Position_Rect(void)
{
    // if not editor mode
    if (!editor_enabled) {
        m_rect.m_x = m_pos_x;
        m_rect.m_y = m_pos_y;
        // editor rect
        m_start_rect.m_x = m_pos_x;
        m_start_rect.m_y = m_pos_y;
        // collision rect
        m_col_rect.m_x = m_pos_x + m_col_pos.m_x;
        m_col_rect.m_y = m_pos_y + m_col_pos.m_y;
    }
    // editor mode
    else {
        m_rect.m_x = m_start_pos_x;
        m_rect.m_y = m_start_pos_y;
        m_start_rect.m_x = m_start_pos_x;
        m_start_rect.m_y = m_start_pos_y;
        // Do not use m_start_pos_x/m_start_pos_y because col_rect is not the editor/start rect
        m_col_rect.m_x = m_pos_x + m_col_pos.m_x; // todo : startcol_pos ?
        m_col_rect.m_y = m_pos_y + m_col_pos.m_y;
    }

    if (m_tile_rotation != 0 && m_image && m_start_image) {
        Update_Tile_Bounds();
    }

    Update_Valid_Draw();
}

void Sprite::Update_Valid_Draw(void)
{
    m_valid_draw = Is_Draw_Valid();
}

void Sprite::Update_Valid_Update(void)
{
    m_valid_update = Is_Update_Valid();
}

void Sprite::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    Draw_Image(request);

    // draw debugging collision rects
    if (game_debug) {
        // - image rect
        // create request
        RectRequest* rect_request = new RectRequest();
        // draw
        pVideo->Draw_Rect(&m_rect, m_pos_z + 0.000008f, &lightgrey, rect_request);
        rect_request->m_no_camera = m_no_camera;
        rect_request->m_filled = false;
        rect_request->m_blend_sfactor = GL_SRC_COLOR;
        rect_request->m_blend_dfactor = GL_DST_ALPHA;
        // scale
        if (!m_scale_affects_rect) {
            // scale position y
            if (m_scale_up) {
                rect_request->m_rect.m_y += (m_image->m_int_y * m_scale_y) - ((m_image->m_h * 0.5f) * (m_scale_y - 1.0f));
            }

            // scale height
            if (m_scale_down) {
                rect_request->m_rect.m_h += m_image->m_h * (m_scale_y - 1.0f);
            }

            // scale position x
            if (m_scale_left) {
                rect_request->m_rect.m_x += (m_image->m_int_x * m_scale_x) - ((m_image->m_w * 0.5f) * (m_scale_x - 1.0f));
            }

            // scale width
            if (m_scale_right) {
                rect_request->m_rect.m_w += m_image->m_w * (m_scale_x - 1.0f);
            }
        }
        // add request
        pRenderer->Add(rect_request);

        // - collision rect
        // create request
        rect_request = new RectRequest();
        // draw
        Color sprite_color = Get_Sprite_Color(this);
        pVideo->Draw_Rect(&m_col_rect, m_pos_z + 0.000007f, &sprite_color, rect_request);
        rect_request->m_no_camera = m_no_camera;
        // blending
        rect_request->m_blend_sfactor = GL_SRC_COLOR;
        rect_request->m_blend_dfactor = GL_DST_ALPHA;

        // add request
        pRenderer->Add(rect_request);
    }

    // show obsolete images in editor
    if (editor_enabled && m_image && m_image->m_obsolete) {
        // create request
        RectRequest* rect_request = new RectRequest();
        // draw
        pVideo->Draw_Rect(&m_col_rect, m_pos_z + 0.000005f, &red, rect_request);
        rect_request->m_no_camera = false;

        // blending
        rect_request->m_blend_sfactor = GL_SRC_COLOR;
        rect_request->m_blend_dfactor = GL_DST_ALPHA;

        // add request
        pRenderer->Add(rect_request);
    }
}

void Sprite::Draw_Image(SurfaceRequest* request /* = NULL */) const
{
    if (!m_valid_draw) {
        return;
    }

    bool create_request = false;

    if (!request) {
        create_request = true;
        // create request
        request = new SurfaceRequest();
    }

    // editor
    if (editor_enabled) {
        Draw_Image_Editor(request);
    }
    // no editor
    else {
        Draw_Image_Normal(request);
    }

    if (create_request) {
        // add request
        pRenderer->Add(request);
    }
}

void Sprite::Draw_Image_Normal(SurfaceRequest* request /* = NULL */) const
{
    if (m_sprite_manager && !m_no_camera) {
        const bool paused_level = Game_Mode == MODE_MENU && pActive_Level && pActive_Camera &&
            m_sprite_manager->Get_Owning_Level() == pActive_Level &&
            pActive_Camera->m_sprite_manager == m_sprite_manager;
        if (Game_Mode == MODE_LEVEL || paused_level)
            request->m_sun = m_sprite_manager->Get_Sun_Light();
    }

    // texture id
    request->m_texture_id = m_image->m_image;

    // size
    request->m_w = m_image->m_start_w;
    request->m_h = m_image->m_start_h;

    // rotation
    request->m_tile_rotation = m_tile_rotation;
    request->m_rot_x += Get_Rotation_X() + m_image->m_base_rot_x;
    request->m_rot_y += Get_Rotation_Y() + m_image->m_base_rot_y;
    request->m_rot_z += m_rotation + m_image->m_base_rot_z;

    // position x and
    // scalex
    if (m_scale_x != 1.0f) {
        // scale to the right and left
        if (m_scale_right && m_scale_left) {
            request->m_scale_x = m_scale_x;
            request->m_pos_x = m_pos_x + (m_image->m_int_x * m_scale_x) - ((m_image->m_w * 0.5f) * (m_scale_x - 1.0f));
        }
        // scale to the right only
        else if (m_scale_right) {
            request->m_scale_x = m_scale_x;
            request->m_pos_x = m_pos_x + (m_image->m_int_x * m_scale_x);
        }
        // scale to the left only
        else if (m_scale_left) {
            request->m_scale_x = m_scale_x;
            request->m_pos_x = m_pos_x + (m_image->m_int_x * m_scale_x) - ((m_image->m_w) * (m_scale_x - 1.0f));
        }
        // no scaling
        else {
            request->m_pos_x = m_pos_x + m_image->m_int_x;
        }
    }
    // no scalex
    else {
        request->m_pos_x = m_pos_x + m_image->m_int_x;
    }
    // position y and
    // scaley
    if (m_scale_y != 1.0f) {
        // scale down and up
        if (m_scale_down && m_scale_up) {
            request->m_scale_y = m_scale_y;
            request->m_pos_y = m_pos_y + (m_image->m_int_y * m_scale_y) - ((m_image->m_h * 0.5f) * (m_scale_y - 1.0f));
        }
        // scale down only
        else if (m_scale_down) {
            request->m_scale_y = m_scale_y;
            request->m_pos_y = m_pos_y + (m_image->m_int_y * m_scale_y);
        }
        // scale up only
        else if (m_scale_up) {
            request->m_scale_y = m_scale_y;
            request->m_pos_y = m_pos_y + (m_image->m_int_y * m_scale_y) - ((m_image->m_h) * (m_scale_y - 1.0f));
        }
        // no scaling
        else {
            request->m_pos_y = m_pos_y + m_image->m_int_y;
        }
    }
    // no scaley
    else {
        request->m_pos_y = m_pos_y + m_image->m_int_y;
    }

    // position z
    request->m_pos_z = m_pos_z;

    // no camera setting
    request->m_no_camera = m_no_camera;

    // color
    request->m_color = m_color;
    // combine color
    if (m_combine_type) {
        request->m_combine_type = m_combine_type;
        request->m_combine_color[0] = m_combine_color[0];
        request->m_combine_color[1] = m_combine_color[1];
        request->m_combine_color[2] = m_combine_color[2];
    }

    // shadow
    if (m_shadow_pos) {
        request->m_shadow_pos = m_shadow_pos;
        request->m_shadow_color = m_shadow_color;
    }
}

void Sprite::Draw_Image_Editor(SurfaceRequest* request /* = NULL */) const
{
    // texture id
    request->m_texture_id = m_start_image->m_image;

    // size
    request->m_w = m_start_image->m_start_w;
    request->m_h = m_start_image->m_start_h;

    // rotation
    request->m_tile_rotation = m_tile_rotation;
    request->m_rot_x += Get_Start_Rotation_X() + m_start_image->m_base_rot_x;
    request->m_rot_y += Get_Start_Rotation_Y() + m_start_image->m_base_rot_y;
    request->m_rot_z += m_start_rotation + m_start_image->m_base_rot_z;

    // position x and
    // scalex
    if (m_start_scale_x != 1.0f) {
        // scale to the right and left
        if (m_scale_right && m_scale_left) {
            request->m_scale_x = m_start_scale_x;
            request->m_pos_x = m_start_pos_x + (m_start_image->m_int_x * m_start_scale_x) - ((m_start_image->m_w * 0.5f) * (m_start_scale_x - 1.0f));
        }
        // scale to the right only
        else if (m_scale_right) {
            request->m_scale_x = m_start_scale_x;
            request->m_pos_x = m_start_pos_x + (m_start_image->m_int_x * m_start_scale_x);
        }
        // scale to the left only
        else if (m_scale_left) {
            request->m_scale_x = m_start_scale_x;
            request->m_pos_x = m_start_pos_x + (m_start_image->m_int_x * m_start_scale_x) - ((m_start_image->m_w) * (m_start_scale_x - 1.0f));
        }
        // no scaling
        else {
            request->m_pos_x = m_start_pos_x + m_start_image->m_int_x;
        }
    }
    // no scalex
    else {
        request->m_pos_x = m_start_pos_x + m_start_image->m_int_x;
    }
    // position y and
    // scaley
    if (m_start_scale_y != 1.0f) {
        // scale down and up
        if (m_scale_down && m_scale_up) {
            request->m_scale_y = m_start_scale_y;
            request->m_pos_y = m_start_pos_y + (m_start_image->m_int_y * m_start_scale_y) - ((m_start_image->m_h * 0.5f) * (m_start_scale_y - 1.0f));
        }
        // scale down only
        else if (m_scale_down) {
            request->m_scale_y = m_start_scale_y;
            request->m_pos_y = m_start_pos_y + (m_start_image->m_int_y * m_start_scale_y);
        }
        // scale up only
        else if (m_scale_up) {
            request->m_scale_y = m_start_scale_y;
            request->m_pos_y = m_start_pos_y + (m_start_image->m_int_y * m_start_scale_y) - ((m_start_image->m_h) * (m_start_scale_y - 1.0f));
        }
        // no scaling
        else {
            request->m_pos_y = m_start_pos_y + m_start_image->m_int_y;
        }
    }
    // no scaley
    else {
        request->m_pos_y = m_start_pos_y + m_start_image->m_int_y;
    }

    // if editor z position is given
    if (m_editor_pos_z > 0.0f) {
        request->m_pos_z = m_editor_pos_z;
    }
    // normal position z
    else {
        request->m_pos_z = m_pos_z;
    }

    // no camera setting
    request->m_no_camera = m_no_camera;

    // color
    request->m_color = m_color;
    // combine color
    if (m_combine_type) {
        request->m_combine_type = m_combine_type;
        request->m_combine_color[0] = m_combine_color[0];
        request->m_combine_color[1] = m_combine_color[1];
        request->m_combine_color[2] = m_combine_color[2];
    }

    // shadow
    if (m_shadow_pos) {
        request->m_shadow_pos = m_shadow_pos;
        request->m_shadow_color = m_shadow_color;
    }
}

/**
 * - Should be called after setting the new array type.
 * - Overwrite this if you don’t want your object to me affected by "m"
 *   toggling in the level editor.
 */
void Sprite::Set_Massive_Type(MassiveType type)
{
    m_massive_type = type;

    // set massive-type z position
    if (m_massive_type == MASS_MASSIVE) {
        m_sprite_array = ARRAY_MASSIVE;
        m_pos_z = m_pos_z_massive_start;
        m_can_be_ground = true;
    }
    else if (m_massive_type == MASS_PASSIVE) {
        m_sprite_array = ARRAY_PASSIVE;
        m_pos_z = m_pos_z_passive_start;
        m_can_be_ground = false;
    }
    else if (m_massive_type == MASS_FRONT_PASSIVE) {
        m_sprite_array = ARRAY_PASSIVE;
        m_pos_z = m_pos_z_front_passive_start;
        m_can_be_ground = false;
    }
    else if (m_massive_type == MASS_HALFMASSIVE) {
        m_sprite_array = ARRAY_ACTIVE;
        m_pos_z = m_pos_z_halfmassive_start;
        m_can_be_ground = true;
    }
    else if (m_massive_type == MASS_CLIMBABLE) {
        m_sprite_array = ARRAY_ACTIVE;
        m_pos_z = m_pos_z_halfmassive_start;
        m_can_be_ground = false;
    }

    if (!m_can_be_ground)
        Release_Riders();

    // make it the latest sprite
    m_sprite_manager->Move_To_Back(this);
}

bool Sprite::Is_On_Top(const Sprite* obj) const
{
    // invalid
    if (!obj) {
        return false;
    }

    // always collide upwards because of the image size collision checking
    if (m_col_rect.m_x + m_col_rect.m_w > obj->m_col_rect.m_x && m_col_rect.m_x < obj->m_col_rect.m_x + obj->m_col_rect.m_w &&
            m_col_rect.m_y + m_col_rect.m_h < obj->m_col_rect.m_y) {
        return true;
    }

    return false;
}

bool Sprite::Is_Visible_On_Screen(void) const
{
    const GLRect view = m_no_camera ? GLRect(0, 0, game_res_w, game_res_h)
                                   : pActive_Camera->Get_View_Rect();
    return m_rect.m_x + m_rect.m_w >= view.m_x &&
           m_rect.m_x <= view.m_x + view.m_w &&
           m_rect.m_y + m_rect.m_h >= view.m_y &&
           m_rect.m_y <= view.m_y + view.m_h;
}

bool Sprite::Is_In_Range(void) const
{
    // no camera range set
    if (m_camera_range < 300) {
        return Is_Visible_On_Screen();
    }

    // check if not in range
    if (m_rect.m_x + (m_rect.m_w * 0.5f) < pActive_Camera->m_x + (game_res_w / 2) - m_camera_range ||
            m_rect.m_y + (m_rect.m_h * 0.5f) < pActive_Camera->m_y + (game_res_h / 2) - m_camera_range ||
            m_rect.m_x + (m_rect.m_w * 0.5f) > pActive_Camera->m_x + (game_res_w / 2) + m_camera_range ||
            m_rect.m_y + (m_rect.m_h * 0.5f) > pActive_Camera->m_y + (game_res_h / 2) + m_camera_range) {
        return false;
    }

    // is in range
    return true;
}

bool Sprite::Can_Update_In_Range() const
{
    return m_valid_update && Is_In_Range();
}

bool Sprite::Is_Update_Valid()
{
    // if destroyed
    if (m_auto_destroy) {
        return false;
    }

    return true;
}

bool Sprite::Is_Draw_Valid(void)
{
    // if editor not enabled
    if (!editor_enabled) {
        // if not active or no image is set
        if (!m_active || !m_image) {
            return false;
        }
    }
    // editor enabled
    else {
        // if destroyed
        if (m_auto_destroy) {
            return false;
        }

        // no image
        if (!m_start_image) {
            return false;
        }
    }

    // not visible on the screen
    if (!Is_Visible_On_Screen()) {
        return false;
    }

    return true;
}

void Sprite::Destroy(void)
{
    // already destroyed
    if (m_auto_destroy) {
        return;
    }

    Clear_Collisions();

    // if this can not be auto-deleted
    if (m_disallow_managed_delete) {
        return;
    }

    Release_Riders();
    m_auto_destroy = true;
    m_active = false;
    m_valid_draw = false;
    m_valid_update = false;
    Set_Image(NULL, true);
}

bool Sprite::Is_Basic_Sprite() const
{
    return typeid(*this) == typeid(Sprite);
}

boost::filesystem::path Sprite::Get_Artwork_Path() const
{
    if (!m_image_filename.empty())
        return utf8_to_path(m_image_filename);
    if (m_start_image)
        return m_start_image->m_path;
    return m_image ? m_image->m_path : fs::path();
}

bool Sprite::Set_Artwork(const fs::path& filename)
{
    if (filename.empty())
        return false;

    const auto extension = Lowercase_File_Extension(filename);
    if (extension == ".png" || extension == ".settings") {
        auto* image = pVideo->Get_Surface(filename, false);
        if (!image)
            return false;
        Clear_Images();
        Set_Animation(false);
        Set_Image(image, true);
    }
    else {
        Sprite artwork(m_sprite_manager);
        if (!artwork.Add_Image_Set("main", filename))
            return false;
        Clear_Images();
        m_images.swap(artwork.m_images);
        m_named_ranges.swap(artwork.m_named_ranges);
        Set_Image_Set("main", true);
    }

    m_image_filename = path_to_utf8(filename);
    return true;
}

/**
 * Configure the object configuration panel (the editor panel on the right
 * side) for this object. This method must be overridden in subclasses
 * *without* calling the parent Sprite::Editor_Active(), because in this
 * class it implements the behaviour for basic sprites and only those.
 * In your override, call Editor_Init() at the end.
 *
 * Use Editor::Add_Config_Widget() to populate the configuration panel.
 *
 * This hook method is called when the user double-clicks an object
 * in the editor.
 */
void Sprite::Editor_Activate(void)
{
    // if this is not a basic sprite
    if (!Is_Basic_Sprite()) {
        return;
    }

    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // image
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(wmgr.createWindow("TSCLook256/Editbox", "editor_sprite_image"));

    // Find active editor
    Editor* p_editor = NULL;

    if (pLevel_Editor->m_enabled)
        p_editor = pLevel_Editor;
    else if (pWorld_Editor->m_enabled)
        p_editor = pWorld_Editor;
    else
        throw(std::runtime_error("Unknown editing environment"));

    p_editor->Add_Config_Widget(UTF8_("Image"), UTF8_("Image filename"), editbox);

    const auto artwork_text = Artwork_Path_Text(Get_Artwork_Path());
    editbox->setText(reinterpret_cast<const CEGUI::utf8*>(artwork_text.c_str()));
    editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&Sprite::Editor_Image_Text_Changed, this));

    auto* browse = wmgr.createWindow("TSCLook256/Button", "editor_sprite_browse");
    browse->setText(UTF8_("Browse"));
    browse->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(
        [p_editor, editbox](const CEGUI::EventArgs&) {
            const auto path = p_editor->Choose_Artwork(utf8_to_path(editbox->getText().c_str()), _("Choose artwork"));
            if (!path.empty()) {
                const auto artwork_text = Artwork_Path_Text(path);
                editbox->setText(reinterpret_cast<const CEGUI::utf8*>(artwork_text.c_str()));
            }
            return true;
        }));
    p_editor->Add_Config_Widget(UTF8_("Artwork"), UTF8_("Choose artwork"), browse);

    // init
    Editor_Init();
}

/**
 * What to do when the user leaves object editing mode.
 * By default, this method just calls Editor::Hide_Config_Panel()
 * on the active editor.
 */
void Sprite::Editor_Deactivate(void)
{
    if (pLevel_Editor->m_enabled)
        pLevel_Editor->Hide_Config_Panel();
    else if (pWorld_Editor->m_enabled)
        pWorld_Editor->Hide_Config_Panel();
    else
        throw(std::runtime_error("Unknown editing environment"));
}

/**
 * Calls the Editor_State_Update() hook method and then displays the
 * active editor's (level or world editor's) object configuration
 * panel.
 *
 * You have to call this method at the end of Editor_Activate().
 *
 * Do not override this method.
 */
void Sprite::Editor_Init(bool center_config)
{
    // set state
    Editor_State_Update();

    // Show
    if (pLevel_Editor->m_enabled)
        pLevel_Editor->Show_Config_Panel(center_config);
    else if (pWorld_Editor->m_enabled)
        pWorld_Editor->Show_Config_Panel(center_config);
    else
        throw(std::runtime_error("Unknown editing environment"));
}

bool Sprite::Editor_Image_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    if (!pMouseCursor->Replace_Artwork({this}, utf8_to_path(str_text))) {
        if (pLevel_Editor->m_enabled)
            pLevel_Editor->Show_Status_Message(_("Could not load sprite artwork"));
        else if (pWorld_Editor->m_enabled)
            pWorld_Editor->Show_Status_Message(_("Could not load sprite artwork"));
    }

    return true;
}

/**
 * This method should append all necessary components
 * to m_name and return the result as a new string.
 * This is how the object is presented to the user
 * in the editor. By default it just returns `m_name`.
 */
std::string Sprite::Create_Name() const
{
    return m_name;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
void Sprite::Upgrade_Artwork_Paths(XmlAttributes& attributes, int engine_version)
{
    // V.1.7 and lower : change slider grey_1 to green_1 brown slider image paths
    if (engine_version < 32)
        attributes.Upgrade_Grey_Slider_Artwork(false);

    // V1.4 and lower: change some image paths
    if (engine_version < 25) {
        attributes.relocate_image("game/box/stone8.png", "blocks/metal/stone_2_violet.png");
        attributes.relocate_image("ground/jungle_1/tree_type_1.png", "ground/jungle_1/tree/1.png");
        attributes.relocate_image("ground/jungle_1/tree_type_1_front.png", "ground/jungle_1/tree/1_front.png");
        attributes.relocate_image("ground/jungle_1/tree_type_2.png", "ground/jungle_1/tree/2.png");
        attributes.relocate_image("ground/yoshi_1/extra_1_blue.png", "ground/jungle_2/hedge/1_blue.png");
        attributes.relocate_image("ground/yoshi_1/extra_1_green.png", "ground/jungle_2/hedge/1_green.png");
        attributes.relocate_image("ground/yoshi_1/extra_1_red.png", "ground/jungle_2/hedge/1_red.png");
        attributes.relocate_image("ground/yoshi_1/extra_1_yellow.png", "ground/jungle_2/hedge/1_yellow.png");
        attributes.relocate_image("ground/yoshi_1/rope_1_leftright.png", "ground/jungle_2/rope_1_hor.png");
    }
    // V1.5 and lower: change pipe connection image paths
    if (engine_version < 28) {
        attributes.relocate_image("blocks/pipe/connection_left_down.png", "blocks/pipe/connection/plastic_1/orange/right_up.png");
        attributes.relocate_image("blocks/pipe/connection_left_up.png", "blocks/pipe/connection/plastic_1/orange/right_down.png");
        attributes.relocate_image("blocks/pipe/connection_right_down.png", "blocks/pipe/connection/plastic_1/orange/left_up.png");
        attributes.relocate_image("blocks/pipe/connection_right_up.png", "blocks/pipe/connection/plastic_1/orange/left_down.png");
        attributes.relocate_image("blocks/pipe/metal_connector.png", "blocks/pipe/connection/metal_1/grey/middle.png");
    }
    // V1.7 and lower: change yoshi_1 hill_up to jungle_1 slider image paths
    if (engine_version < 31) {
        attributes.relocate_image("ground/yoshi_1/hill_up_1.png", "ground/jungle_1/slider/2_green_left.png");
        attributes.relocate_image("ground/yoshi_1/hill_up_2.png", "ground/jungle_1/slider/2_blue_left.png");
        attributes.relocate_image("ground/yoshi_1/hill_up_3.png", "ground/jungle_1/slider/2_brown_left.png");
    }
    // V1.7.x and lower: change green_1 ground to green_3 ground image paths
    if (engine_version < 34) {
        // normal
        attributes.relocate_image("ground/green_1/ground/left_up.png", "ground/green_3/ground/top/left.png");
        attributes.relocate_image("ground/green_1/ground/left_down.png", "ground/green_3/ground/bottom/left.png");
        attributes.relocate_image("ground/green_1/ground/right_up.png", "ground/green_3/ground/top/right.png");
        attributes.relocate_image("ground/green_1/ground/right_down.png", "ground/green_3/ground/bottom/right.png");
        attributes.relocate_image("ground/green_1/ground/up.png", "ground/green_3/ground/top/1.png");
        attributes.relocate_image("ground/green_1/ground/down.png", "ground/green_3/ground/bottom/1.png");
        attributes.relocate_image("ground/green_1/ground/right.png", "ground/green_3/ground/middle/right.png");
        attributes.relocate_image("ground/green_1/ground/left.png", "ground/green_3/ground/middle/left.png");
        attributes.relocate_image("ground/green_1/ground/middle.png", "ground/green_3/ground/middle/1.png");

        // hill (not available)
        //attributes.relocate_image( "ground/green_1/ground/hill_left_up.png", "ground/green_3/ground/" );
        //attributes.relocate_image( "ground/green_1/ground/hill_right_up.png", "ground/green_3/ground/" );
        //attributes.relocate_image( "ground/green_1/ground/hill_right.png", "ground/green_3/ground/" );
        //attributes.relocate_image( "ground/green_1/ground/hill_left.png", "ground/green_3/ground/" );
    }
    // V1.9.x and lower: change fire-1 animation to particles
    if (engine_version < 37) {
        attributes.relocate_image("animation/fire_1/1.png", "animation/particles/fire_1.png");
        attributes.relocate_image("animation/fire_1/2.png", "animation/particles/fire_2.png");
        attributes.relocate_image("animation/fire_1/3.png", "animation/particles/fire_3.png");
        attributes.relocate_image("animation/fire_1/4.png", "animation/particles/fire_4.png");
    }
    // V2.0.0-beta6 and lower: green pipes have been removed, change to grey pipes.
    if (engine_version < 41) {
        attributes.relocate_image("pipes/green/ver.png", "pipes/grey/ver.png");
        attributes.relocate_image("pipes/green/hor.png", "pipes/grey/hor.png");
        attributes.relocate_image("pipes/green/up.png", "pipes/grey/up.png");
        attributes.relocate_image("pipes/green/left.png", "pipes/grey/left.png");
        attributes.relocate_image("pipes/green/right.png", "pipes/grey/right.png");
        attributes.relocate_image("pipes/green/down.png", "pipes/grey/down.png");
    }
    // V2.0.0-beta6 and lower: ver.png was renamed to ver_1.png. Note this
    // builds upon the previous line for green pipes. hor.png was renamed to hor_1.png.
    if (engine_version < 42) {
        attributes.relocate_image("pipes/blue/ver.png", "pipes/blue/ver_1.png");
        attributes.relocate_image("pipes/blue/hor.png", "pipes/blue/hor_1.png");
        attributes.relocate_image("pipes/grey/ver.png", "pipes/grey/ver_1.png");
        attributes.relocate_image("pipes/grey/hor.png", "pipes/grey/hor_1.png");
        attributes.relocate_image("pipes/orange/ver.png", "pipes/orange/ver_1.png");
        attributes.relocate_image("pipes/orange/hor.png", "pipes/orange/hor_1.png");
        attributes.relocate_image("pipes/yellow/ver.png", "pipes/yellow/ver_1.png");
        attributes.relocate_image("pipes/yellow/hor.png", "pipes/yellow/hor_1.png");
        // green was removed (see above)
    }
    // V2.0.0-beta6 and lower: up.png was renamed to up_1.png (same for left, down, right).
    // Note this builds upon the previous line for green pipes.
    if (engine_version < 43) {
        attributes.relocate_image("pipes/blue/up.png",    "pipes/blue/up_1.png");
        attributes.relocate_image("pipes/blue/left.png",  "pipes/blue/left_1.png");
        attributes.relocate_image("pipes/blue/right.png", "pipes/blue/right_1.png");
        attributes.relocate_image("pipes/blue/down.png",  "pipes/blue/down_1.png");
        attributes.relocate_image("pipes/grey/up.png",    "pipes/grey/up_1.png");
        attributes.relocate_image("pipes/grey/left.png",  "pipes/grey/left_1.png");
        attributes.relocate_image("pipes/grey/right.png", "pipes/grey/right_1.png");
        attributes.relocate_image("pipes/grey/down.png",  "pipes/grey/down_1.png");
        attributes.relocate_image("pipes/orange/up.png",    "pipes/orange/up_1.png");
        attributes.relocate_image("pipes/orange/left.png",  "pipes/orange/left_1.png");
        attributes.relocate_image("pipes/orange/right.png", "pipes/orange/right_1.png");
        attributes.relocate_image("pipes/orange/down.png",  "pipes/orange/down_1.png");
        attributes.relocate_image("pipes/red/up.png",    "pipes/red/up_1.png");
        attributes.relocate_image("pipes/red/left.png",  "pipes/red/left_1.png");
        attributes.relocate_image("pipes/red/right.png", "pipes/red/right_1.png");
        attributes.relocate_image("pipes/red/down.png",  "pipes/red/down_1.png");
        attributes.relocate_image("pipes/yellow/up.png",    "pipes/yellow/up_1.png");
        attributes.relocate_image("pipes/yellow/left.png",  "pipes/yellow/left_1.png");
        attributes.relocate_image("pipes/yellow/right.png", "pipes/yellow/right_1.png");
        attributes.relocate_image("pipes/yellow/down.png",  "pipes/yellow/down_1.png");
    }
    // V2.0.0-beta6 and lower: green small pipes were replaced with grey small pipes.
    // Thus any image with a green/small directory must be replaced with a grey/small directory.
    if (engine_version < 44) {
        attributes.relocate_image("pipes/green/small/up.png",    "pipes/grey/small/up.png");
        attributes.relocate_image("pipes/green/small/left.png",  "pipes/grey/small/left.png");
        attributes.relocate_image("pipes/green/small/right.png", "pipes/grey/small/right.png");
        attributes.relocate_image("pipes/green/small/down.png", "pipes/grey/small/down.png");
        attributes.relocate_image("pipes/green/small/ver.png",   "pipes/grey/small/ver.png");
        attributes.relocate_image("pipes/green/small/hor.png",   "pipes/grey/small/hor.png");
    }
    // V2.0.0-beta7 and lower: for statue background objects, fireplant.png was renamed to fireberry.png,
    // and mushroom.png was renamed to berry.png
    if (engine_version < 45) {
        attributes.relocate_image("ground/castle_1/statue/objects/fireplant.png", "ground/castle_1/statue/objects/fireberry.png");
        attributes.relocate_image("ground/castle_1/statue/objects/mushroom.png",  "ground/castle_1/statue/objects/berry.png");
    }
    // V2.0.0-beta7 and lower: the star was replaced with a lemon
    if (engine_version < 46) {
        attributes.relocate_image("game/items/star.png", "game/items/lemon_1.png");
    }
    // V2.1.0-dev (commit af6a5af5fa0e539c766f8c4565a1d60d80a70976) and lower:
    // Pow button was replaced with proper switch
    if (engine_version < 47) {
        attributes.relocate_image("ground/underground/pow/blue.png", "ground/underground/switch/blue.png");
        attributes.relocate_image("ground/underground/pow/green.png", "ground/underground/switch/green.png");
        attributes.relocate_image("ground/underground/pow/red.png", "ground/underground/switch/red.png");
        attributes.relocate_image("ground/underground/pow/blue_active.png", "ground/underground/switch/blue_active.png");
        attributes.relocate_image("ground/underground/pow/green_active.png", "ground/underground/switch/green_active.png");
        attributes.relocate_image("ground/underground/pow/red_active.png", "ground/underground/switch/red_active.png");
    }
}

float Sprite::Legacy_Terrain_Y_Offset(const fs::path& image)
{
    // The historical comparison shifted every loaded image except this hill.
    const std::string green_hill = "hills/green_1/head.png";
    if (image == utf8_to_path(green_hill) ||
        (pResource_Manager && image == pResource_Manager->Get_Game_Pixmap(green_hill)))
        return 0.0f;
    return -6.0f;
}

std::vector<std::pair<std::string, float>> Sprite::Legacy_Jungle_Slope_Tiles(const fs::path& image, float x)
{
    for (const auto* color : {"green", "blue", "brown"}) {
        const auto prefix = std::string("ground/jungle_1/slider/2_") + color;
        const auto left = prefix + "_left.png";
        if (image != utf8_to_path(left) &&
            (!pResource_Manager || image != pResource_Manager->Get_Game_Pixmap(left)))
            continue;

        std::vector<std::pair<std::string, float>> tiles;
        // The old left image covered four middle tiles and the right tile.
        for (int i = 0; i < 5; ++i) {
            x += 22.0f;
            tiles.emplace_back(prefix + (i == 4 ? "_right.png" : "_middle.png"), x);
        }
        return tiles;
    }
    return {};
}

namespace {

std::vector<Sprite*> Create_Sprites_From_XML(XmlAttributes& attributes, int engine_version, SpriteManager* p_sprite_manager)
{
    std::vector<Sprite*> result;

    // V1.9 and lower: move y coordinate bottom to 0
    attributes.Upgrade_Level_Y_Property(engine_version);
    Sprite::Upgrade_Artwork_Paths(attributes, engine_version);

    // always: fix sprite with undefined massive-type
    if (attributes.count("type") > 0 && attributes["type"] == "undefined") {
        cerr << "Warning: Fixing type 'undefined' by forcing it to 'passive'" << endl;
        attributes["type"] = "passive"; // So it doesn’t hinder gameplay
    }

    Sprite* p_sprite = new Sprite(attributes, p_sprite_manager);

    // If image not available display placeholder
    if (!p_sprite->m_start_image) {
        // Get_Surface() returns the surface the image manager owns and hands to every caller, so the
        // sprite must NOT take ownership of it (the third argument, del_img): each sprite with a
        // missing image would delete the one shared placeholder, and the second delete - and the
        // image manager's own at shutdown - read freed memory (#725).
        p_sprite->Set_Image(pVideo->Get_Surface(utf8_to_path("game/image_not_found.png")), true);
        p_sprite->Set_Massive_Type(MASS_PASSIVE); // It sholdn't hinder gameplay
        p_sprite->Set_Active(false); // only display it in the editor
    }

    // needs image
    if (p_sprite->m_image) {
        // If V1.2 and lower: change pipe position
        if (engine_version < 22) {
            if (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/green/up.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/green/ver.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/green/down.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/blue/up.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/blue/ver.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/blue/down.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/yellow/up.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/yellow/ver.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/yellow/down.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/grey/up.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/grey/ver.png")) == 0 ||
                    p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/grey/down.png")) == 0) {
                p_sprite->Move(-6, 0, true);
                p_sprite->m_start_pos_x = p_sprite->m_pos_x;
            }
            else if (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/green/right.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/green/hor.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/green/left.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/blue/right.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/blue/hor.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/blue/left.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/yellow/right.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/yellow/hor.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/yellow/left.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/grey/right.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/grey/hor.png")) == 0 ||
                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("pipes/grey/left.png")) == 0) {
                p_sprite->Move(0, -6, true);
                p_sprite->m_start_pos_y = p_sprite->m_pos_y;
            }
        } // engine_version < 22

        // Preserve the terrain offset used by the V1.2.x and older loader.
        if (engine_version < 23) {
            const auto offset = Sprite::Legacy_Terrain_Y_Offset(p_sprite->m_image->m_path);
            if (offset != 0.0f) {
                p_sprite->Move(0, offset, true);
                p_sprite->m_start_pos_y = p_sprite->m_pos_y;
            }
        }

        // A pre-31 jungle slope expands into multiple sprites before the original left tile.
        if (engine_version < 31 && p_sprite_manager) {
            Sprite* p_copy = p_sprite;
            for (const auto& [image, x] : Sprite::Legacy_Jungle_Slope_Tiles(p_sprite->m_image->m_path, p_sprite->m_start_pos_x)) {
                p_copy = p_copy->Copy();
                p_copy->Set_Image(pVideo->Get_Surface(utf8_to_path(image)), true);
                p_copy->Set_Pos_X(x, true);
                result.push_back(p_copy);
            }
        }

        // If V1.7 and lower: change slider grey_1 to green_1 brown slider image paths
        if (engine_version < 32) {
            // image filename is already changed but we need to add an additional middle tile for left and right
            if (p_sprite_manager && (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/left.png")) == 0 ||
                                     p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/right.png")) == 0)) {
                // add middle tile
                Sprite* p_copy = p_sprite->Copy();
                p_copy->Set_Image(pVideo->Get_Surface(utf8_to_path("ground/green_1/slider/1/brown/middle.png")), true);

                // if from left tile it must be moved
                if (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/left.png")) == 0)
                    p_copy->Set_Pos_X(p_copy->m_start_pos_x + 18, true);

                //p_sprite_manager->Add( p_copy );
                result.push_back(p_copy);
            }
            // move right tile
            if (p_sprite->m_image->m_path.compare(pResource_Manager->Get_Game_Pixmap("ground/green_1/slider/1/brown/right.png")) == 0) {
                p_sprite->Move(18, 0, true);
                p_sprite->m_start_pos_x = p_sprite->m_pos_x;
            }
        } // engine_version < 32
    } // p_sprite->m_image

    result.push_back(p_sprite);
    return result;
}

const bool registered_sprite = Register_Level_Object("sprite", "", Create_Sprites_From_XML);

} // namespace
} // namespace TSC
