/***************************************************************************
 * menu.cpp  -  menu handler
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

#include "../core/global_basic.hpp"
#include <cassert>
#include "../gui/menu.hpp"
#include "../gui/menu_data.hpp"
#include "../core/game_core.hpp"
#include "../core/framerate.hpp"
#include "../input/mouse.hpp"
#include "../audio/audio.hpp"
#include "../level/level_player.hpp"
#include "../video/gl_surface.hpp"
#include "../level/level.hpp"
#include "../overworld/overworld.hpp"
#include "../overworld/world_manager.hpp"
#include "../user/preferences.hpp"
#include "../user/savegame/save.hpp"
#include "../user/savegame/save.hpp"
#include <memory>
#include "../input/keyboard.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/global_basic.hpp"

// Music files to play on the title and credits screens.
#define GAME_TITLE_MUSIC "story/theme_2.ogg"
#define GAME_CREDITS_MUSIC "land/hyper_1.ogg"

using namespace std;
namespace TSC {

/* *** *** *** *** *** *** MenuHandler *** *** *** *** *** *** *** *** *** *** *** */

MenuHandler::MenuHandler(void)
    : m_overlay_sprites(std::make_unique<SpriteManager>())
{
    m_background_path = menu_level_path();
    if (fs::is_regular_file(m_background_path))
        m_level = Level::Load_From_File(m_background_path);
    else
        m_level = new Level();

    m_camera = new Camera(m_level->Get_Sprite_Manager());
    m_player = new Sprite(m_overlay_sprites.get());
    m_overlay_sprites->Set_Scene_Player(m_player);
    m_player->Set_Massive_Type(MASS_PASSIVE);
    Reset();

    // TSC logo image
    mp_tsc_logo = new HudSprite(m_overlay_sprites.get());
    mp_tsc_logo->Set_Image(pVideo->Get_Surface("game/logo/logo.png"));
    //mp_tsc_logo->Set_Pos(180.0f, 20.0f);
    mp_tsc_logo->Set_Pos(295.0f, 20.0f);
    mp_tsc_logo->Set_Scale(0.8f);
    mp_tsc_logo->Set_Massive_Type(MASS_FRONT_PASSIVE);
    m_overlay_sprites->Add(mp_tsc_logo); // Lets the sprite manager manage the memory
}

MenuHandler::~MenuHandler(void)
{
    Reset();

    delete m_camera;
    delete m_level;
    delete m_player;
    mp_tsc_logo = NULL;
}

/**
 * Adds a new text item to the menu. If the item is the first item added,
 * it is automatically set active.
 *
 * \param rect
 * Screen area the item occupies. This is used for testing whether the mouse
 * is over the item currently (see Update_Mouse()).
 *
 * \param[in] p_item
 * Object to associate with this menu item. This is what is returned
 * by Get_Active_Item() if the item is active. Set to NULL if you
 * don't need this.
 *
 * \returns
 * The 0-based index number of this menu item in the menu.
 */
int MenuHandler::Add_Menu_Item(sf::FloatRect rect, void* p_item)
{
    m_items.resize(m_items.size() + 1);
    m_items.back().m_rect = rect;
    m_items.back().mp_item = p_item;

    if (m_active == -1 && Get_Size() == 1) {
        Set_Active(0);
    }

    return m_items.size() - 1;
}

void MenuHandler::Reset(void)
{
    m_items.clear();

   // nothing is active
    m_active = -1;
    if (pMenuCore) // is NULL if called from pMenuCore's constructor
        if (pMenuCore->m_menu_data) // NULL before first set
            pMenuCore->m_menu_data->Selected_Item_Changed(m_active);
}

void MenuHandler::Set_Active(int num)
{
    // if not already active and exists
    if (num == m_active || num < 0 || static_cast<unsigned int>(num) >= m_items.size() ) {
        return;
    }

    m_active = num;
    pMenuCore->m_menu_data->Selected_Item_Changed(m_active);
}

void MenuHandler::Update_Mouse(void)
{
    int found = -1;

    // check
    for (unsigned int i = 0; i < m_items.size(); i++) {
        if (m_items[i].m_rect.contains({pMouseCursor->m_x, pMouseCursor->m_y})) {
            found = i;
            break;
        }
    }

    Set_Active(found);
}

void MenuHandler::Update(void)
{
    // level
    m_level->Update();
    // collision and movement handling
    m_level->Get_Sprite_Manager()->Handle_Collision_Items();
}

void MenuHandler::Draw(bool with_background /* = true */)
{
    if (with_background) {
        // draw menu level
        m_level->Draw_Layer_1();
        m_overlay_sprites->Update_Items_Valid_Draw();
        m_overlay_sprites->Draw_Items();
    }
}

/**
 * Returns the pointer associated with the currently active menu item,
 * or, if no item is active, NULL.
 */
void* MenuHandler::Get_Active_Item(void)
{
    if (m_active < 0 || static_cast<unsigned int>(m_active) >= m_items.size()) {
        return NULL;
    }

    return m_items[m_active].mp_item;
}

/**
 * Returns the rectangle of the active item.
 */
sf::FloatRect MenuHandler::Get_Active_Item_Rect(void)
{
    if (m_active < 0 || static_cast<unsigned int>(m_active) >= m_items.size()) {
        return sf::FloatRect();
    }

    return m_items[m_active].m_rect;
}

unsigned int MenuHandler::Get_Size(void) const
{
    return static_cast<unsigned int>(m_items.size());
}

fs::path MenuHandler::menu_level_path()
{
    const auto find_level = [](const std::string& name) {
        const auto filename = name + ".tsclvl";
        auto path = pResource_Manager->Get_User_Level(filename);
        return fs::is_regular_file(path) ? path : pResource_Manager->Get_Game_Level(filename);
    };

    std::string level = pPreferences->m_menu_level;
    if (level.empty() || level == "auto") {
        level = Preferences::m_menu_level_default;
        const int slot = pPreferences->m_last_save_slot;
        if (pSavegame && slot >= 0 && pSavegame->Is_Valid(static_cast<unsigned int>(slot))) {
            try {
                std::unique_ptr<Save> saved(pSavegame->Load(static_cast<unsigned int>(slot)));
                if (saved && saved->m_version > SAVEGAME_VERSION_UNSUPPORTED) {
                    if (saved->m_overworld_active == "World 2")
                        level = "menu_green_1";
                    else if (saved->m_overworld_active == "World 3" || saved->m_overworld_active == "World 4")
                        level = "menu_blue_1";
                }
            }
            catch (const std::exception& error) {
                std::cerr << "Could not select the title scene from save slot " << slot << ": " << error.what() << std::endl;
            }
        }
    }

    auto path = find_level(level);
    return fs::is_regular_file(path) ? path : find_level(Preferences::m_menu_level_default);
}

bool MenuHandler::Refresh_Background()
{
    const auto path = menu_level_path();
    if (path == m_background_path || !fs::is_regular_file(path))
        return false;

    std::unique_ptr<Level> replacement;
    try {
        replacement.reset(Level::Load_From_File(path));
    }
    catch (const std::exception& error) {
        std::cerr << "Could not load a new title scene: " << error.what() << std::endl;
        return false;
    }
    if (!replacement)
        return false;

    auto* previous = m_level;
    m_level = replacement.release();
    m_background_path = path;
    auto* sprites = m_level->Get_Sprite_Manager();
    m_camera->Set_Sprite_Manager(sprites);
    if (pActive_Camera == m_camera)
        pMouseCursor->Set_Editor_Sprite_Manager(sprites);
    delete previous;
    return true;
}

/* *** *** *** *** *** *** *** MenuCore *** *** *** *** *** *** *** *** *** *** */

MenuCore::MenuCore(void)
{
    m_menu_id = MENU_NOTHING;

    m_menu_data = NULL;
    m_handler = new MenuHandler();

    // particle animation
    m_animation_manager = new AnimationManager();

    // left side
    ParticleEmitter* anim = new ParticleEmitter(m_handler->Get_Overlay_Sprites());
    anim->Set_Image_Filename(utf8_to_path("clouds/default_1/1_middle.png"));
    anim->Set_Emitter_Rect(-100, static_cast<float>(-game_res_h), 0, game_res_h * 0.5f);
    anim->Set_Emitter_Time_to_Live(-1);
    anim->Set_Emitter_Iteration_Interval(16);
    anim->Set_Direction_Range(350, 20);
    anim->Set_Time_to_Live(800);
    anim->Set_Fading_Alpha(false);
    anim->Set_Scale(0.2f, 0.2f);
    anim->Set_Color(Color(static_cast<uint8_t>(255), 255, 255, 200), Color(static_cast<uint8_t>(0), 0, 0, 55));
    anim->Set_Speed(0.05f, 0.005f);
    anim->Set_Pos_Z(0.0015f, 0.0004f);

    m_animation_manager->Add(anim);

    // right side
    anim = new ParticleEmitter(m_handler->Get_Overlay_Sprites());
    anim->Set_Image_Filename(utf8_to_path("clouds/default_1/1_middle.png"));
    anim->Set_Emitter_Rect(static_cast<float>(game_res_w) + 100, static_cast<float>(-game_res_h), 0, static_cast<float>(game_res_h) * 0.5f);
    anim->Set_Emitter_Time_to_Live(-1);
    anim->Set_Emitter_Iteration_Interval(16);
    anim->Set_Direction_Range(170, 20);
    anim->Set_Time_to_Live(800);
    anim->Set_Fading_Alpha(false);
    anim->Set_Scale(0.2f, 0.2f);
    anim->Set_Color(Color(static_cast<uint8_t>(255), 255, 255, 200), Color(static_cast<uint8_t>(0), 0, 0, 55));
    anim->Set_Speed(0.05f, 0.005f);
    anim->Set_Pos_Z(0.0015f, 0.0004f);

    m_animation_manager->Add(anim);
}

MenuCore::~MenuCore(void)
{
    Unload();

    delete m_animation_manager;
    delete m_handler;
}

bool MenuCore::Handle_Event(const sf::Event& evt)
{
    if (evt.is<sf::Event::MouseMoved>() || evt.is<sf::Event::MouseEntered>() ||
        evt.is<sf::Event::Resized>()) {
        m_handler->Update_Mouse();
    }

    return false;
}

bool MenuCore::Key_Down(const sf::Event& evt)
{
    const sf::Event::KeyPressed* keyPressed = evt.getIf<sf::Event::KeyPressed>();
    assert(keyPressed); // Caller in Handle_Input_Global() ensures this is a KeyPressed event

    using Key = sf::Keyboard::Key;
    if (keyPressed->code == Key::Left || keyPressed->code == Key::Right) {
        const int direction = keyPressed->code == Key::Left ? -1 : 1;
        if (Navigate_Tab(direction))
            return true;
        if (m_menu_id == MENU_MAIN) {
            Move_Selection(direction);
            return true;
        }
    }

    if (keyPressed->code == sf::Keyboard::Key::PageUp && Navigate_Tab(-1)) {
        return true;
    }
    if (keyPressed->code == sf::Keyboard::Key::PageDown && Navigate_Tab(1)) {
        return true;
    }

    if (keyPressed->code == sf::Keyboard::Key::Down || keyPressed->code == pPreferences->m_key_down) {
        Move_Selection(1);
    }
    else if (keyPressed->code == sf::Keyboard::Key::Up || keyPressed->code == pPreferences->m_key_up) {
        Move_Selection(-1);
    }
    // Activate Button
    else if (keyPressed->code == Key::Enter || keyPressed->scancode == sf::Keyboard::Scancode::NumpadEnter) {
        if (m_menu_data) {
            m_menu_data->Item_Activated(m_handler->m_active);
        }
    }
    // exit
    else if (keyPressed->code == sf::Keyboard::Key::Escape) {
        m_menu_data->Exit();
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

bool MenuCore::Key_Up(const sf::Event& evt)
{
    // nothing yet
    if (false) {
        //
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

void MenuCore::Move_Selection(int direction)
{
    if (m_menu_data && m_menu_data->Navigate_List(direction)) {
        return;
    }

    const int size = static_cast<int>(m_handler->Get_Size());
    if (size > 0) {
        m_handler->Set_Active((m_handler->m_active + direction + size) % size);
    }
}

bool MenuCore::Navigate_Tab(int direction)
{
    return m_menu_data && m_menu_data->Navigate_Tab(direction);
}

bool MenuCore::Joy_Button_Down(unsigned int button)
{
    // Activate button
    if (button == pPreferences->m_joy_button_action) {
        if (m_menu_data) {
            m_menu_data->Item_Activated(m_handler->m_active);
        }
    }
    // exit
    else if (button == pPreferences->m_joy_button_exit) {
        m_menu_data->Exit();
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

bool MenuCore::Joy_Button_Up(unsigned int button)
{
    // nothing yet
    if (false) {
        //
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

bool MenuCore::Mouse_Down(sf::Mouse::Button button)
{
    if (button == sf::Mouse::Button::Left) {
        // The click may arrive without a preceding mouse move over this item.
        m_handler->Update_Mouse();
        sf::FloatRect itemrect = m_handler->Get_Active_Item_Rect();

        if (itemrect.contains({pMouseCursor->m_x, pMouseCursor->m_y})) {
            m_menu_data->Item_Activated(m_handler->m_active);
            return true;
        }
    }
    else {
        // not processed
        return false;
    }

    // button got processed
    return true;
}

bool MenuCore::Mouse_Up(sf::Mouse::Button button)
{
    // not processed
    return false;
}

void MenuCore::Load(const MenuID menu /* = MENU_MAIN */, const GameMode exit_gamemode /* = MODE_NOTHING */)
{
    Unload();
    // reset menu handler
    m_handler->Reset();

    // clear mouse active object
    pMouseCursor->Double_Click(false);

    // default background color to white
    glClearColor(1, 1, 1, 1);

    // Set ID
    m_menu_id = menu;

    // ## Create menu class
    // Main
    if (m_menu_id == MENU_MAIN) {
        if (exit_gamemode == MODE_NOTHING)
            m_handler->Refresh_Background();
        m_menu_data = static_cast<MenuBase*>(new MenuMain());
    }
    // Start
    else if (m_menu_id == MENU_START) {
        m_menu_data = static_cast<MenuBase*>(new MenuStart());
    }
    // Options
    else if (m_menu_id == MENU_OPTIONS) {
        m_menu_data = static_cast<MenuBase*>(new MenuOptions());
    }
    // Load
    else if (m_menu_id == MENU_LOAD) {
        m_menu_data = static_cast<MenuBase*>(new MenuSavegames(false));
    }
    // Save
    else if (m_menu_id == MENU_SAVE) {
        m_menu_data = static_cast<MenuBase*>(new MenuSavegames(true));
    }
    // Credits
    else if (m_menu_id == MENU_CREDITS) {
        m_menu_data = static_cast<MenuBase*>(new MenuCredits(m_handler->Get_TSC_Logo()));
    }

    m_menu_data->Set_Exit_To_Game_Mode(exit_gamemode);
    m_menu_data->Init();
}

void MenuCore::Enter(const GameMode old_mode /* = MODE_NOTHING */)
{
    // Use the frozen scene’s camera while drawing a pause menu.
    const auto resume_mode = m_menu_data ? m_menu_data->m_exit_to_gamemode : MODE_NOTHING;
    if (resume_mode == MODE_LEVEL && pActive_Level)
        pActive_Camera = pLevel_Manager->m_camera;
    else if (resume_mode == MODE_OVERWORLD)
        pActive_Camera = pOverworld_Manager->m_camera;
    else
        pActive_Camera = m_handler->m_camera;
    // set active player
    pActive_Player = m_handler->m_player;

    editor_enabled = false;

    pMouseCursor->Set_Editor_Sprite_Manager(pActive_Camera->m_sprite_manager);
    // show mouse
    pMouseCursor->Set_Active(true);
    // camera
    m_handler->m_camera->Reset_Pos();
    // update animation ( for the valid draw state )
    m_animation_manager->Update();
    // if not entering from another menu
    if (old_mode == MODE_NOTHING || old_mode == MODE_LEVEL || old_mode == MODE_OVERWORLD) {
        // set camera start position
        m_handler->m_camera->Reset_Pos();

        // pre-update animations
        for (SpriteList::iterator itr = m_handler->m_level->Get_Sprite_Manager()->objects.begin(); itr != m_handler->m_level->Get_Sprite_Manager()->objects.end(); ++itr) {
            Sprite* obj = (*itr);

            if (auto* emitter = dynamic_cast<ParticleEmitter*>(obj)) {
                emitter->Pre_Update();
            }
        }

        for (AnimationManager::AnimationList::iterator itr = m_animation_manager->objects.begin(); itr != m_animation_manager->objects.end(); ++itr) {
            Animation* obj = (*itr);

            if (auto* emitter = dynamic_cast<ParticleEmitter*>(obj)) {
                emitter->Pre_Update();
            }
        }

        pFramerate->Update();
    }

    if (m_menu_data) {
        m_menu_data->Enter(old_mode);
    }

    // Do not play the menu music when the menu is entered from
    // within a level.
    // TODO: Also don’t play it when the menu is entered from
    // an overworld.
    if (!pActive_Level || !pActive_Level->Is_Loaded()) {
        if (m_menu_id == MENU_CREDITS)
            pAudio->Play_Music(GAME_CREDITS_MUSIC, true, false, 1500);
        else
            pAudio->Play_Music(GAME_TITLE_MUSIC, true, false, 1500);
    }
}

void MenuCore::Leave(const GameMode next_mode /* = MODE_NOTHING */)
{
    // if not in menu mode
    if (Game_Mode != MODE_MENU) {
        return;
    }

    // hide mouse
    if (!editor_enabled) {
        pMouseCursor->Set_Active(false);
    }

    if (m_menu_data) {
        m_menu_data->Leave(next_mode);
    }
}

void MenuCore::Unload(void)
{
    m_menu_id = MENU_NOTHING;

    if (m_menu_data) {
        delete m_menu_data;
        m_menu_data = NULL;
    }
}

void MenuCore::Update(void)
{
    if (!m_menu_data) {
        return;
    }

    // if not in a level/world
    if (m_menu_data->m_exit_to_gamemode == MODE_NOTHING) {
        m_handler->Update();
    }

    m_menu_data->Update();

    // update performance timer
    pFramerate->m_perf_timer[PERF_UPDATE_MENU]->Update();
}

void MenuCore::Draw(void)
{
    if (!m_menu_data) {
        return;
    }

    m_menu_data->Draw();

    // update performance timer
    pFramerate->m_perf_timer[PERF_DRAW_MENU]->Update();
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

MenuCore* pMenuCore = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
