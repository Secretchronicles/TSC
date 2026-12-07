/***************************************************************************
 * mouse.cpp  -  mouse handling class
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

#include <unordered_map>
#include <unordered_set>

#include "../core/global_basic.hpp"
#include "../input/mouse.hpp"
#include "../input/keyboard.hpp"
#include "../core/game_core.hpp"
#include "../level/level_settings.hpp"
#include "../scene/scene.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level_editor.hpp"
#include "../overworld/world_editor.hpp"
#include "../overworld/overworld.hpp"
#include "../gui/menu.hpp"
#include "../level/level.hpp"
#include "../user/preferences.hpp"
#include "../core/framerate.hpp"
#include "../objects/jewel.hpp"
#include "../objects/level_exit.hpp"
#include "../objects/level_entry.hpp"
#include "../objects/secret_area.hpp"
#include "../objects/bonusbox.hpp"
#include "../enemies/furball.hpp"
#include "../video/renderer.hpp"
#include "../core/i18n.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** SelectedObject *** *** *** *** *** *** *** *** *** *** *** *** */

SelectedObject::SelectedObject(void)
{
    m_obj = NULL;

    m_mouse_offset_y = 0;
    m_mouse_offset_x = 0;

    m_user = false;
}

SelectedObject::~SelectedObject(void)
{

}

/* *** *** *** *** *** CopyObject *** *** *** *** *** *** *** *** *** *** *** *** */

CopyObject::CopyObject(void)
{
    m_obj = NULL;
}

CopyObject::~CopyObject(void)
{
    if (m_obj) {
        delete m_obj;
    }
}

/* *** *** *** *** *** MouseCursor *** *** *** *** *** *** *** *** *** *** *** *** */

MouseCursor::MouseCursor(SpriteManager* sprite_manager)
    : MovingSprite(sprite_manager)
{
    m_type = TYPE_MOUSECURSOR;

    m_click_counter = 0.0f;

    m_selection_mode = false;
    m_selection_rect = GLRect(0, 0, 0, 0);

    m_hovering_object = new SelectedObject();
    m_active_object = NULL;

    m_snap_to_object_mode = false;
    m_snap_pos_available = false;
    m_snap_pos = GLPoint();

    m_fastcopy_mode = false;
    m_mover_mode = false;
    m_last_clicked_object = NULL;

    m_dragmode = DRAGMODE_SELECTION;

    Reset_Keys();
    Update_Position();
    // disable mouse initially
    Set_Active(false);
}

MouseCursor::~MouseCursor(void)
{
    Clear_Copy_Objects();
    Clear_Selected_Objects();
    delete m_hovering_object;
}

void MouseCursor::Set_Active(bool enabled)
{
    MovingSprite::Set_Active(enabled);
    CEGUI::System::getSingleton().getDefaultGUIContext().getMouseCursor().setVisible(enabled);
}

void MouseCursor::Reset(bool clear_copy_buffer /* = true */)
{
    // only clear copy buffer if requested
    if (clear_copy_buffer) {
        Clear_Copy_Objects();
    }
    Clear_Selected_Objects();
    Clear_Hovered_Object();
    Clear_Active_Object();

    // change to default cursor
    if (m_mover_mode) {
        CEGUI::System::getSingleton().getDefaultGUIContext().getMouseCursor().setImage("TSCLook256/MouseArrow");
    }

    m_mover_mode = false;
    m_selection_mode = false;
    m_fastcopy_mode = false;

    Clear_Collisions();

    // show mouse
    if (editor_enabled) {
        Set_Active(true);
    }
}

bool MouseCursor::Handle_Event(const sf::Event& ev)
{
    if (const auto* mouseMoved = ev.getIf<sf::Event::MouseMoved>()) {
        CEGUI::System::getSingleton().getDefaultGUIContext().injectMousePosition(static_cast<float>(mouseMoved->position.x), static_cast<float>(mouseMoved->position.y));
        Update_Position();

        if (Handle_Mouse_Move(ev)) {
            // processed
            return true;
        }
    }
    else if (const auto* mouseButtonReleased = ev.getIf<sf::Event::MouseButtonReleased>()) {
        if (Handle_Mouse_Up(mouseButtonReleased->button)) {
            // processed
            return true;
        }
    }
    else if (const auto* mouseButtonPressed = ev.getIf<sf::Event::MouseButtonPressed>()) {
        if (Handle_Mouse_Down(mouseButtonPressed->button)) {
            // processed
            return true;
        }
    }
    else if (const auto* mouseWheelScrolled = ev.getIf<sf::Event::MouseWheelScrolled>()) {
        if (mouseWheelScrolled->wheel == sf::Mouse::Wheel::Vertical &&
            Handle_Mouse_Wheel(mouseWheelScrolled->delta)) {
            // processed
            return true;
        }
    }

    return false;
}

bool MouseCursor::Handle_Mouse_Down(sf::Mouse::Button button)
{
    CEGUI::GUIContext& gui_context = CEGUI::System::getSingleton().getDefaultGUIContext();

    // First submit the event to CEGUI for processing
    switch (button) {
    // mouse buttons
    case sf::Mouse::Button::Left: {
        if (gui_context.injectMouseButtonDown(CEGUI::LeftButton)) {
            return true;
        }
        m_left = true;
        break;
    }
    case sf::Mouse::Button::Middle: {
        if (gui_context.injectMouseButtonDown(CEGUI::MiddleButton)) {
            return true;
        }
        m_middle = true;
        break;
    }
    case sf::Mouse::Button::Right: {
        if (gui_context.injectMouseButtonDown(CEGUI::RightButton)) {
            return true;
        }
        m_right = true;
        break;
    }
    default: {
        break;
    }
    }

    // if CEGUI didn't handle it, forward to the current mode
    if (Game_Mode == MODE_LEVEL) {
        // processed by the level
        if (pActive_Level->Mouse_Down(button)) {
            return true;
        }
    }
    else if (Game_Mode == MODE_OVERWORLD) {
        // processed by the overworld
        if (pActive_Overworld->Mouse_Down(button)) {
            return true;
        }
    }
    else if (Game_Mode == MODE_MENU) {
        // processed by the menu
        if (pMenuCore->Mouse_Down(button)) {
            return true;
        }
    }
    else if (Game_Mode == MODE_SCENE) {
        // processed by the active scene
        if (pActive_Scene->Mouse_Down(button)) {
            return true;
        }
    }

    return false;
}

bool MouseCursor::Handle_Mouse_Wheel(float delta)
{
    auto& gui = CEGUI::System::getSingleton().getDefaultGUIContext();
    if (gui.injectMouseWheelChange(delta))
        return true;

    const auto* window = gui.getWindowContainingMouse();
    if (Game_Mode != MODE_LEVEL || !editor_enabled || m_mover_mode || m_left ||
        (window && !window->isMousePassThroughEnabled()))
        return false;

    pActive_Camera->Zoom_Editor(delta, static_cast<float>(m_x), static_cast<float>(m_y));
    return true;
}

bool MouseCursor::Handle_Mouse_Up(sf::Mouse::Button button)
{
    CEGUI::GUIContext& gui_context = CEGUI::System::getSingleton().getDefaultGUIContext();

    // First submit the button release to CEGUI
    switch (button) {
    case sf::Mouse::Button::Left: {
        m_left = false;
        if (gui_context.injectMouseButtonUp(CEGUI::LeftButton)) {
            return true;
        }
    }
    break;
    case sf::Mouse::Button::Middle: {
        m_middle = false;
        if (gui_context.injectMouseButtonUp(CEGUI::MiddleButton)) {
            return true;
        }
    }
    break;
    case sf::Mouse::Button::Right: {
        m_right = false;
        if (gui_context.injectMouseButtonUp(CEGUI::RightButton)) {
            return true;
        }
    }
    break;
    default: {
        break;
    }
    }

    // if CEGUI didn't want it, forward button to the current mode
    if (Game_Mode == MODE_LEVEL) {
        // processed by the level
        if (pActive_Level->Mouse_Up(button)) {
            return true;
        }
    }
    else if (Game_Mode == MODE_OVERWORLD) {
        // processed by the overworld
        if (pActive_Overworld->Mouse_Up(button)) {
            return true;
        }
    }
    else if (Game_Mode == MODE_MENU) {
        // processed by the menu
        if (pMenuCore->Mouse_Up(button)) {
            return true;
        }
    }
    else if (Game_Mode == MODE_SCENE) {
        // processed by the active scene
        if (pActive_Scene->Mouse_Up(button)) {
            return true;
        }
    }

    return false;
}

bool MouseCursor::Handle_Mouse_Move(const sf::Event& evt)
{
    if (Game_Mode == MODE_LEVEL && pLevel_Editor->m_enabled) {
        if (pLevel_Editor->Mouse_Move(evt)) {
            return true;
        }
    }

    if (Game_Mode == MODE_OVERWORLD && pWorld_Editor->m_enabled) {
        if (pWorld_Editor->Mouse_Move(evt)) {
            return true;
        }
    }

    return false;
}

ObjectCollision* MouseCursor::Get_First_Editor_Collsion(float px /* = 0.0f */, float py /* = 0.0f */)
{
    if (m_mover_mode) {
        return NULL;
    }

    // Get CEGUI Window containing the mouse
    CEGUI::Window* mouse_window = CEGUI::System::getSingleton().getDefaultGUIContext().getWindowContainingMouse();

    // if mouse is over a blocking CEGUI window
    if (mouse_window && !mouse_window->isMousePassThroughEnabled()) {
        return NULL;
    }

    // mouse rect
    GLRect mouse_rect;

    // use given posx
    if (!Is_Float_Equal(px, 0.0f)) {
        mouse_rect.m_x = px;
    }
    else {
        mouse_rect.m_x = m_pos_x;
    }

    // use given posy
    if (!Is_Float_Equal(py, 0.0f)) {
        mouse_rect.m_y = py;
    }
    else {
        mouse_rect.m_y = m_pos_y;
    }

    mouse_rect.m_w = 1.0f;
    mouse_rect.m_h = 1.0f;

    // no collisions
    return Get_First_Mouse_Collision(mouse_rect);
}

ObjectCollision* MouseCursor::Get_First_Mouse_Collision(const GLRect& mouse_rect)
{
    cSprite_List sprite_objects;
    m_sprite_manager->Get_Objects_sorted(sprite_objects, true, true);

    // check objects
    for (cSprite_List::reverse_iterator itr = sprite_objects.rbegin(); itr != sprite_objects.rend(); ++itr) {
        Sprite* obj = (*itr);

        // ignore spawned or destroyed objects
        if (obj->m_spawned || obj->m_auto_destroy) {
            continue;
        }

        // Always match against the start position rect (and not the
        // current rect), because that is where the object is drawn in
        // the editor and placed on initial level start.
        if (mouse_rect.Intersects(obj->m_start_rect)) {
            return Create_Collision_Object(this, obj, COL_VTYPE_INTERNAL);
        }
    }

    return NULL;
}

void MouseCursor::Update(void)
{
    // only if editor is enabled
    if (!editor_enabled) {
        return;
    }

    Update_Doubleclick();
}

void MouseCursor::Draw(void)
{
    // only if editor is enabled
    if (!editor_enabled) {
        return;
    }

    Update_Selection();

    // if in Level or Overworld
    if (Game_Mode == MODE_LEVEL || Game_Mode == MODE_OVERWORLD) {
        // draw if not in mover mode
        if (!m_mover_mode) {
            Draw_Object_Rects();
        }
    }
}

void MouseCursor::Update_Position(void)
{
    if (!m_mover_mode) {
        auto position = pVideo->Window_To_Game(sf::Vector2f(sf::Mouse::getPosition(*pVideo->mp_window)));
        m_x = static_cast<int>(position.x);
        m_y = static_cast<int>(position.y);
    }

    if (editor_enabled) {
        if (!m_mover_mode) {
            const auto world = pActive_Camera->Screen_To_World(m_x, m_y);
            Set_Pos(world.m_x, world.m_y, true);
        }

        Update_Hovered_Object();
        Update_Selected_Objects();
        Update_Snap_Pos();
    }
    else {
        Set_Pos(static_cast<float>(m_x), static_cast<float>(m_y), true);
    }
}

void MouseCursor::Update_Doubleclick(void)
{
    if (m_click_counter) {
        m_click_counter -= pFramerate->m_speed_factor;

        if (m_click_counter < 0.0f) {
            m_click_counter = 0.0f;
        }
    }
}

void MouseCursor::Left_Click_Down(void)
{
    if (m_mover_mode) {
        return;
    }

    // if no hovering object
    if (!m_hovering_object->m_obj) {
        // if shift is pressed
        if (pKeyboard->Is_Shift_Down() && !pKeyboard->Is_Ctrl_Down()) {
            ObjectCollision* col = Get_First_Editor_Collsion();

            // collision with an object
            if (col) {
                // add object
                if (!Add_Selected_Object(col->m_obj, true)) {
                    // if already added remove it
                    for (auto* member : Editor_Group_Members(col->m_obj))
                        Remove_Selected_Object(member);
                }

                delete col;
            }
        }

        Start_Selection();
        m_click_counter = 0.0f;
        return;
    }
    else {
        if (!Is_Selected_Object(m_hovering_object->m_obj, true)) {
            Clear_Selected_Objects();
            Add_Selected_Object(m_hovering_object->m_obj, true);
        }

        // select same object types
        if (pKeyboard->Is_Ctrl_Down() && pKeyboard->Is_Shift_Down()) {
            if (Game_Mode == MODE_LEVEL) {
                pLevel_Editor->Select_Same_Object_Types(m_hovering_object->m_obj);
            }
            else if (Game_Mode == MODE_OVERWORLD) {
                pWorld_Editor->Select_Same_Object_Types(m_hovering_object->m_obj);
            }
        }

        Update_Snap_Pos();
    }

    if (m_click_counter > 0.0f) {
        // if last clicked object was the same
        if (m_last_clicked_object == m_hovering_object->m_obj) {
            Double_Click();
        }
        else {
            m_click_counter = 0.0f;
        }
    }
    else {
        // double click counter
        m_click_counter = speedfactor_fps * 0.3f;
        // save last clicked object
        m_last_clicked_object = m_hovering_object->m_obj;
    }
}

void MouseCursor::Double_Click(bool activate /* = true */)
{
    Clear_Active_Object();

    // add new
    if (activate) {
        Set_Active_Object(m_hovering_object->m_obj);
    }

    m_click_counter = 0.0f;
}

void MouseCursor::Set_Hovered_Object(Sprite* sprite)
{
    // return if mouse object is the same or in mouse selection mode
    if (m_hovering_object->m_obj == sprite || (sprite && m_selection_mode)) {
        return;
    }

    // remove old m_hovering_object from selected objects
    if (m_hovering_object->m_obj) {
        for (auto* member : Editor_Group_Members(m_hovering_object->m_obj))
            Remove_Selected_Object(member, true);
    }

    // set new mouse object
    m_hovering_object->m_obj = sprite;

    if (sprite) {
        // add new mouse object to selected objects
        Add_Selected_Object(sprite);
    }

    Update_Selected_Object_Offset(m_hovering_object);
}

void MouseCursor::Update_Hovered_Object(void)
{
    if (!editor_enabled || !m_hovering_object->m_obj || (m_mover_mode && (Game_Mode == MODE_LEVEL || Game_Mode == MODE_OVERWORLD))) {
        return;
    }

    if (m_left) {
        if (!Is_Selected_Object(m_hovering_object->m_obj, true)) {
            Set_Object_Position(m_hovering_object);
        }
    }
    else {
        Update_Selected_Object_Offset(m_hovering_object);
    }
}

void MouseCursor::Add_Copy_Object(Sprite* sprite)
{
    if (!sprite) {
        return;
    }

    // check if not already added
    for (CopyObjectList::iterator itr = m_copy_objects.begin(); itr != m_copy_objects.end(); ++itr) {
        if ((*itr)->m_obj == sprite) {
            return;
        }
    }

    Sprite* copy = sprite->Copy();

    // can't be copied
    if (!copy) {
        return;
    }

    // insert object
    CopyObject* copy_object = new CopyObject();
    copy_object->m_obj = copy;
    copy_object->m_editor_group = sprite->m_editor_group;
    m_copy_objects.push_back(copy_object);
}

void MouseCursor::Add_Copy_Objects(cSprite_List& spritelist)
{
    if (spritelist.empty()) {
        return;
    }

    // insert all objects
    for (cSprite_List::iterator itr = spritelist.begin(); itr != spritelist.end(); ++itr) {
        Sprite* obj = (*itr);

        Add_Copy_Object(obj);
    }
}

bool MouseCursor::Remove_Copy_Object(const Sprite* sprite)
{
    if (!sprite) {
        return false;
    }

    for (CopyObjectList::iterator itr = m_copy_objects.begin(); itr != m_copy_objects.end(); ++itr) {
        CopyObject* copy_obj = (*itr);

        if (copy_obj->m_obj == sprite) {
            m_copy_objects.erase(itr);
            delete copy_obj;

            return true;
        }
    }

    return false;
}

void MouseCursor::Clear_Copy_Objects(void)
{
    for (CopyObjectList::iterator itr = m_copy_objects.begin(); itr != m_copy_objects.end(); ++itr) {
        delete *itr;
    }

    m_copy_objects.clear();
}

GLVector MouseCursor::Get_Copy_Object_Base(float px, float py)
{
    GLVector vec = GLVector();

    if (m_copy_objects.empty()) {
        return vec;
    }

    // set a base
    float base_x = m_copy_objects[0]->m_obj->m_pos_x;
    float base_y = m_copy_objects[0]->m_obj->m_pos_y;

    for (CopyObjectList::iterator itr = m_copy_objects.begin(); itr != m_copy_objects.end(); ++itr) {
        CopyObject* copy_obj = (*itr);

        // if more in top or left
        if (copy_obj->m_obj->m_pos_x < base_x || copy_obj->m_obj->m_pos_y < base_y) {
            base_x = copy_obj->m_obj->m_pos_x;
            base_y = copy_obj->m_obj->m_pos_y;
        }
    }

    vec.x = px - base_x;
    vec.y = py - base_y;

    return vec;
}

void MouseCursor::Paste_Copy_Objects(float px, float py)
{
    if (m_copy_objects.empty()) {
        return;
    }

    cSprite_List new_objects;
    std::unordered_map<int, int> groups;

    for (CopyObjectList::iterator itr = m_copy_objects.begin(); itr != m_copy_objects.end(); ++itr) {
        CopyObject* copy_obj = (*itr);

        // set base vector
        GLVector base_vec = Get_Copy_Object_Base(copy_obj->m_obj->m_pos_x, copy_obj->m_obj->m_pos_y);

        // copy
        Sprite* new_object = Copy(copy_obj->m_obj, px + base_vec.x, py + base_vec.y);

        if (new_object) {
            if (copy_obj->m_editor_group > 0) {
                auto [group, inserted] = groups.try_emplace(copy_obj->m_editor_group, 0);
                if (inserted)
                    group->second = Next_Editor_Group();
                new_object->m_editor_group = group->second;
            }
            new_objects.push_back(new_object);
        }
    }

    if (!m_copy_objects.empty()) {
        m_hovering_object->m_mouse_offset_y = static_cast<int>(m_copy_objects[0]->m_obj->m_col_rect.m_h / 2);
        m_hovering_object->m_mouse_offset_x = static_cast<int>(m_copy_objects[0]->m_obj->m_col_rect.m_w / 2);
    }

    // pasted objects are selected
    Clear_Selected_Objects();
    Add_Selected_Objects(new_objects, true);
}

cSprite_List MouseCursor::Editor_Group_Members(Sprite* sprite) const
{
    if (!sprite)
        return {};
    if (sprite->m_editor_group <= 0 || !m_sprite_manager)
        return {sprite};

    cSprite_List members;
    for (auto* candidate : m_sprite_manager->objects) {
        if (candidate->m_editor_group == sprite->m_editor_group && !candidate->m_auto_destroy)
            members.push_back(candidate);
    }
    return members;
}

int MouseCursor::Next_Editor_Group() const
{
    std::unordered_set<int> occupied;
    for (auto* candidate : m_sprite_manager->objects) {
        if (candidate->m_editor_group > 0)
            occupied.insert(candidate->m_editor_group);
    }
    int id = 1;
    while (occupied.count(id))
        ++id;
    return id;
}

bool MouseCursor::Group_Selected_Objects(bool ungroup)
{
    std::unordered_set<Sprite*> sprites;
    for (const auto* selection : m_selected_objects) {
        if (selection->m_user && typeid(*selection->m_obj) == typeid(Sprite)) {
            for (auto* member : Editor_Group_Members(selection->m_obj))
                sprites.insert(member);
        }
    }

    if (sprites.size() < 2 && !ungroup)
        return false;
    bool changed = false;
    const int id = ungroup ? 0 : Next_Editor_Group();
    for (auto* sprite : sprites) {
        changed |= sprite->m_editor_group != id;
        sprite->m_editor_group = id;
    }
    return changed;
}

bool MouseCursor::Add_Selected_Object(Sprite* sprite, bool from_user /* = false */)
{
    bool added = false;
    for (auto* member : Editor_Group_Members(sprite))
        added |= Add_Selection_Member(member, from_user);
    return added;
}

bool MouseCursor::Add_Selection_Member(Sprite* sprite, bool from_user)
{
    if (!sprite) {
        return false;
    }

    // check if not already added
    for (SelectedObjectList::iterator itr = m_selected_objects.begin(); itr != m_selected_objects.end(); ++itr) {
        SelectedObject* sel_obj = (*itr);

        if (sel_obj->m_obj == sprite) {
            // overwrite user if given
            if (from_user && !sel_obj->m_user) {
                sel_obj->m_user = true;
                return true;
            }

            return false;
        }
    }

    // insert object
    SelectedObject* selected_object = new SelectedObject();
    selected_object->m_obj = sprite;
    selected_object->m_user = from_user;
    m_selected_objects.push_back(selected_object);

    Update_Selected_Object_Offset(selected_object);

    return true;
}

void MouseCursor::Add_Selected_Objects(cSprite_List& spritelist, bool from_user /* = false */)
{
    if (spritelist.empty()) {
        return;
    }

    // insert all objects
    for (cSprite_List::iterator itr = spritelist.begin(); itr != spritelist.end(); ++itr) {
        Sprite* obj = (*itr);

        Add_Selected_Object(obj, from_user);
    }
}

bool MouseCursor::Remove_Selected_Object(const Sprite* sprite, bool no_user /* = false */)
{
    if (!sprite) {
        return false;
    }

    for (SelectedObjectList::iterator itr = m_selected_objects.begin(); itr != m_selected_objects.end(); ++itr) {
        SelectedObject* sel_obj = (*itr);

        if (sel_obj->m_obj == sprite) {
            // don't delete user added selected object
            if (no_user && sel_obj->m_user) {
                return false;
            }

            m_selected_objects.erase(itr);
            delete sel_obj;

            return true;
        }
    }

    return false;
}

cSprite_List MouseCursor::Get_Selected_Objects(void)
{
    cSprite_List spritelist;

    for (SelectedObjectList::iterator itr = m_selected_objects.begin(); itr != m_selected_objects.end(); ++itr) {
        SelectedObject* object = (*itr);

        spritelist.push_back(object->m_obj);
    }

    return spritelist;
}

GLRect MouseCursor::Get_Selected_Objects_Rect(void)
{
    if (m_selected_objects.empty()) {
        return GLRect();
    }

    // set dimension of first object
    GLRect sel_rect = m_selected_objects[0]->m_obj->m_start_rect;

    for (SelectedObjectList::iterator itr = m_selected_objects.begin(); itr != m_selected_objects.end(); ++itr) {
        SelectedObject* obj = (*itr);

        // shortcut to the rect
        const GLRect obj_rect = obj->m_obj->m_start_rect;

        // update left-most position and width
        if (sel_rect.m_x > obj_rect.m_x) {
            sel_rect.m_w = (sel_rect.m_x + sel_rect.m_w) - obj_rect.m_x;
            sel_rect.m_x = obj_rect.m_x;
        }
        // update width
        if (sel_rect.m_x + sel_rect.m_w < obj_rect.m_x + obj_rect.m_w) {
            sel_rect.m_w = (obj_rect.m_x + obj_rect.m_w) - sel_rect.m_x;
        }
        // update top-most position and height
        if (sel_rect.m_y > obj_rect.m_y) {
            sel_rect.m_h = (sel_rect.m_y + sel_rect.m_h) - obj_rect.m_y;
            sel_rect.m_y = obj_rect.m_y;
        }
        // update height
        if (sel_rect.m_y + sel_rect.m_h < obj_rect.m_y + obj_rect.m_h) {
            sel_rect.m_h = (obj_rect.m_y + obj_rect.m_h) - sel_rect.m_y;
        }
    }

    return sel_rect;
}

void MouseCursor::Clear_Selected_Objects(void)
{
    for (SelectedObjectList::iterator itr = m_selected_objects.begin(); itr != m_selected_objects.end(); ++itr) {
        delete *itr;
    }

    m_selected_objects.clear();
}

void MouseCursor::Update_Selected_Objects(void)
{
    if (!editor_enabled || (m_mover_mode && (Game_Mode == MODE_LEVEL || Game_Mode == MODE_OVERWORLD))) {
        return;
    }

    // update selected objects position with the mouse offset
    for (SelectedObjectList::iterator itr = m_selected_objects.begin(); itr != m_selected_objects.end(); ++itr) {
        SelectedObject* sel_obj = (*itr);

        if (!m_left || m_selection_mode) {
            Update_Selected_Object_Offset(sel_obj);
        }
    }

    // if a user selected object is not active
    if (!Is_Selected_Object(m_hovering_object->m_obj, true)) {
        return;
    }

    for (SelectedObjectList::iterator itr = m_selected_objects.begin(); itr != m_selected_objects.end(); ++itr) {
        SelectedObject* sel_obj = (*itr);

        // left mouse is pressed
        if (m_left) {
            Set_Object_Position(sel_obj);
        }
    }
}

void MouseCursor::Update_Selected_Object_Offset(SelectedObject* obj)
{
    if (!obj) {
        return;
    }

    if (!obj->m_obj) {
        obj->m_mouse_offset_x = 0;
        obj->m_mouse_offset_y = 0;
        return;
    }

    obj->m_mouse_offset_x = static_cast<int>(m_pos_x) - static_cast<int>(obj->m_obj->m_start_pos_x);
    obj->m_mouse_offset_y = static_cast<int>(m_pos_y) - static_cast<int>(obj->m_obj->m_start_pos_y);
}

bool MouseCursor::Is_Selected_Object(const Sprite* sprite, bool only_user /* = false */)
{
    if (!sprite) {
        return false;
    }

    for (SelectedObjectList::iterator itr = m_selected_objects.begin(); itr != m_selected_objects.end(); ++itr) {
        SelectedObject* sel_obj = (*itr);

        if (sel_obj->m_obj == sprite) {
            // if only user objects
            if (only_user && !sel_obj->m_user) {
                continue;
            }

            // found
            return true;
        }
    }

    return false;
}

void MouseCursor::Delete_Selected_Objects(void)
{
    for (int i = m_selected_objects.size() - 1; i >= 0; i--) {
        Delete(m_selected_objects[i]->m_obj);
    }

    Clear_Selected_Objects();
}

bool MouseCursor::Get_Snap_Pos(GLPoint& new_pos, int snap, SelectedObject* src_obj)
{
    GLRect src_rect;
    GLRect full_snap_rect;
    GLPoint multiselect_offset;

    // set bounding box for multiple objects
    if (m_selected_objects.size() > 1) {
        src_rect = Get_Selected_Objects_Rect();
        full_snap_rect = GLRect(src_rect.m_x - snap, src_rect.m_y - snap, src_rect.m_w + snap * 2, src_rect.m_h + snap * 2);

        // offset between selected object and bounding box
        multiselect_offset.m_x = src_obj->m_obj->m_start_rect.m_x - src_rect.m_x;
        multiselect_offset.m_y = src_obj->m_obj->m_start_rect.m_y - src_rect.m_y;

        // update the top-left co-ord of the new bounding box using the mouse position
        src_rect.m_x = (m_pos_x - src_obj->m_mouse_offset_x) - multiselect_offset.m_x;
        src_rect.m_y = (m_pos_y - src_obj->m_mouse_offset_y) - multiselect_offset.m_y;
    }
    else {
        src_rect = GLRect(m_pos_x - src_obj->m_mouse_offset_x, m_pos_y - src_obj->m_mouse_offset_y, src_obj->m_obj->m_start_rect.m_w, src_obj->m_obj->m_start_rect.m_h);
        full_snap_rect = GLRect(src_obj->m_obj->m_start_rect.m_x - snap, src_obj->m_obj->m_start_rect.m_y - snap, src_obj->m_obj->m_start_rect.m_w + snap * 2, src_obj->m_obj->m_start_rect.m_h + snap * 2);
    }

    float distance_left = snap + 1;
    float distance_right = snap + 1;
    float distance_top = snap + 1;
    float distance_bottom = snap + 1;
    float distance_best = snap + 1;
    float distance_best_edge = snap + 1;

    // counter for number of snapable objects
    int num_snap_obj = 0;
    Sprite* snap_obj = NULL;

    // check objects for overlap
    for (cSprite_List::iterator itr = m_sprite_manager->objects.begin(); itr != m_sprite_manager->objects.end(); ++itr) {
        Sprite* obj = (*itr);

        // don't check selected objects
        if (Is_Selected_Object(obj, false)) {
            continue;
        }

        // ignore spawned or destroyed objects
        if (obj->m_spawned || obj->m_auto_destroy) {
            continue;
        }

        // ignore enemies
        if (obj->m_sprite_array == ARRAY_ENEMY) {
            continue;
        }

        if (full_snap_rect.Intersects(obj->m_start_rect)) {
            const float obj_distance_left = fabs(src_rect.m_x - (obj->m_start_rect.m_x + obj->m_start_rect.m_w));
            const float obj_distance_right = fabs((src_rect.m_x + src_rect.m_w) - obj->m_start_rect.m_x);
            const float obj_distance_top = fabs(src_rect.m_y - (obj->m_start_rect.m_y + obj->m_start_rect.m_h));
            const float obj_distance_bottom = fabs((src_rect.m_y + src_rect.m_h) - obj->m_start_rect.m_y);
            float obj_distance_best;

            if (obj_distance_left < obj_distance_right) {
                obj_distance_best = obj_distance_left;
            }
            else {
                obj_distance_best = obj_distance_right;
            }

            if (obj_distance_top < obj_distance_best) {
                obj_distance_best = obj_distance_top;
            }

            if (obj_distance_bottom < obj_distance_best) {
                obj_distance_best = obj_distance_bottom;
            }

            // found a better snap object
            if (obj_distance_best <= distance_best) {
                // -- second round of testing --
                // update count of snapable objects
                num_snap_obj++;

                const float obj_distance_left_to_left = fabs(src_rect.m_x - obj->m_start_rect.m_x);
                const float obj_distance_right_to_right = fabs((src_rect.m_x + src_rect.m_w) - (obj->m_start_rect.m_x + obj->m_start_rect.m_w));
                const float obj_distance_top_to_top = fabs(src_rect.m_y - obj->m_start_rect.m_y);
                const float obj_distance_bottom_to_bottom = fabs((src_rect.m_y + src_rect.m_h) - (obj->m_start_rect.m_y + obj->m_start_rect.m_h));
                float obj_distance_best_edge;

                // look for closest edge
                if (obj_distance_left_to_left < obj_distance_right_to_right) {
                    obj_distance_best_edge = obj_distance_left_to_left;
                }
                else {
                    obj_distance_best_edge = obj_distance_right_to_right;
                }
                if (obj_distance_top_to_top < distance_best_edge) {
                    obj_distance_best_edge = obj_distance_top_to_top;
                }
                if (obj_distance_bottom_to_bottom < obj_distance_best_edge) {
                    obj_distance_best_edge = obj_distance_bottom_to_bottom;
                }

                // found a better edge
                if (obj_distance_best_edge < distance_best_edge) {
                    distance_best_edge = obj_distance_best_edge;
                }
                // if not the better edge and more than one snapable object available
                else if (num_snap_obj > 1) {
                    continue;
                }

                snap_obj = obj;
                distance_left = obj_distance_left;
                distance_right = obj_distance_right;
                distance_top = obj_distance_top;
                distance_bottom = obj_distance_bottom;
                distance_best = obj_distance_best;
            }
        }
    }

    // if no object for snapping found
    if (!snap_obj) {
        return false;
    }

    const GLRect snap_obj_rect = snap_obj->m_start_rect;

    // snap to colliding object
    // vertical
    if ((distance_top < distance_left && distance_top < distance_right) || (distance_bottom < distance_left && distance_bottom < distance_right)) {
        // out of snap range
        if (distance_top > snap && distance_bottom > snap) {
            new_pos.m_y = src_rect.m_y;
        }
        // snap bottom to top edge
        else if (distance_top > distance_bottom) {
            new_pos.m_y = snap_obj_rect.m_y - src_rect.m_h;
        }
        // snap top to bottom edge
        else {
            new_pos.m_y = snap_obj_rect.m_y + snap_obj_rect.m_h;
        }

        const float distance_left_to_left = fabs(src_rect.m_x - snap_obj_rect.m_x);
        const float distance_right_to_right = fabs((src_rect.m_x + src_rect.m_w) - (snap_obj_rect.m_x + snap_obj_rect.m_w));

        // out of snap range
        if (distance_left_to_left > snap && distance_right_to_right > snap) {
            if (distance_left > snap && distance_right > snap) {
                new_pos.m_x = src_rect.m_x;
            }
            // snap left corner to right corner
            else if (distance_left < distance_right) {
                new_pos.m_x = snap_obj_rect.m_x + snap_obj_rect.m_w;
            }
            // snap right corner to left corner
            else {
                new_pos.m_x = snap_obj_rect.m_x - src_rect.m_w;
            }
        }
        // snap left to left edge
        else if (distance_left_to_left < distance_right_to_right) {
            new_pos.m_x = snap_obj_rect.m_x;
        }
        // snap right to right edge
        else {
            new_pos.m_x = snap_obj_rect.m_x + snap_obj_rect.m_w - src_rect.m_w;
        }
    }
    // horizontal
    else {
        // out of snap range
        if (distance_left > snap && distance_right > snap) {
            new_pos.m_x = src_rect.m_x;
        }
        // snap right to left edge
        else if (distance_left > distance_right) {
            new_pos.m_x = snap_obj_rect.m_x - src_rect.m_w;
        }
        // snap left to right edge
        else {
            new_pos.m_x = snap_obj_rect.m_x + snap_obj_rect.m_w;
        }

        const float distance_top_to_top = fabs(src_rect.m_y - snap_obj_rect.m_y);
        const float distance_bottom_to_bottom = fabs((src_rect.m_y + src_rect.m_h) - (snap_obj_rect.m_y + snap_obj_rect.m_h));

        // out of snap range
        if (distance_top_to_top > snap && distance_bottom_to_bottom > snap) {
            if (distance_top > snap && distance_bottom > snap) {
                new_pos.m_y = src_rect.m_y;
            }
            // snap top corner to bottom corner
            else if (distance_top < distance_bottom) {
                new_pos.m_y = snap_obj_rect.m_y + snap_obj_rect.m_h;
            }
            // snap bottom corner to top corner
            else {
                new_pos.m_y = snap_obj_rect.m_y - src_rect.m_h;
            }
        }
        // snap top to top edge
        else if (distance_top_to_top < distance_bottom_to_bottom) {
            new_pos.m_y = snap_obj_rect.m_y;
        }
        // snap bottom to bottom edge
        else {
            new_pos.m_y = snap_obj_rect.m_y + snap_obj_rect.m_h - src_rect.m_h;
        }
    }

    new_pos.m_x += src_obj->m_mouse_offset_x + multiselect_offset.m_x;
    new_pos.m_y += src_obj->m_mouse_offset_y + multiselect_offset.m_y;

    return true;
}

void MouseCursor::Update_Snap_Pos(void)
{
    if (m_snap_to_object_mode && m_left && m_hovering_object->m_obj) {
        m_snap_pos_available = Get_Snap_Pos(m_snap_pos, 10, m_hovering_object);
    }
}

void MouseCursor::Toggle_Snap_Mode(void)
{
    m_snap_to_object_mode = !m_snap_to_object_mode;

    if (m_snap_to_object_mode) {
        gp_hud->Set_Text(_("Snap to object mode enabled"));
    }
    else {
        gp_hud->Set_Text(_("Snap to object mode disabled"));
    }
}

void MouseCursor::Set_Active_Object(Sprite* sprite)
{
    // clear existing
    Clear_Active_Object();

    if (sprite) {
        m_active_object = sprite;
        m_active_object->Editor_Activate();
    }
}

void MouseCursor::Clear_Active_Object(void)
{
    if (!m_active_object) {
        return;
    }

    m_active_object->Editor_Deactivate();

    m_active_object = NULL;
}

Sprite* MouseCursor::Copy(const Sprite* copy_object, float px, float py) const
{
    if (!copy_object) {
        return NULL;
    }

    // only copy in editor mode
    if (!editor_enabled) {
        cerr << "Warning: No editor enabled for copy object: " << copy_object->Create_Name() << endl;
        return NULL;
    }

    // if invalid
    if (!copy_object->Is_Sprite_Managed()) {
        cerr << "Warning : MouseCursor copy : invalid object array : " << copy_object->m_sprite_array << endl;
        return NULL;
    }

    // copy
    Sprite* new_sprite = copy_object->Copy();

    // failed to copy
    if (!new_sprite) {
        TSC_DEBUG_LOG("Warning : Mouse object copying failed for " << copy_object->Create_Name() << "\n");
        return NULL;
    }

    // set sprite manager
    new_sprite->Set_Sprite_Manager(m_sprite_manager);
    // set position
    new_sprite->Set_Pos(px, py, true);
    // add it
    m_sprite_manager->Add(new_sprite);

    return new_sprite;
}

void MouseCursor::Delete(Sprite* sprite)
{
    // if invalid
    if (!sprite || !sprite->Is_Sprite_Managed()) {
        return;
    }

    // if this can not be auto-deleted
    if (sprite->m_disallow_managed_delete) {
        return;
    }

    // deactivate active object
    if (m_active_object == sprite) {
        Double_Click(false);
    }

    // remove if current player active item object
    if (pLevel_Player->m_active_object == sprite) {
        pLevel_Player->m_active_object = NULL;
    }

    // remove selected object
    Remove_Selected_Object(sprite);
    // remove copy object
    Remove_Copy_Object(sprite);

    // delete object
    if (editor_enabled) {
        sprite->Destroy();
    }
}

void MouseCursor::Set_Object_Position(SelectedObject* sel_obj)
{
    // if in snap mode and snap available
    if (m_snap_to_object_mode && m_snap_pos_available) {
        sel_obj->m_obj->Set_Pos(m_snap_pos.m_x - sel_obj->m_mouse_offset_x, m_snap_pos.m_y - sel_obj->m_mouse_offset_y, true);
    }
    else {
        // set new position
        sel_obj->m_obj->Set_Pos(static_cast<float>(static_cast<int>(m_pos_x) - sel_obj->m_mouse_offset_x), static_cast<float>(static_cast<int>(m_pos_y) - sel_obj->m_mouse_offset_y), true);
    }
}

void MouseCursor::Draw_Object_Rects(void)
{
    // current hover rect
    GLRect hover_rect;
    // current object color
    Color obj_color = white;

    if (!m_left && m_hovering_object->m_obj) {
        hover_rect.m_x = m_hovering_object->m_obj->m_start_rect.m_x;
        hover_rect.m_y = m_hovering_object->m_obj->m_start_rect.m_y;
        hover_rect.m_w = m_hovering_object->m_obj->m_start_rect.m_w;
        hover_rect.m_h = m_hovering_object->m_obj->m_start_rect.m_h;

        // get object color
        obj_color = Get_Massive_Type_Color(m_hovering_object->m_obj->m_massive_type);

        // create request
        RectRequest* request = new RectRequest();
        request->m_no_camera = false;
        pVideo->Draw_Rect(&hover_rect, 0.6f, &obj_color, request);

        if (m_fastcopy_mode) {
            request->m_color.alpha = 64;
        }
        // not fastcopy
        else {
            // not filled
            request->m_filled = false;
            request->m_line_width = 2.0f;
        }

        // add request
        pRenderer->Add(request);
    }


    // draw selected objects if not left mouse is pressed, shift selection or mouse selection
    if (!m_left || (pKeyboard->Is_Shift_Down() && !pKeyboard->Is_Ctrl_Down()) || m_selection_mode) {
        obj_color = white;

        for (SelectedObjectList::iterator itr = m_selected_objects.begin(); itr != m_selected_objects.end(); ++itr) {
            Sprite* object = (*itr)->m_obj;

            // check if visible on screen or mouse object
            if (!object->Is_Visible_On_Screen() || object == m_hovering_object->m_obj) {
                continue;
            }

            hover_rect.m_x = object->m_start_rect.m_x;
            hover_rect.m_y = object->m_start_rect.m_y;
            hover_rect.m_w = object->m_start_rect.m_w;
            hover_rect.m_h = object->m_start_rect.m_h;

            // object color
            obj_color = Get_Massive_Type_Color(object->m_massive_type);

            // z position
            float pos_z = 0.5f;

            // different z position for other massive type
            if (object->m_massive_type == MASS_HALFMASSIVE) {
                pos_z += 0.001f;
            }
            else if (object->m_massive_type == MASS_MASSIVE) {
                pos_z += 0.002f;
            }
            else if (object->m_massive_type == MASS_CLIMBABLE) {
                pos_z += 0.003f;
            }

            // create request
            RectRequest* rect_request = new RectRequest();
            rect_request->m_no_camera = false;
            pVideo->Draw_Rect(&hover_rect, pos_z, &obj_color, rect_request);

            rect_request->m_line_width = 2.0f;
            // not filled
            rect_request->m_filled = false;
            // with stipple
            rect_request->m_stipple_pattern = 0xAAAA;

            // add request
            pRenderer->Add(rect_request);
        }
    }

    // draw bounding box if multiple objects snapped at once
    if (m_left && m_snap_to_object_mode && m_selected_objects.size() > 1) {
        // create request
        RectRequest* rect_request = new RectRequest();
        GLRect sel_rect = Get_Selected_Objects_Rect();
        rect_request->m_no_camera = false;
        pVideo->Draw_Rect(sel_rect.m_x, sel_rect.m_y, sel_rect.m_w, sel_rect.m_h, 0.51f, &lightgrey, rect_request);

        // not filled
        rect_request->m_filled = false;

        // add request
        pRenderer->Add(rect_request);
    }
}

void MouseCursor::Start_Selection(void)
{
    Clear_Hovered_Object();
    m_selection_mode = true;
    m_selection_rect.m_x = m_pos_x;
    m_selection_rect.m_y = m_pos_y;
}

void MouseCursor::End_Selection(void)
{
    if (m_selection_mode) {
        m_selection_mode = false;

        if (m_dragmode == DRAGMODE_SECRETAREA && Game_Mode == MODE_LEVEL) {
            // Insert secret area into the level
            SecretArea* secarea = new SecretArea(pActive_Level->m_sprite_manager);
            secarea->Set_Rect(m_normalized_selection_rect);
            pActive_Level->m_sprite_manager->Add(secarea);

            // Attach it to the cursor for positioning
            Add_Selected_Object(secarea, true);
        }
    }

    Update_Position();
}

void MouseCursor::Update_Selection(void)
{
    if (!m_selection_mode) {
        return;
    }

    m_selection_rect.m_w = m_pos_x - m_selection_rect.m_x;
    m_selection_rect.m_h = m_pos_y - m_selection_rect.m_y;

    // create collision checking rect
    GLRect rect = GLRect(m_selection_rect.m_x, m_selection_rect.m_y, 0.0f, 0.0f);

    // negative to positive
    if (m_selection_rect.m_w < 0.0f) {
        rect.m_x = m_selection_rect.m_x + m_selection_rect.m_w;
        rect.m_w = -m_selection_rect.m_w;
    }
    // positive
    else {
        rect.m_w = m_selection_rect.m_w;
    }

    // negative to positive
    if (m_selection_rect.m_h < 0.0f) {
        rect.m_y = m_selection_rect.m_y + m_selection_rect.m_h;
        rect.m_h = -m_selection_rect.m_h;
    }
    // positive
    else {
        rect.m_h = m_selection_rect.m_h;
    }

    // if rect is below minimum
    if (rect.m_w < 2.0f && rect.m_h < 2.0f) {
        return;
    }

    // Preserve result
    m_normalized_selection_rect = rect;

    if (m_dragmode == DRAGMODE_SELECTION) {
        // only clear if not shift is pressed
        if (!(pKeyboard->Is_Shift_Down() && !pKeyboard->Is_Ctrl_Down())) {
            Clear_Selected_Objects();
        }

        // add selected objects
        for (cSprite_List::iterator itr = m_sprite_manager->objects.begin(); itr != m_sprite_manager->objects.end(); ++itr) {
            Sprite* obj = (*itr);

            // don't check spawned/destroyed objects
            if (obj->m_spawned || obj->m_auto_destroy) {
                continue;
            }

            // if it doesn't collide with the rect
            if (!rect.Intersects(obj->m_rect)) {
                continue;
            }

            Add_Selected_Object(obj, true);
        }

        if (rect.Intersects(pActive_Player->m_rect)) {
            Add_Selected_Object(pActive_Player, true);
        }
    }

    // ## inner rect
    RectRequest* rect_request = new RectRequest();
    rect_request->m_no_camera = false;
    const float inset = 0.5f / pActive_Camera->Get_View_Zoom();
    pVideo->Draw_Rect(m_selection_rect.m_x + inset, m_selection_rect.m_y + inset, m_selection_rect.m_w, m_selection_rect.m_h, 0.509f, &white, rect_request);

    // not filled
    rect_request->m_filled = false;
    // color
    rect_request->m_color.alpha = 128;

    // add request
    pRenderer->Add(rect_request);

    // ## outer rect
    // create request
    rect_request = new RectRequest();
    rect_request->m_no_camera = false;
    pVideo->Draw_Rect(m_selection_rect.m_x, m_selection_rect.m_y, m_selection_rect.m_w, m_selection_rect.m_h, 0.51f, &lightblue, rect_request);

    // not filled
    rect_request->m_filled = false;

    // add request
    pRenderer->Add(rect_request);
}

void MouseCursor::Toggle_Mover_Mode(void)
{
    m_mover_mode = !m_mover_mode;

    m_mover_center_x = m_x * global_upscalex;
    m_mover_center_y = m_y * global_upscaley;

    if (m_mover_mode) {
        CEGUI::System::getSingleton().getDefaultGUIContext().getMouseCursor().setImage("TSCLook256/MouseMoveCursor");
    }
    else {
        CEGUI::System::getSingleton().getDefaultGUIContext().getMouseCursor().setImage("TSCLook256/MouseArrow");
    }
}

void MouseCursor::Mover_Update(int move_x, int move_y)
{
    if (!m_mover_mode) {
        return;
    }

    // mouse moves the camera
    const float zoom = pActive_Camera->Get_View_Zoom();
    pActive_Camera->Move((move_x - m_mover_center_x) / zoom, (move_y - m_mover_center_y) / zoom);

    // keep mouse at it's position
    sf::Vector2i center(m_mover_center_x, m_mover_center_y);
    sf::Mouse::setPosition(center, *pVideo->mp_window);

    while (std::optional<sf::Event> opt_event = pVideo->PollEvent()) {
        const sf::Event& inEvent = *opt_event;

        if (const auto* mouseButtonPressed = inEvent.getIf<sf::Event::MouseButtonPressed>()) {
            if (mouseButtonPressed->button == sf::Mouse::Button::Middle) {
                m_mover_mode = false;
            }
        }
        else if (const auto* keyPressed = inEvent.getIf<sf::Event::KeyPressed>()) {
            m_mover_mode = false;
            pKeyboard->Key_Down(inEvent);
        }
        else if (inEvent.is<sf::Event::Closed>()) {
            game_exit = true;
        }
    }
}

void MouseCursor::Set_Drag_Mode(DragMode mode)
{
    m_dragmode = mode;
}

void MouseCursor::Editor_Update(void)
{
    if (!editor_enabled) {
        return;
    }

    ObjectCollision* col = Get_First_Editor_Collsion();

    // if no collision
    if (!col) {
        if (!m_left) {
            if (m_hovering_object->m_obj) {
                Clear_Hovered_Object();
            }
        }
        else {
            // no mouse object
            if (!m_hovering_object->m_obj) {
                // clear active object
                Double_Click(false);

                // clear selected objects if no shift is pressed
                if (!(pKeyboard->Is_Shift_Down() && !pKeyboard->Is_Ctrl_Down())) {
                    Clear_Selected_Objects();
                }
            }
        }

        return;
    }

    // set object data
    if (col->m_obj) {
        if ((!m_left || !m_hovering_object->m_obj) && !(pKeyboard->Is_Shift_Down() && !pKeyboard->Is_Ctrl_Down())) {
            Set_Hovered_Object(col->m_obj);
        }
    }

    delete col;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

MouseCursor* pMouseCursor = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
