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

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

#include "../core/global_basic.hpp"
#include "../input/mouse.hpp"
#include "../input/keyboard.hpp"
#include "../core/game_core.hpp"
#include "../core/main.hpp"
#include "../level/level_settings.hpp"
#include "../scene/scene.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level_editor.hpp"
#include "../level/level_player.hpp"
#include "../enemies/enemy.hpp"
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
    : MovingSprite(nullptr), m_editor_sprites(sprite_manager)
{

    m_click_counter = 0.0f;

    m_selection_mode = false;
    m_selection_rect = GLRect(0, 0, 0, 0);

    m_hovering_object = new SelectedObject();
    m_active_object = NULL;

    m_snap_to_object_mode = true;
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

void MouseCursor::Set_Editor_Sprite_Manager(SpriteManager* sprites)
{
    m_editor_sprites = sprites;
}

void MouseCursor::Set_Active(bool enabled)
{
    MovingSprite::Set_Active(enabled);
    CEGUI::System::getSingleton().getDefaultGUIContext().getMouseCursor().setVisible(enabled);
}

void MouseCursor::Reset(bool clear_copy_buffer /* = true */)
{
    m_placing_object = nullptr;
    m_paint_brush.reset();
    m_painting = false;
    m_has_paint_cell = false;
    m_paint_edit.clear();
    m_snap_pos_available = false;
    m_current_drag.clear();
    Finalize_Deleted_Objects(m_current_deletion);
    m_current_deletion.clear();
    for (const auto& edit : m_drag_history)
        Finalize_Deleted_Objects(edit);
    m_drag_history.clear();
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
    // CEGUI and the game must use the same window-relative point for each event.
    auto& gui_context = CEGUI::System::getSingleton().getDefaultGUIContext();
    const auto update_event_position = [this, &gui_context](sf::Vector2i position) {
        gui_context.injectMousePosition(static_cast<float>(position.x), static_cast<float>(position.y));
        Update_Position(position);
    };

    if (const auto* resized = ev.getIf<sf::Event::Resized>(); resized && Game_Mode == MODE_MENU) {
        if (resized->size.x == 0 || resized->size.y == 0) {
            return true;
        }

        // A resize can change the title menu item beneath a stationary pointer.
        const auto position = sf::Mouse::getPosition(*pVideo->mp_window);
        if (!sf::IntRect({0, 0}, sf::Vector2i(resized->size)).contains(position)) {
            return true;
        }
        update_event_position(position);
        return false;
    }

    if (ev.is<sf::Event::MouseLeft>()) {
        gui_context.injectMouseLeaves();
        Clear_Hovered_Object();
        return true;
    }
    else if (ev.is<sf::Event::MouseEntered>()) {
        // CEGUI skips same-position move events, including reentry at the old point.
        gui_context.updateWindowContainingMouse();
        update_event_position(sf::Mouse::getPosition(*pVideo->mp_window));
        // The title menu also needs to refresh its hit target on reentry.
        return Game_Mode != MODE_MENU;
    }
    else if (const auto* mouseMoved = ev.getIf<sf::Event::MouseMoved>()) {
        update_event_position(mouseMoved->position);
        return Handle_Mouse_Move(ev);
    }
    else if (const auto* mouseButtonReleased = ev.getIf<sf::Event::MouseButtonReleased>()) {
#ifdef __APPLE__
        if (Game_Mode == MODE_MENU && mouseButtonReleased->button == sf::Mouse::Button::Left)
            m_menu_left.Received(false);
#endif
        update_event_position(mouseButtonReleased->position);
        return Handle_Mouse_Up(mouseButtonReleased->button);
    }
    else if (const auto* mouseButtonPressed = ev.getIf<sf::Event::MouseButtonPressed>()) {
#ifdef __APPLE__
        if (Game_Mode == MODE_MENU && mouseButtonPressed->button == sf::Mouse::Button::Left)
            m_menu_left.Received(true);
#endif
        update_event_position(mouseButtonPressed->position);
        return Handle_Mouse_Down(mouseButtonPressed->button);
    }
    else if (const auto* mouseWheelScrolled = ev.getIf<sf::Event::MouseWheelScrolled>()) {
        if (mouseWheelScrolled->wheel == sf::Mouse::Wheel::Vertical) {
            update_event_position(mouseWheelScrolled->position);
            return Handle_Mouse_Wheel(mouseWheelScrolled->delta);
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
        if (gui_context.injectMouseButtonDown(CEGUI::LeftButton) || gui_context.getModalWindow()) {
            return true;
        }
        m_left = true;
        break;
    }
    case sf::Mouse::Button::Middle: {
        if (gui_context.injectMouseButtonDown(CEGUI::MiddleButton) || gui_context.getModalWindow()) {
            return true;
        }
        m_middle = true;
        break;
    }
    case sf::Mouse::Button::Right: {
        if (gui_context.injectMouseButtonDown(CEGUI::RightButton) || gui_context.getModalWindow()) {
            return true;
        }
        m_right = true;
        break;
    }
    default: {
        break;
    }
    }

    if (button == sf::Mouse::Button::Left && editor_enabled && m_paint_brush && !m_mover_mode) {
        m_painting = true;
        m_has_paint_cell = false;
        Paint_To_Cursor();
        return true;
    }

    // if CEGUI didn't handle it, forward to the current mode
    if (Game_Mode == MODE_LEVEL) {
        // processed by the level
        if (pActive_Level && pActive_Level->Mouse_Down(button)) {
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
    if (gui.injectMouseWheelChange(delta) || gui.getModalWindow())
        return true;

    const auto* window = gui.getWindowContainingMouse();
    if (Game_Mode != MODE_LEVEL || !editor_enabled || m_mover_mode || m_left ||
        (window && !window->isMousePassThroughEnabled()))
        return false;

    pActive_Camera->Zoom_Editor(delta, m_x, m_y);
    return true;
}

bool MouseCursor::Finish_Left_Button_Action()
{
    m_left = false;
    Finish_Object_Drag();
    m_snap_pos_available = false;
    m_placing_object = nullptr;
    const bool finished_painting = m_painting;
    m_painting = false;
    Record_Object_Edit(m_paint_edit);
    return finished_painting;
}

void MouseCursor::Lose_Focus()
{
#ifdef __APPLE__
    m_menu_left.Reset();
#endif
    auto& context = CEGUI::System::getSingleton().getDefaultGUIContext();
    // Cancel widget capture first so a synthetic release cannot click the button.
    while (auto* capture = context.getInputCaptureWindow())
        capture->releaseInput();

    for (const auto button : {CEGUI::LeftButton, CEGUI::MiddleButton, CEGUI::RightButton}) {
        if (context.getSystemKeys().isPressed(CEGUI::SystemKeys::mouseButtonToSystemKey(button)))
            context.injectMouseButtonUp(button);
    }
    context.injectMouseLeaves();

    Finish_Left_Button_Action();
    m_middle = false;
    m_right = false;
    Clear_Hovered_Object();
}

bool MouseCursor::Handle_Mouse_Up(sf::Mouse::Button button)
{
    CEGUI::GUIContext& gui_context = CEGUI::System::getSingleton().getDefaultGUIContext();

    // First submit the button release to CEGUI
    switch (button) {
    case sf::Mouse::Button::Left: {
        const bool finished_painting = Finish_Left_Button_Action();
        if (gui_context.injectMouseButtonUp(CEGUI::LeftButton) || gui_context.getModalWindow() || finished_painting) {
            return true;
        }
    }
    break;
    case sf::Mouse::Button::Middle: {
        m_middle = false;
        if (gui_context.injectMouseButtonUp(CEGUI::MiddleButton) || gui_context.getModalWindow()) {
            return true;
        }
    }
    break;
    case sf::Mouse::Button::Right: {
        m_right = false;
        if (gui_context.injectMouseButtonUp(CEGUI::RightButton) || gui_context.getModalWindow()) {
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
        if (pActive_Level && pActive_Level->Mouse_Up(button)) {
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

Sprite* MouseCursor::Get_Editor_Sprite_Under_Cursor(float px /* = 0.0f */, float py /* = 0.0f */)
{
    if (!m_editor_sprites || m_mover_mode) {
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

    return Find_Editor_Sprite(mouse_rect);
}

Sprite* MouseCursor::Find_Editor_Sprite(const GLRect& mouse_rect)
{
    SpriteList sprite_objects;
    m_editor_sprites->Get_Objects_sorted(sprite_objects, true, true);

    // check objects
    for (SpriteList::reverse_iterator itr = sprite_objects.rbegin(); itr != sprite_objects.rend(); ++itr) {
        Sprite* obj = (*itr);

        // ignore spawned or destroyed objects
        if (obj->m_spawned || obj->m_auto_destroy) {
            continue;
        }

        // Always match against the start position rect (and not the
        // current rect), because that is where the object is drawn in
        // the editor and placed on initial level start.
        if (mouse_rect.Intersects(obj->m_start_rect)) {
            return obj;
        }
    }

    return NULL;
}

void MouseCursor::Update(void)
{
#ifdef __APPLE__
    // A macOS window can receive movement without the corresponding button
    // events. After draining SFML, recover only transitions it missed.
    auto& window = *pVideo->mp_window;
    if (Game_Mode != MODE_MENU || !window.hasFocus()) {
        m_menu_left.Reset();
    }
    else {
        const auto left = sf::Mouse::Button::Left;
        const bool down = sf::Mouse::isButtonPressed(left);
        if (m_menu_left.Missed_Transition(down)) {
            const auto position = sf::Mouse::getPosition(window);
            const auto bounds = sf::IntRect({0, 0}, sf::Vector2i(window.getSize()));
            if (down && bounds.contains(position))
                Handle_Event(sf::Event::MouseButtonPressed{left, position});
            else if (!down)
                Handle_Event(sf::Event::MouseButtonReleased{left, position});
        }
    }
#endif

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
    Update_Position(sf::Mouse::getPosition(*pVideo->mp_window));
}

void MouseCursor::Refresh_Position_From_Last_Input()
{
    Update_Position(m_last_window_position);
}

void MouseCursor::Update_Position(sf::Vector2i window_position)
{
    m_last_window_position = window_position;
    if (!m_mover_mode) {
        const auto position = pVideo->Window_To_Game(sf::Vector2f(window_position));
        m_x = position.x;
        m_y = position.y;
    }

    if (editor_enabled && m_editor_sprites) {
        if (!m_mover_mode) {
            const auto world = pActive_Camera->Screen_To_World(m_x, m_y);
            Set_Pos(world.m_x, world.m_y, true);
        }

        if (m_painting) {
            Paint_To_Cursor();
        }
        else {
            Update_Snap_Pos();
            Update_Hovered_Object();
            Update_Selected_Objects();
        }
    }
    else {
        Set_Pos(m_x, m_y, true);
    }
}

bool MouseCursor::Toggle_Tile_Paint()
{
    if (m_left || m_mover_mode || Game_Mode != MODE_LEVEL)
        return false;
    if (m_paint_brush) {
        m_paint_brush.reset();
        return true;
    }
    if (m_selected_objects.size() != 1)
        return false;

    const Sprite* sprite = m_selected_objects.front()->m_obj;
    if (!sprite || typeid(*sprite) != typeid(Sprite) || !sprite->m_start_image ||
        sprite->m_delete_image || sprite->m_start_rect.m_w < 1 || sprite->m_start_rect.m_h < 1)
        return false;

    m_paint_brush.reset(sprite->Copy());
    return bool(m_paint_brush);
}

void MouseCursor::Paint_To_Cursor()
{
    auto& gui = CEGUI::System::getSingleton().getDefaultGUIContext();
    const auto* window = gui.getWindowContainingMouse();
    if (m_mover_mode || (window && !window->isMousePassThroughEnabled())) {
        m_has_paint_cell = false;
        return;
    }

    const GLRect& grid = m_paint_brush->m_start_rect;
    const sf::Vector2i destination{
        static_cast<int>(std::floor((m_pos_x - grid.m_x) / grid.m_w)),
        static_cast<int>(std::floor((m_pos_y - grid.m_y) / grid.m_h))
    };

    // Fill cells between mouse events, even when the pointer crosses several tiles at once.
    if (!m_has_paint_cell) {
        m_paint_cell = destination;
        m_has_paint_cell = true;
        Paint_Cell(destination);
        return;
    }

    const int dx = std::abs(destination.x - m_paint_cell.x);
    const int dy = -std::abs(destination.y - m_paint_cell.y);
    const int step_x = m_paint_cell.x < destination.x ? 1 : -1;
    const int step_y = m_paint_cell.y < destination.y ? 1 : -1;
    int error = dx + dy;
    while (m_paint_cell != destination) {
        const int doubled_error = 2 * error;
        if (doubled_error >= dy) {
            error += dy;
            m_paint_cell.x += step_x;
        }
        if (doubled_error <= dx) {
            error += dx;
            m_paint_cell.y += step_y;
        }
        Paint_Cell(m_paint_cell);
    }
}

void MouseCursor::Paint_Cell(sf::Vector2i cell)
{
    const Sprite& brush = *m_paint_brush;
    const GLRect& grid = brush.m_start_rect;
    const float dx = cell.x * grid.m_w;
    const float dy = cell.y * grid.m_h;
    const float left = grid.m_x + dx;
    const float top = grid.m_y + dy;

    // Tiles may meet at their edges or overlap artwork on another layer.
    constexpr float tolerance = 0.001f;
    for (const Sprite* sprite : m_editor_sprites->objects) {
        if (sprite->m_auto_destroy || sprite->m_spawned ||
            sprite->m_massive_type != brush.m_massive_type || typeid(*sprite) != typeid(Sprite))
            continue;

        const GLRect& bounds = sprite->m_start_rect;
        if (left + tolerance < bounds.m_x + bounds.m_w &&
            left + grid.m_w > bounds.m_x + tolerance &&
            top + tolerance < bounds.m_y + bounds.m_h &&
            top + grid.m_h > bounds.m_y + tolerance)
            return;
    }

    if (Sprite* tile = Copy(&brush, brush.m_start_pos_x + dx, brush.m_start_pos_y + dy))
        m_paint_edit.push_back({tile, tile->m_uid, {}, {}, EditKind::Add});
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
            auto* sprite = Get_Editor_Sprite_Under_Cursor();

            if (sprite) {
                // Toggle the sprite and its group in the selection.
                if (!Add_Selected_Object(sprite, true)) {
                    for (auto* member : Editor_Group_Members(sprite))
                        Remove_Selected_Object(member);
                }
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

void MouseCursor::Add_Copy_Objects(SpriteList& spritelist)
{
    if (spritelist.empty()) {
        return;
    }

    // insert all objects
    for (SpriteList::iterator itr = spritelist.begin(); itr != spritelist.end(); ++itr) {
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

    SpriteList new_objects;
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

    Record_Added_Objects(new_objects);

    // pasted objects are selected
    Clear_Selected_Objects();
    Add_Selected_Objects(new_objects, true);
}

SpriteList MouseCursor::Editor_Group_Members(Sprite* sprite) const
{
    if (!sprite)
        return {};
    if (sprite->m_editor_group <= 0 || !m_editor_sprites)
        return {sprite};

    SpriteList members;
    for (auto* candidate : m_editor_sprites->objects) {
        if (candidate->m_editor_group == sprite->m_editor_group && !candidate->m_auto_destroy)
            members.push_back(candidate);
    }
    return members;
}

int MouseCursor::Next_Editor_Group() const
{
    std::unordered_set<int> occupied;
    for (auto* candidate : m_editor_sprites->objects) {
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

void MouseCursor::Add_Selected_Objects(SpriteList& spritelist, bool from_user /* = false */)
{
    if (spritelist.empty()) {
        return;
    }

    // insert all objects
    for (SpriteList::iterator itr = spritelist.begin(); itr != spritelist.end(); ++itr) {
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

SpriteList MouseCursor::Get_Selected_Objects(void)
{
    SpriteList spritelist;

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
        Delete(m_selected_objects[i]->m_obj, true);
    }

    Clear_Selected_Objects();
    Record_Object_Edit(m_current_deletion);
}

bool MouseCursor::Get_Snap_Pos(GLPoint& new_pos, float snap, SelectedObject* src_obj)
{
    const Sprite& source = *src_obj->m_obj;
    // Use the entire selection, preserving the offset from its bounds to the grabbed sprite's origin.
    GLRect src_rect = m_selected_objects.size() > 1 ? Get_Selected_Objects_Rect() : source.m_start_rect;
    const GLPoint bounds_to_origin(source.m_start_pos_x - src_rect.m_x, source.m_start_pos_y - src_rect.m_y);

    // Check neighbors at the proposed drag position, even when the pointer moved several pixels in one event.
    src_rect.m_x = static_cast<int>(m_pos_x) - src_obj->m_mouse_offset_x - bounds_to_origin.m_x;
    src_rect.m_y = static_cast<int>(m_pos_y) - src_obj->m_mouse_offset_y - bounds_to_origin.m_y;
    const GLRect full_snap_rect(src_rect.m_x - snap, src_rect.m_y - snap,
                               src_rect.m_w + snap * 2, src_rect.m_h + snap * 2);

    float distance_left = snap + 1;
    float distance_right = snap + 1;
    float distance_top = snap + 1;
    float distance_bottom = snap + 1;
    float distance_best = snap + 1;
    float distance_best_edge = snap + 1;

    Sprite* snap_obj = NULL;

    // check objects for overlap
    for (SpriteList::iterator itr = m_editor_sprites->objects.begin(); itr != m_editor_sprites->objects.end(); ++itr) {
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
            const float obj_distance_best = std::min({obj_distance_left, obj_distance_right,
                                                      obj_distance_top, obj_distance_bottom});

            // Prefer a nearer neighboring edge. Break ties by the closest matching edge.
            if (obj_distance_best <= snap && obj_distance_best <= distance_best) {
                const float obj_distance_best_edge = std::min({
                    fabs(src_rect.m_x - obj->m_start_rect.m_x),
                    fabs((src_rect.m_x + src_rect.m_w) - (obj->m_start_rect.m_x + obj->m_start_rect.m_w)),
                    fabs(src_rect.m_y - obj->m_start_rect.m_y),
                    fabs((src_rect.m_y + src_rect.m_h) - (obj->m_start_rect.m_y + obj->m_start_rect.m_h))
                });
                if (obj_distance_best == distance_best && obj_distance_best_edge >= distance_best_edge)
                    continue;

                distance_best_edge = obj_distance_best_edge;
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

    new_pos.m_x += src_obj->m_mouse_offset_x + bounds_to_origin.m_x;
    new_pos.m_y += src_obj->m_mouse_offset_y + bounds_to_origin.m_y;

    return true;
}

void MouseCursor::Update_Snap_Pos(void)
{
    m_snap_pos_available = false;
    const auto* source = m_hovering_object->m_obj;
    if (!m_snap_to_object_mode || !m_left || !source || m_mover_mode || m_selection_mode)
        return;

    // Clicking an object without moving it must leave it where it is.
    if (m_current_drag.empty() && !m_placing_object &&
        static_cast<int>(m_pos_x) - m_hovering_object->m_mouse_offset_x == source->m_start_pos_x &&
        static_cast<int>(m_pos_y) - m_hovering_object->m_mouse_offset_y == source->m_start_pos_y)
        return;

    m_snap_pos_available = Get_Snap_Pos(m_snap_pos, 3.0f / pActive_Camera->Get_View_Zoom(), m_hovering_object);
}

void MouseCursor::Toggle_Snap_Mode(void)
{
    m_snap_to_object_mode = !m_snap_to_object_mode;
    m_snap_pos_available = false;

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
        if (auto* enemy = dynamic_cast<Enemy*>(sprite); enemy && pLevel_Editor->m_enabled)
            enemy->Add_Ghost_Controls();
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

    if (const auto* player = dynamic_cast<const LevelPlayer*>(copy_object);
        player && player->Is_Local_Partner() && m_editor_sprites->Get_Local_Partner())
        return nullptr;

    // copy
    Sprite* new_sprite = copy_object->Copy();

    // failed to copy
    if (!new_sprite) {
        TSC_DEBUG_LOG("Warning : Mouse object copying failed for " << copy_object->Create_Name() << "\n");
        return NULL;
    }

    // set sprite manager
    new_sprite->Set_Sprite_Manager(m_editor_sprites);
    // set position
    new_sprite->Set_Pos(px, py, true);
    // add it
    m_editor_sprites->Add(new_sprite);

    return new_sprite;
}

void MouseCursor::Delete(Sprite* sprite, bool batch)
{
    // if invalid
    if (!sprite || !sprite->Is_Sprite_Managed()) {
        return;
    }

    // if this can not be auto-deleted
    if (sprite->m_disallow_managed_delete) {
        return;
    }

    if (!editor_enabled || sprite->m_auto_destroy)
        return;

    Detach_Editor_Object(sprite);

    // Keep identifiers, appearance and inbound links available to Undo.
    m_current_deletion.push_back({sprite, sprite->m_uid, {}, {}, EditKind::Delete, sprite->m_active});
    sprite->Clear_Collisions();
    sprite->m_editor_undo_deleted = true;
    sprite->m_auto_destroy = true;
    sprite->Set_Active(false);
    sprite->m_valid_draw = false;
    sprite->m_valid_update = false;
    if (!batch)
        Record_Object_Edit(m_current_deletion);
}

void MouseCursor::Detach_Editor_Object(Sprite* sprite)
{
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
    if (m_hovering_object->m_obj == sprite)
        Clear_Hovered_Object();
    if (m_last_clicked_object == sprite)
        m_last_clicked_object = nullptr;
}

void MouseCursor::Record_Added_Objects(const SpriteList& objects, Sprite* placing)
{
    std::vector<ObjectEdit> edit;
    for (auto* object : objects) {
        if (object)
            edit.push_back({object, object->m_uid, {}, {}, EditKind::Add});
    }
    Record_Object_Edit(edit);
    m_placing_object = placing;
}

void MouseCursor::Record_Added_Object_With_Link(Sprite& added, Sprite& owner,
                                                std::function<void(Sprite&, const Sprite&)> restore_link)
{
    std::vector<ObjectEdit> edit;
    ObjectEdit change{&added, added.m_uid, {}, {}, EditKind::Add};
    change.added_link = AddedObjectLink{&owner, owner.m_uid, std::move(restore_link)};
    edit.push_back(std::move(change));
    Record_Object_Edit(edit);
}

void MouseCursor::Move_Selected_Objects(int dx, int dy)
{
    if (dx == 0 && dy == 0)
        return;

    std::vector<ObjectEdit> edit;
    for (const auto* selected : m_selected_objects) {
        auto* sprite = selected->m_obj;
        const GLPoint before(sprite->m_start_pos_x, sprite->m_start_pos_y);
        const GLPoint after(sprite->m_pos_x + dx, sprite->m_pos_y + dy);
        sprite->Set_Pos(after.m_x, after.m_y, true);
        edit.push_back({sprite, sprite->m_uid, before, after});
    }
    Record_Object_Edit(edit);
}

bool MouseCursor::Rotate_Selected_Tiles()
{
    auto sprites = Get_Selected_Objects();
    if (sprites.empty() && m_hovering_object->m_obj)
        sprites.push_back(m_hovering_object->m_obj);

    std::vector<ObjectEdit> edit;
    for (auto* sprite : sprites) {
        const int before = sprite->m_tile_rotation;
        if (sprite->Rotate_Tile_Clockwise()) {
            ObjectEdit rotation{sprite, sprite->m_uid, {}, {}, EditKind::Rotate};
            rotation.old_rotation = before;
            rotation.new_rotation = sprite->m_tile_rotation;
            edit.push_back(std::move(rotation));
        }
    }

    const bool rotated = !edit.empty();
    Record_Object_Edit(edit);
    return rotated;
}

bool MouseCursor::CollisionState::Matches(const Sprite& sprite) const
{
    return type == sprite.m_massive_type && array == sprite.m_sprite_array &&
           depth == sprite.m_pos_z && editor_depth == sprite.m_editor_pos_z && can_be_ground == sprite.m_can_be_ground;
}

void MouseCursor::Cycle_Selected_Massive_Type()
{
    const auto selection = Get_Selected_Objects();
    if (selection.empty() || !selection.front() || selection.front()->m_sprite_array == ARRAY_LAVA)
        return;

    auto* primary = selection.front();
    MassiveType next;
    switch (primary->m_massive_type) {
    case MASS_FRONT_PASSIVE: next = MASS_MASSIVE; break;
    case MASS_MASSIVE: next = MASS_HALFMASSIVE; break;
    case MASS_HALFMASSIVE: next = MASS_CLIMBABLE; break;
    case MASS_CLIMBABLE: next = MASS_PASSIVE; break;
    case MASS_PASSIVE: next = MASS_FRONT_PASSIVE; break;
    default: return;
    }

    auto& objects = m_editor_sprites->objects;
    const auto object_order = [&objects](const Sprite* sprite) {
        return static_cast<std::size_t>(std::find(objects.begin(), objects.end(), sprite) - objects.begin());
    };
    const auto capture = [&object_order](const Sprite* sprite) {
        return CollisionState{sprite->m_massive_type, sprite->m_sprite_array, sprite->m_pos_z, sprite->m_editor_pos_z,
                              sprite->m_can_be_ground, object_order(sprite)};
    };

    std::vector<ObjectEdit> edit;
    for (auto* sprite : selection) {
        ObjectEdit change{sprite, sprite->m_uid, {}, {}, EditKind::MassiveType};
        change.old_collision = capture(sprite);
        sprite->Set_Massive_Type(sprite == primary ? next : primary->m_massive_type);
        change.new_collision = capture(sprite);
        if (!change.old_collision.Matches(*sprite) || change.old_collision.order != change.new_collision.order)
            edit.push_back(std::move(change));
    }
    Record_Object_Edit(edit);
}

MouseCursor::ArtworkState::ArtworkState(const Sprite& sprite)
    : image(sprite.m_image), start_image(sprite.m_start_image),
      start_width(sprite.m_start_rect.m_w), start_height(sprite.m_start_rect.m_h),
      frames(sprite.m_images), ranges(sprite.m_named_ranges),
      filename(sprite.m_image_filename), name(sprite.m_name), editor_tags(sprite.m_editor_tags),
      current_frame(sprite.m_curr_img), first_frame(sprite.m_anim_img_start),
      last_frame(sprite.m_anim_img_end), animation_counter(sprite.m_anim_counter),
      animation_update(sprite.m_anim_last_update), animated(sprite.m_anim_enabled),
      missing_artwork(sprite.m_missing_artwork)
{
}

void MouseCursor::ArtworkState::Restore(Sprite& sprite) &&
{
    sprite.m_images = std::move(frames);
    sprite.m_named_ranges = std::move(ranges);
    sprite.Set_Image(start_image, true);
    if (image != start_image)
        sprite.Set_Image(image);
    // Set_Image() can promote the current frame to the starting image.
    sprite.m_start_image = start_image;
    sprite.m_start_rect.m_w = start_width;
    sprite.m_start_rect.m_h = start_height;
    sprite.m_image_filename = std::move(filename);
    sprite.m_name = std::move(name);
    sprite.m_editor_tags = std::move(editor_tags);
    sprite.m_curr_img = current_frame;
    sprite.Set_Animation_Image_Range(first_frame, last_frame);
    sprite.m_anim_counter = animation_counter;
    sprite.m_anim_last_update = animation_update;
    sprite.Set_Animation(animated);
    if (missing_artwork) {
        sprite.m_missing_artwork = true;
        sprite.Set_Massive_Type(MASS_PASSIVE);
        sprite.Set_Active(false);
    }
}

bool MouseCursor::Replace_Artwork(const SpriteList& sprites, const fs::path& filename)
{
    if (filename.empty())
        return true;

    bool loaded = true;
    std::vector<ObjectEdit> edit;
    for (auto* sprite : sprites) {
        if (!sprite->Is_Basic_Sprite() || (!sprite->m_missing_artwork && sprite->Get_Artwork_Path() == filename))
            continue;

        // Normal sprite artwork is owned by the image cache. An image the
        // sprite owns itself would be deleted by Set_Artwork().
        auto original = sprite->m_delete_image ? nullptr : std::make_unique<ArtworkState>(*sprite);
        if (!sprite->Set_Artwork(filename)) {
            loaded = false;
            continue;
        }
        if (!original)
            continue;

        ObjectEdit change{sprite, sprite->m_uid, {}, {}, EditKind::Artwork};
        change.old_artwork = std::move(original);
        change.new_artwork = sprite->m_image_filename;
        edit.push_back(std::move(change));
    }
    Record_Object_Edit(edit);
    return loaded;
}

bool MouseCursor::Is_Edit_Object_Present(const Sprite* sprite, int uid) const
{
    const auto& objects = m_editor_sprites->objects;
    if (sprite != pActive_Player && std::find(objects.begin(), objects.end(), sprite) == objects.end())
        return false;

    return sprite->m_uid == uid;
}

void MouseCursor::Finalize_Deleted_Objects(const std::vector<ObjectEdit>& edit)
{
    for (const auto& change : edit) {
        if (change.kind != EditKind::Delete || !Is_Edit_Object_Present(change.sprite, change.uid) || !change.sprite->m_editor_undo_deleted)
            continue;
        change.sprite->m_editor_undo_deleted = false;
        change.sprite->m_auto_destroy = false;
        change.sprite->Destroy();
    }
}

void MouseCursor::Record_Object_Edit(std::vector<ObjectEdit>& edit)
{
    if (edit.empty())
        return;
    constexpr std::size_t history_limit = 64;
    if (m_drag_history.size() == history_limit) {
        Finalize_Deleted_Objects(m_drag_history.front());
        m_drag_history.erase(m_drag_history.begin());
    }
    m_drag_history.push_back(std::move(edit));
    edit.clear();
}

void MouseCursor::Finish_Object_Drag()
{
    auto& drag = m_current_drag;
    drag.erase(std::remove_if(drag.begin(), drag.end(), [this](const ObjectEdit& position) {
        return !Is_Edit_Object_Present(position.sprite, position.uid) || position.sprite->m_auto_destroy ||
               (position.before.m_x == position.after.m_x && position.before.m_y == position.after.m_y);
    }), drag.end());
    Record_Object_Edit(drag);
}

bool MouseCursor::Undo_Object_Edit()
{
    if (m_left || m_drag_history.empty())
        return false;

    auto edit = std::move(m_drag_history.back());
    m_drag_history.pop_back();
    // Validate the entire edit before restoring any member of a group.
    for (const auto& change : edit) {
        bool valid = Is_Edit_Object_Present(change.sprite, change.uid);
        if (valid) {
            switch (change.kind) {
            case EditKind::Delete:
                valid = change.sprite->m_editor_undo_deleted;
                break;
            case EditKind::Move:
                valid = !change.sprite->m_auto_destroy &&
                        change.sprite->m_start_pos_x == change.after.m_x &&
                        change.sprite->m_start_pos_y == change.after.m_y;
                break;
            case EditKind::Rotate:
                valid = !change.sprite->m_auto_destroy &&
                        change.sprite->m_tile_rotation == change.new_rotation;
                break;
            case EditKind::Add:
                valid = !change.sprite->m_auto_destroy;
                break;
            case EditKind::MassiveType:
                valid = !change.sprite->m_auto_destroy && change.new_collision.Matches(*change.sprite);
                break;
            case EditKind::Artwork:
                valid = !change.sprite->m_auto_destroy && !change.sprite->m_delete_image &&
                        change.sprite->m_image_filename == change.new_artwork;
                break;
            }
        }
        if (!valid) {
            Finalize_Deleted_Objects(edit);
            return false;
        }
    }

    for (auto it = edit.rbegin(); it != edit.rend(); ++it) {
        auto& change = *it;
        if (change.kind == EditKind::Delete) {
            change.sprite->m_editor_undo_deleted = false;
            change.sprite->m_auto_destroy = false;
            change.sprite->Set_Active(change.was_active);
            change.sprite->Update_Valid_Draw();
            change.sprite->Update_Valid_Update();
        }
        else if (change.kind == EditKind::Add) {
            Detach_Editor_Object(change.sprite);
            const auto& link = change.added_link;
            if (link && Is_Edit_Object_Present(link->owner, link->uid) && !link->owner->m_auto_destroy)
                link->restore(*link->owner, *change.sprite);
            change.sprite->Destroy();
        }
        else if (change.kind == EditKind::Rotate) {
            change.sprite->Set_Tile_Rotation(change.old_rotation);
        }
        else if (change.kind == EditKind::Artwork) {
            std::move(*change.old_artwork).Restore(*change.sprite);
        }
        else if (change.kind == EditKind::MassiveType) {
            auto* sprite = change.sprite;
            const auto& state = change.old_collision;
            sprite->m_massive_type = state.type;
            sprite->m_sprite_array = state.array;
            sprite->m_pos_z = state.depth;
            sprite->m_editor_pos_z = state.editor_depth;
            sprite->m_can_be_ground = state.can_be_ground;
            // Each type change can move a sprite to the back during the edit.
            auto& objects = m_editor_sprites->objects;
            const auto current = std::find(objects.begin(), objects.end(), sprite);
            if (current != objects.end()) {
                objects.erase(current);
                objects.insert(objects.begin() + std::min(state.order, objects.size()), sprite);
            }
        }
        else {
            change.sprite->Set_Pos(change.before.m_x, change.before.m_y, true);
        }
    }
    Update_Position();
    return true;
}

void MouseCursor::Set_Object_Position(SelectedObject* sel_obj)
{
    auto* sprite = sel_obj->m_obj;
    // Use the nearest snap point when there is one.
    const bool snap = m_snap_to_object_mode && m_snap_pos_available;
    const float x = (snap ? m_snap_pos.m_x : static_cast<int>(m_pos_x)) - sel_obj->m_mouse_offset_x;
    const float y = (snap ? m_snap_pos.m_y : static_cast<int>(m_pos_y)) - sel_obj->m_mouse_offset_y;

    if (m_left && editor_enabled && sprite != m_placing_object) {
        const auto pending = std::find_if(m_current_drag.begin(), m_current_drag.end(),
            [sprite](const ObjectEdit& position) { return position.sprite == sprite; });
        if (pending == m_current_drag.end()) {
            if (sprite->m_start_pos_x != x || sprite->m_start_pos_y != y)
                m_current_drag.push_back({sprite, sprite->m_uid,
                    GLPoint(sprite->m_start_pos_x, sprite->m_start_pos_y), GLPoint(x, y)});
        }
        else {
            pending->after = GLPoint(x, y);
        }
    }

    sprite->Set_Pos(x, y, true);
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

    // Outline the single tile or group while its edges are aligned.
    if (m_left && m_snap_pos_available && m_hovering_object->m_obj) {
        RectRequest* rect_request = new RectRequest();
        const GLRect sel_rect = m_selected_objects.size() > 1
            ? Get_Selected_Objects_Rect() : m_hovering_object->m_obj->m_start_rect;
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
            SecretArea* secarea = new SecretArea(m_editor_sprites);
            secarea->Set_Rect(m_normalized_selection_rect);
            m_editor_sprites->Add(secarea);
            Record_Added_Objects({secarea});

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
        for (SpriteList::iterator itr = m_editor_sprites->objects.begin(); itr != m_editor_sprites->objects.end(); ++itr) {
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

    if (m_mover_mode) {
        m_mover_center_x = m_last_window_position.x;
        m_mover_center_y = m_last_window_position.y;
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

    const sf::Vector2i center(m_mover_center_x, m_mover_center_y);
    const sf::Vector2i position(move_x, move_y);
    if (position == center)
        return;

    const auto delta = pVideo->Window_To_Game(sf::Vector2f(position - center));
    const float zoom = pActive_Camera->Get_View_Zoom();
    pActive_Camera->Move(delta.x / zoom, delta.y / zoom);

    while (!game_exit && m_mover_mode) {
        const auto event = pVideo->PollEvent();
        if (!event)
            break;

        // Discard queued motion before warping the pointer back to the anchor.
        if (event->is<sf::Event::MouseMoved>())
            continue;
        if (const auto* pressed = event->getIf<sf::Event::MouseButtonPressed>()) {
            if (pressed->button == sf::Mouse::Button::Middle)
                Toggle_Mover_Mode();
            continue;
        }
        if (event->is<sf::Event::KeyPressed>())
            Toggle_Mover_Mode();
        Handle_Input_Global(*event);
    }

    if (m_mover_mode && !game_exit) {
        const auto size = pVideo->mp_window->getSize();
        if (size.x > 0 && size.y > 0) {
            m_mover_center_x = std::clamp(m_mover_center_x, 0, static_cast<int>(size.x) - 1);
            m_mover_center_y = std::clamp(m_mover_center_y, 0, static_cast<int>(size.y) - 1);
            sf::Mouse::setPosition({m_mover_center_x, m_mover_center_y}, *pVideo->mp_window);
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

    auto* sprite = Get_Editor_Sprite_Under_Cursor();

    // The cursor is over empty space.
    if (!sprite) {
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

    if ((!m_left || !m_hovering_object->m_obj) && !(pKeyboard->Is_Shift_Down() && !pKeyboard->Is_Ctrl_Down())) {
        Set_Hovered_Object(sprite);
    }
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

MouseCursor* pMouseCursor = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
