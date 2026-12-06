/***************************************************************************
 * start.cpp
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

#include "../../core/global_basic.hpp"
#include "../../gui/menu_data.hpp"
#include "../../audio/audio.hpp"
#include "../../core/game_core.hpp"
#include "../../gui/generic.hpp"
#include "../../overworld/overworld.hpp"
#include "../../overworld/world_editor.hpp"
#include "../../campaign/campaign_manager.hpp"
#include "../../user/preferences.hpp"
#include "../../core/framerate.hpp"
#include "../../level/level.hpp"
#include "../../input/keyboard.hpp"
#include "../../level/level_settings.hpp"
#include "../../level/level_editor.hpp"
#include "../../core/i18n.hpp"
#include "../../core/filesystem/filesystem.hpp"
#include "../../core/filesystem/resource_manager.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** *** cMenu_Start *** *** *** *** *** *** *** *** *** */

cMenu_Start::cMenu_Start(void)
    : cMenu_Base()
{

}

cMenu_Start::~cMenu_Start(void)
{

}

void cMenu_Start::Init(void)
{
    cMenu_Base::Init();

    m_layout_file = "menu/start.layout";

    cHudSprite* hud_sprite = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    hud_sprite->Set_Image(pVideo->Get_Surface("menu/start.png"));
    hud_sprite->Set_Pos(static_cast<float>(game_res_w) * 0.02f, 140);
    m_draw_list.push_back(hud_sprite);
    hud_sprite = new cHudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    hud_sprite->Set_Image(pVideo->Get_Surface("menu/items/overworld.png"));
    hud_sprite->Set_Pos(static_cast<float>(game_res_w) / 20, 210);
    m_draw_list.push_back(hud_sprite);

    Init_GUI();
}

void cMenu_Start::Init_GUI(void)
{
    cMenu_Base::Init_GUI();

    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // Tab Control
    CEGUI::TabControl* tabcontrol = static_cast<CEGUI::TabControl*>(p_root->getChild("menu_overworld/tabcontrol_main"));
    tabcontrol->activate();

    // events
    tabcontrol->subscribeEvent(CEGUI::TabControl::EventSelectionChanged, CEGUI::Event::Subscriber(&cMenu_Start::TabControl_Selection_Changed, this));
    tabcontrol->subscribeEvent(CEGUI::Window::EventKeyDown, CEGUI::Event::Subscriber(&cMenu_Start::TabControl_Keydown, this));

    // ### Campaign ###
    CEGUI::Listbox* listbox_campaigns = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_campaign/listbox_campaigns"));

    // events
    listbox_campaigns->subscribeEvent(CEGUI::Window::EventKeyDown, CEGUI::Event::Subscriber(&Listbox_Keydown));
    listbox_campaigns->subscribeEvent(CEGUI::Window::EventCharacterKey, CEGUI::Event::Subscriber(&Listbox_Character_Key));
    listbox_campaigns->subscribeEvent(CEGUI::Listbox::EventSelectionChanged, CEGUI::Event::Subscriber(&cMenu_Start::Campaign_Select, this));
    listbox_campaigns->subscribeEvent(CEGUI::Listbox::EventMouseDoubleClick, CEGUI::Event::Subscriber(&cMenu_Start::Campaign_Select_final_list, this));

    // ### World ###
    CEGUI::Listbox* listbox_worlds = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_world/listbox_worlds"));

    // events
    listbox_worlds->subscribeEvent(CEGUI::Window::EventKeyDown, CEGUI::Event::Subscriber(&Listbox_Keydown));
    listbox_worlds->subscribeEvent(CEGUI::Window::EventCharacterKey, CEGUI::Event::Subscriber(&Listbox_Character_Key));
    listbox_worlds->subscribeEvent(CEGUI::Listbox::EventSelectionChanged, CEGUI::Event::Subscriber(&cMenu_Start::World_Select, this));
    listbox_worlds->subscribeEvent(CEGUI::Listbox::EventMouseDoubleClick, CEGUI::Event::Subscriber(&cMenu_Start::World_Select_final_list, this));

    auto* button_world_new = static_cast<CEGUI::PushButton*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_world/button_world_new"));
    button_world_new->setText(UTF8_("New"));
    button_world_new->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&cMenu_Start::Button_World_New_Clicked, this));

    // ### Level ###
    CEGUI::Listbox* listbox_levels = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_level/listbox_levels"));
    listbox_levels->setSortingEnabled(true);

    // events
    listbox_levels->subscribeEvent(CEGUI::Listbox::EventSelectionChanged, CEGUI::Event::Subscriber(&cMenu_Start::Level_Select, this));
    listbox_levels->subscribeEvent(CEGUI::Listbox::EventMouseDoubleClick, CEGUI::Event::Subscriber(&cMenu_Start::Level_Select_Final_List, this));
    listbox_levels->subscribeEvent(CEGUI::Window::EventKeyDown, CEGUI::Event::Subscriber(&Listbox_Keydown));
    listbox_levels->subscribeEvent(CEGUI::Window::EventCharacterKey, CEGUI::Event::Subscriber(&Listbox_Character_Key));

    // Level Buttons
    CEGUI::PushButton* button_new = static_cast<CEGUI::PushButton*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_level/button_level_new"));
    button_new->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&cMenu_Start::Button_Level_New_Clicked, this));
    CEGUI::PushButton* button_edit = static_cast<CEGUI::PushButton*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_level/button_level_edit"));
    button_edit->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&cMenu_Start::Button_Level_Edit_Clicked, this));
    CEGUI::PushButton* button_delete = static_cast<CEGUI::PushButton*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_level/button_level_delete"));
    button_delete->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&cMenu_Start::Button_Level_Delete_Clicked, this));

    // Button Enter
    CEGUI::PushButton* button_enter = static_cast<CEGUI::PushButton*>(p_root->getChild("menu_overworld/button_enter"));
    // Button back
    CEGUI::PushButton* button_back = static_cast<CEGUI::PushButton*>(p_root->getChild("menu_overworld/button_back"));

    // events
    button_enter->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&cMenu_Start::Button_Enter_Clicked, this));
    button_back->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&cMenu_Start::Button_Back_Clicked, this));

    Update_Lists();

    // ### I18n ###
    // buttons
    button_new->setText(UTF8_("New"));
    button_edit->setText(UTF8_("Edit"));
    button_delete->setText(UTF8_("Delete"));
    button_enter->setText(UTF8_("Enter"));
    button_back->setText(UTF8_("Back"));

    // several texts
    CEGUI::Window* text = static_cast<CEGUI::Window*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_level/text_level_select"));
    text->setText(UTF8_("Select Level"));
    text = static_cast<CEGUI::Window*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_campaign/text_campaign_select"));
    text->setText(UTF8_("Select Campaign"));
    text = static_cast<CEGUI::Window*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_world/text_world_select"));
    text->setText(UTF8_("Select Overworld"));
    text = static_cast<CEGUI::Window*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_campaign/text_campaign_description"));
    text->setText(UTF8_("Description"));
    text = static_cast<CEGUI::Window*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_world/text_world_description"));
    text->setText(UTF8_("Description"));

    text = static_cast<CEGUI::Window*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_level/text_level_info"));
    // TRANS: The colour names refer to the colours the level names can
    // TRANS: be in. "Game" means the level is shipped by the game,
    // TRANS: "user" means the level has been created by the user.
    text->setText(UTF8_("- Level Colors -\n"
                      "\n"
                      "Orange: Game\n"
                      "Green: User"));

    // Set focus
    listbox_worlds->activate();
}

void cMenu_Start::Exit(void)
{
    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_MAIN));
    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }
}

void cMenu_Start::Update(void)
{
    Listbox_Searchbuffer_Update();
    cMenu_Base::Update();

    if (!m_action) {
        return;
    }

    m_action = false;

    // enter
    Load_Selected();
}

void cMenu_Start::Draw(void)
{
    cMenu_Base::Draw();
    Draw_End();
}

namespace {
class LevelListItem : public CEGUI::ListboxTextItem {
public:
    LevelListItem(const fs::path& path, bool user_level)
        : CEGUI::ListboxTextItem(path_to_utf8(path.stem()) + " (" + (user_level ? _("User") : _("Game")) + ")"),
          path(path), user_level(user_level)
    {
        setTextColours(user_level ? CEGUI::Colour(0.8f, 1, 0.6f) : CEGUI::Colour(1, 0.8f, 0.6f));
        setSelectionColours(CEGUI::Colour(0.33f, 0.33f, 0.33f));
        setSelectionBrushImage("TSCLook256/ListboxSelectionBrush");
    }

    const fs::path path;
    const bool user_level;
};
}

void cMenu_Start::Get_Levels(const fs::path& dir, bool user_level)
{
    CEGUI::Window* root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();
    auto* list = static_cast<CEGUI::Listbox*>(root->getChild("menu_overworld/tabcontrol_main/tab_level/listbox_levels"));

    for (const char* extension : {".tsclvl", ".smclvl"}) {
        for (const fs::path& path : Get_Directory_Files(dir, extension, false, false)) {
            list->addItem(new LevelListItem(path, user_level));
        }
    }
}

bool cMenu_Start::Highlight_Level(std::string lvl_name)
{
    if (lvl_name.empty()) {
        return false;
    }

    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // get tab control
    CEGUI::TabControl* tabcontrol = static_cast<CEGUI::TabControl*>(p_root->getChild("menu_overworld/tabcontrol_main"));

    // select level tab
    tabcontrol->setSelectedTab("tab_level");

    // get levels listbox
    CEGUI::Listbox* listbox_levels = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_level/listbox_levels"));
    // get item
    const fs::path requested = utf8_to_path(lvl_name);
    CEGUI::ListboxItem* list_item = nullptr;
    for (size_t i = 0; i < listbox_levels->getItemCount(); ++i) {
        auto* candidate = static_cast<LevelListItem*>(listbox_levels->getListboxItemFromIndex(i));
        if (candidate->path == requested) {
            list_item = candidate;
            break;
        }
        if (!requested.is_absolute() && candidate->path.stem() == requested
            && (!list_item || candidate->user_level)) {
            list_item = candidate;
        }
    }
    // select level
    if (list_item) {
        listbox_levels->setItemSelectState(list_item, true);
        listbox_levels->ensureItemIsVisible(list_item);
    }
    else {
        return false;
    }

    return true;
}

void cMenu_Start::Load_Selected(void)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // Get Tab Control
    CEGUI::TabControl* tabcontrol = static_cast<CEGUI::TabControl*>(p_root->getChild("menu_overworld/tabcontrol_main"));

    // Campaign
    if (tabcontrol->getSelectedTabIndex() == 0) {
        CEGUI::Listbox* listbox_campaigns = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_campaign/listbox_campaigns"));
        CEGUI::ListboxItem* item = listbox_campaigns->getFirstSelectedItem();

        if (item) {
            Load_Campaign(item->getText().c_str());
        }
    }
    // World
    else if (tabcontrol->getSelectedTabIndex() == 1) {
        CEGUI::Listbox* listbox_worlds = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_world/listbox_worlds"));
        CEGUI::ListboxItem* item = listbox_worlds->getFirstSelectedItem();

        if (item) {
            Load_World(item->getText().c_str());
        }
    }
    // Level
    else {
        CEGUI::Listbox* listbox_levels = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_level/listbox_levels"));
        CEGUI::ListboxItem* item = listbox_levels->getFirstSelectedItem();

        if (item) {
            Load_Level(static_cast<const LevelListItem*>(item)->path);
        }
    }
}

void cMenu_Start::Load_Campaign(std::string name)
{
    if (gp_hud->Get_Points() > 0 && !Box_Question(_("This will reset your current progress.\nContinue ?"))) {
        return;
    }

    cCampaign* new_campaign = pCampaign_Manager->Get_from_Name(name);

    // if not available
    if (!new_campaign) {
        gp_hud->Set_Text(_("Couldn't load campaign ") + name);
    }
    else {
        switch (new_campaign->m_target_type) {
        case CMP_TARGET_LEVEL: // enter level
            Game_Action = GA_ENTER_LEVEL;
            Game_Mode_Type = MODE_TYPE_LEVEL_CUSTOM;
            Game_Action_Data_Middle.add("load_level", new_campaign->m_target.c_str());
            break;
        case CMP_TARGET_WORLD: // enter world
            Game_Action = GA_ENTER_WORLD;
            Game_Action_Data_Middle.add("enter_world", new_campaign->m_target.c_str());
            break;
        case CMP_TARGET_SCENE: // enter scene
            Game_Action = GA_ENTER_SCENE;
            Game_Action_Data_Middle.add("load_scene", new_campaign->m_target.c_str());
            break;
        default:
            gp_hud->Set_Text(_("Couldn't load campaign ") + name);
            break;
        }

        Game_Action_Data_Start.add("music_fadeout", "1000");
        Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_BLACK));
        Game_Action_Data_Start.add("screen_fadeout_speed", "3");
        Game_Action_Data_Middle.add("unload_menu", "1");
        Game_Action_Data_Middle.add("reset_save", "1");
        Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_RANDOM));
        Game_Action_Data_End.add("screen_fadein_speed", "3");
    }
}

void cMenu_Start::Load_World(std::string name)
{
    if (gp_hud->Get_Points() > 0 && !Box_Question(_("This will reset your current progress.\nContinue ?"))) {
        return;
    }

    cOverworld* new_world = pOverworld_Manager->Get_from_Name(name);

    // if not available
    if (!new_world) {
        gp_hud->Set_Text(_("Couldn't load overworld ") + name);
    }
    else {
        // enter world
        Game_Action = GA_ENTER_WORLD;
        Game_Action_Data_Start.add("music_fadeout", "1000");
        Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_BLACK));
        Game_Action_Data_Start.add("screen_fadeout_speed", "3");
        Game_Action_Data_Middle.add("enter_world", name.c_str());
        Game_Action_Data_Middle.add("unload_menu", "1");
        Game_Action_Data_Middle.add("reset_save", "1");
        Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_RANDOM));
        Game_Action_Data_End.add("screen_fadein_speed", "3");
    }
}

bool cMenu_Start::Load_Level(const fs::path& level_path)
{
    if (gp_hud->Get_Points() > 0 && !Box_Question(_("This will reset your current progress.\nContinue ?"))) {
        return false;
    }

    // if not available
    if (!File_Exists(level_path)) {
        pAudio->Play_Sound("error.ogg");
        gp_hud->Set_Text(_("Couldn't load level ") + path_to_utf8(level_path.filename()));
        return false;
    }

    // Disable editor (does nothing if already disabled)
    pLevel_Editor->Disable();

    // enter level
    Game_Action = GA_ENTER_LEVEL;
    Game_Mode_Type = MODE_TYPE_LEVEL_CUSTOM;
    Game_Action_Data_Start.add("music_fadeout", "1000");
    Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_BLACK));
    Game_Action_Data_Start.add("screen_fadeout_speed", "3");
    Game_Action_Data_Middle.add("load_level", path_to_utf8(level_path));
    Game_Action_Data_Middle.add("unload_menu", "1");
    Game_Action_Data_Middle.add("reset_save", "1");
    Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_RANDOM));
    Game_Action_Data_End.add("screen_fadein_speed", "3");

    return true;
}

void cMenu_Start::Update_Lists(void)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // ### Campaign ###
    CEGUI::Listbox* listbox_campaigns = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_campaign/listbox_campaigns"));
    listbox_campaigns->resetList();

    // campaign names
    for (vector<cCampaign*>::const_iterator itr = pCampaign_Manager->objects.begin(); itr != pCampaign_Manager->objects.end(); ++itr) {
        const cCampaign* campaign = (*itr);

        CEGUI::ListboxTextItem* item = new CEGUI::ListboxTextItem(reinterpret_cast<const CEGUI::utf8*>(campaign->m_name.c_str()));
        // is in game dir
        if (campaign->m_user == 0) {
            item->setTextColours(CEGUI::Colour(1, 0.8f, 0.6f));
        }
        // is in user dir
        else if (campaign->m_user == 1) {
            item->setTextColours(CEGUI::Colour(0.8f, 1, 0.6f));
        }
        // is in both
        else if (campaign->m_user == 2) {
            // mix colors
            item->setTextColours(CEGUI::Colour(0.8f, 1, 0.6f), CEGUI::Colour(0.8f, 1, 0.6f), CEGUI::Colour(1, 0.8f, 0.6f), CEGUI::Colour(1, 0.8f, 0.6f));
        }

        item->setSelectionColours(CEGUI::Colour(0.33f, 0.33f, 0.33f));
        item->setSelectionBrushImage("TSCLook256/ListboxSelectionBrush");
        listbox_campaigns->addItem(item);
    }

    // select first item
    if (listbox_campaigns->getItemCount()) {
        listbox_campaigns->setItemSelectState(static_cast<size_t>(0), true);
    }

    // ### World ###
    CEGUI::Listbox* listbox_worlds = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_world/listbox_worlds"));
    listbox_worlds->resetList();

    // overworld names
    for (vector<cOverworld*>::const_iterator itr = pOverworld_Manager->objects.begin(); itr != pOverworld_Manager->objects.end(); ++itr) {
        const cOverworld_description* world = (*itr)->m_description;

        if (!world->m_visible) {
#ifdef _DEBUG
            // show all worlds in debug builds
            cout << "Showing invisible world '" << world->m_name << "' because this is a debug build." << endl;
#else
            continue;
#endif
        }

        CEGUI::ListboxTextItem* item = new CEGUI::ListboxTextItem(reinterpret_cast<const CEGUI::utf8*>(world->m_name.c_str()));
        // is in game dir
        if (world->m_user == 0) {
            item->setTextColours(CEGUI::Colour(1, 0.8f, 0.6f));
        }
        // is in user dir
        else if (world->m_user == 1) {
            item->setTextColours(CEGUI::Colour(0.8f, 1, 0.6f));
        }
        // is in both
        else if (world->m_user == 2) {
            // mix colors
            item->setTextColours(CEGUI::Colour(0.8f, 1, 0.6f), CEGUI::Colour(0.8f, 1, 0.6f), CEGUI::Colour(1, 0.8f, 0.6f), CEGUI::Colour(1, 0.8f, 0.6f));
        }

        item->setSelectionColours(CEGUI::Colour(0.33f, 0.33f, 0.33f));
        item->setSelectionBrushImage("TSCLook256/ListboxSelectionBrush");
        listbox_worlds->addItem(item);
    }

    // select first item
    if (listbox_worlds->getItemCount()) {
        listbox_worlds->setItemSelectState(static_cast<size_t>(0), true);
    }

    // ### Level ###
    CEGUI::Listbox* listbox_levels = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_level/listbox_levels"));
    listbox_levels->resetList();

    // get game level
    Get_Levels(pResource_Manager->Get_Game_Level_Directory(), false);
    // get user level
    Get_Levels(pResource_Manager->Get_User_Level_Directory(), true);
}

bool cMenu_Start::TabControl_Selection_Changed(const CEGUI::EventArgs& e)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(e);
    CEGUI::TabControl* tabcontrol = static_cast<CEGUI::TabControl*>(windowEventArgs.window);

    if (tabcontrol->getSelectedTabIndex() == 0) {
        static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_campaign/listbox_campaigns"))->activate();
    }
    else if (tabcontrol->getSelectedTabIndex() == 1) {
        static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_world/listbox_worlds"))->activate();
    }
    else if (tabcontrol->getSelectedTabIndex() == 2) {
        static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_level/listbox_levels"))->activate();
    }

    return true;
}

bool cMenu_Start::Navigate_Tab(int direction)
{
    auto* tabs = static_cast<CEGUI::TabControl*>(m_gui_window->getChild("tabcontrol_main"));
    const int next = static_cast<int>(tabs->getSelectedTabIndex()) + direction;
    if (next >= 0 && static_cast<size_t>(next) < tabs->getTabCount()) {
        tabs->setSelectedTabAtIndex(next);
    }
    return true;
}

bool cMenu_Start::Navigate_List(int direction)
{
    auto* tabs = static_cast<CEGUI::TabControl*>(m_gui_window->getChild("tabcontrol_main"));
    const auto index = tabs->getSelectedTabIndex();
    const char* names[] = {"listbox_campaigns", "listbox_worlds", "listbox_levels"};
    if (index >= std::size(names)) {
        return false;
    }

    auto* listbox = static_cast<CEGUI::Listbox*>(tabs->getTabContentsAtIndex(index)->getChild(names[index]));
    return Listbox_Move_Selection(*listbox, direction);
}

bool cMenu_Start::TabControl_Keydown(const CEGUI::EventArgs& e)
{
    const CEGUI::KeyEventArgs& ke = static_cast<const CEGUI::KeyEventArgs&>(e);
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();
    CEGUI::TabControl* tabcontrol = static_cast<CEGUI::TabControl*>(p_root->getChild("menu_overworld/tabcontrol_main"));

    // Return
    if (ke.scancode == CEGUI::Key::Return || ke.scancode == CEGUI::Key::NumpadEnter) {
        Load_Selected();
        return true;
    }
    else if (ke.scancode == pKeyboard->SFMLKey_to_CEGUIKey(pPreferences->m_key_left)) {
        return Navigate_Tab(-1);
    }
    else if (ke.scancode == pKeyboard->SFMLKey_to_CEGUIKey(pPreferences->m_key_right)) {
        return Navigate_Tab(1);
    }
    // Shift Tab
    else if (pKeyboard->Is_Shift_Down() && ke.scancode == CEGUI::Key::Tab) {
        // if last tab
        if (tabcontrol->getSelectedTabIndex() + 1 == tabcontrol->getTabCount()) {
            tabcontrol->setSelectedTabAtIndex(0);
        }
        // select next tab
        else {
            tabcontrol->setSelectedTabAtIndex(tabcontrol->getSelectedTabIndex() + 1);
        }

        return true;
    }

    return false;
}

bool cMenu_Start::Campaign_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Listbox*>(windowEventArgs.window)->getFirstSelectedItem();
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // description
    CEGUI::Editbox* editbox_campaign_description = static_cast<CEGUI::Editbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_campaign/editbox_campaign_description"));

    // set description
    if (item) {
        // todo : should be from the filename not name (more unique)
        editbox_campaign_description->setText(reinterpret_cast<const CEGUI::utf8*>(pCampaign_Manager->Get_from_Name(item->getText().c_str())->m_description.c_str()));
    }
    // clear
    else {
        editbox_campaign_description->setText("");
    }

    return true;
}

bool cMenu_Start::Campaign_Select_final_list(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Listbox*>(windowEventArgs.window)->getFirstSelectedItem();

    // load campaign
    if (item) {
        Load_Campaign(item->getText().c_str());
    }

    return true;
}

bool cMenu_Start::World_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Listbox*>(windowEventArgs.window)->getFirstSelectedItem();
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // description
    CEGUI::Editbox* editbox_world_description = static_cast<CEGUI::Editbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_world/editbox_world_description"));

    // set description
    if (item) {
        // todo : should be from the path not name (more unique)
        editbox_world_description->setText(reinterpret_cast<const CEGUI::utf8*>(pOverworld_Manager->Get_from_Name(item->getText().c_str())->m_description->m_comment.c_str()));
    }
    // clear
    else {
        editbox_world_description->setText("");
    }

    return true;
}

bool cMenu_Start::World_Select_final_list(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Listbox*>(windowEventArgs.window)->getFirstSelectedItem();

    // load world
    if (item) {
        Load_World(item->getText().c_str());
    }

    return true;
}

bool cMenu_Start::Level_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Listbox*>(windowEventArgs.window)->getFirstSelectedItem();

    // set level something
    if (item) {
        // todo : needs level manager
    }
    // clear
    else {
        // todo : needs level manager
    }

    return true;
}

bool cMenu_Start::Level_Select_Final_List(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Listbox*>(windowEventArgs.window)->getFirstSelectedItem();

    // load level
    if (item) {
        Load_Level(static_cast<const LevelListItem*>(item)->path);
    }

    return true;
}


bool cMenu_Start::Button_World_New_Clicked(const CEGUI::EventArgs& event)
{
    if (gp_hud->Get_Points() > 0 && !Box_Question(_("This will reset your current progress.\nContinue ?"))) {
        return true;
    }

    if (pWorld_Editor->Function_New()) {
        Game_Mode_Type = MODE_TYPE_DEFAULT;
        Game_Action_Data_Middle.add("unload_menu", "1");
        Game_Action_Data_Middle.add("reset_save", "1");
        Game_Action_Data_End.add("activate_editor", "1");
    }

    return true;
}

bool cMenu_Start::Button_Level_New_Clicked(const CEGUI::EventArgs& event)
{
    if (!pLevel_Editor->Function_New()) {
        // aborted/failed
        return false;
    }

    Game_Mode_Type = MODE_TYPE_LEVEL_CUSTOM;
    Game_Action_Data_Middle.add("unload_menu", "1");
    Game_Action_Data_Middle.add("reset_save", "1");
    Game_Action_Data_End.add("activate_editor", "1");

    return true;
}

bool cMenu_Start::Button_Level_Edit_Clicked(const CEGUI::EventArgs& event)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // Get Selected Level
    CEGUI::Listbox* listbox_levels = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_level/listbox_levels"));
    CEGUI::ListboxItem* item = listbox_levels->getFirstSelectedItem();

    // load level
    if (item && Load_Level(static_cast<const LevelListItem*>(item)->path)) {
        Game_Action_Data_End.add("activate_editor", "1");
    }

    return true;
}

bool cMenu_Start::Button_Level_Delete_Clicked(const CEGUI::EventArgs& event)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // Get Selected Level
    CEGUI::Listbox* listbox_levels = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/tabcontrol_main/tab_level/listbox_levels"));
    CEGUI::ListboxItem* item = listbox_levels->getFirstSelectedItem();

    const auto* level = static_cast<const LevelListItem*>(item);
    if (level && level->user_level) {
        char question[512];
        snprintf(question, sizeof(question), _("Delete %s?"), path_to_utf8(level->path.filename()).c_str());
        if (Box_Question(question)) {
            boost::system::error_code error;
            if (fs::remove(level->path, error)) {
                listbox_levels->removeItem(item);
            }
            else {
                gp_hud->Show_Warning(_("Couldn't delete level ") + path_to_utf8(level->path.filename()));
            }
        }
    }

    return true;
}

bool cMenu_Start::Button_Enter_Clicked(const CEGUI::EventArgs& event)
{
    Load_Selected();
    return true;
}

bool cMenu_Start::Button_Back_Clicked(const CEGUI::EventArgs& event)
{
    Exit();
    return true;
}

} // namespace TSC
