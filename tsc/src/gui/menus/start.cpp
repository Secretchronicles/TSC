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

#include "../../level/collection_records.hpp"
#include "../../core/global_basic.hpp"
#include "../../gui/menu_data.hpp"
#include "../../audio/audio.hpp"
#include "../../core/game_core.hpp"
#include "../../gui/generic.hpp"
#include "../../overworld/overworld.hpp"
#include "../../overworld/world_editor.hpp"
#include "../../campaign/campaign_manager.hpp"
#include "../../scene/scene.hpp"
#include <set>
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

/* *** *** *** *** *** *** *** *** MenuStart *** *** *** *** *** *** *** *** *** */

MenuStart::MenuStart(void)
    : MenuBase()
{

}

MenuStart::~MenuStart(void)
{

}

void MenuStart::Init(void)
{
    MenuBase::Init();

    m_layout_file = "menu/start.layout";

    HudSprite* hud_sprite = new HudSprite(pMenuCore->m_handler->Get_Overlay_Sprites());
    hud_sprite->Set_Image(pVideo->Get_Surface("menu/items/overworld.png"));
    hud_sprite->Set_Pos(static_cast<float>(game_res_w) / 20, 210);
    m_draw_list.push_back(hud_sprite);

    Init_GUI();
}

void MenuStart::Init_GUI(void)
{
    MenuBase::Init_GUI();

    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    m_gui_window->getChild("window_start")->setText(pMenuCore->m_two_player_start ? UTF8_("Two players") : UTF8_("Start"));

    // Tab Control
    CEGUI::TabControl* tabcontrol = static_cast<CEGUI::TabControl*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main"));
    tabcontrol->activate();

    // events
    tabcontrol->subscribeEvent(CEGUI::TabControl::EventSelectionChanged, CEGUI::Event::Subscriber(&MenuStart::TabControl_Selection_Changed, this));
    tabcontrol->subscribeEvent(CEGUI::Window::EventKeyDown, CEGUI::Event::Subscriber(&MenuStart::TabControl_Keydown, this));

    // ### Campaign ###
    CEGUI::Listbox* listbox_campaigns = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_campaign/listbox_campaigns"));

    // events
    listbox_campaigns->subscribeEvent(CEGUI::Window::EventKeyDown, CEGUI::Event::Subscriber(&Listbox_Keydown));
    listbox_campaigns->subscribeEvent(CEGUI::Window::EventCharacterKey, CEGUI::Event::Subscriber(&Listbox_Character_Key));
    listbox_campaigns->subscribeEvent(CEGUI::Listbox::EventSelectionChanged, CEGUI::Event::Subscriber(&MenuStart::Campaign_Select, this));
    listbox_campaigns->subscribeEvent(CEGUI::Listbox::EventMouseDoubleClick, CEGUI::Event::Subscriber(&MenuStart::Campaign_Select_final_list, this));

    auto* campaign_tab = tabcontrol->getChild("tab_campaign");
    auto* new_campaign = campaign_tab->getChild("button_campaign_new");
    new_campaign->setText(UTF8_("New"));
    new_campaign->subscribeEvent(CEGUI::PushButton::EventClicked,
        [this](const CEGUI::EventArgs&) { return Open_Campaign_Editor(nullptr); });
    auto* edit_campaign = campaign_tab->getChild("button_campaign_edit");
    edit_campaign->setText(UTF8_("Edit"));
    edit_campaign->subscribeEvent(CEGUI::PushButton::EventClicked,
        [this, listbox_campaigns](const CEGUI::EventArgs&) {
            const auto* item = listbox_campaigns->getFirstSelectedItem();
            return item && Open_Campaign_Editor(static_cast<Campaign*>(item->getUserData()));
        });

    // ### World ###
    CEGUI::Listbox* listbox_worlds = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_world/listbox_worlds"));

    // events
    listbox_worlds->subscribeEvent(CEGUI::Window::EventKeyDown, CEGUI::Event::Subscriber(&Listbox_Keydown));
    listbox_worlds->subscribeEvent(CEGUI::Window::EventCharacterKey, CEGUI::Event::Subscriber(&Listbox_Character_Key));
    listbox_worlds->subscribeEvent(CEGUI::Listbox::EventSelectionChanged, CEGUI::Event::Subscriber(&MenuStart::World_Select, this));
    listbox_worlds->subscribeEvent(CEGUI::Listbox::EventMouseDoubleClick, CEGUI::Event::Subscriber(&MenuStart::World_Select_final_list, this));

    auto* button_world_new = static_cast<CEGUI::PushButton*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_world/button_world_new"));
    button_world_new->setText(UTF8_("New"));
    button_world_new->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuStart::Button_World_New_Clicked, this));

    // ### Level ###
    CEGUI::Listbox* listbox_levels = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/listbox_levels"));
    listbox_levels->setSortingEnabled(true);

    // events
    listbox_levels->subscribeEvent(CEGUI::Listbox::EventSelectionChanged, CEGUI::Event::Subscriber(&MenuStart::Level_Select, this));
    listbox_levels->subscribeEvent(CEGUI::Listbox::EventMouseDoubleClick, CEGUI::Event::Subscriber(&MenuStart::Level_Select_Final_List, this));
    listbox_levels->subscribeEvent(CEGUI::Window::EventKeyDown, CEGUI::Event::Subscriber(&Listbox_Keydown));
    listbox_levels->subscribeEvent(CEGUI::Window::EventCharacterKey, CEGUI::Event::Subscriber(&Listbox_Character_Key));

    // Level Buttons
    CEGUI::PushButton* button_new = static_cast<CEGUI::PushButton*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/button_level_new"));
    button_new->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuStart::Button_Level_New_Clicked, this));
    CEGUI::PushButton* button_edit = static_cast<CEGUI::PushButton*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/button_level_edit"));
    button_edit->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuStart::Button_Level_Edit_Clicked, this));
    CEGUI::PushButton* button_delete = static_cast<CEGUI::PushButton*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/button_level_delete"));
    button_delete->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuStart::Button_Level_Delete_Clicked, this));

    // Button Enter
    CEGUI::PushButton* button_enter = static_cast<CEGUI::PushButton*>(p_root->getChild("menu_overworld/button_enter"));
    // Button back
    CEGUI::PushButton* button_back = static_cast<CEGUI::PushButton*>(p_root->getChild("menu_overworld/button_back"));

    // events
    button_enter->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuStart::Button_Enter_Clicked, this));
    button_back->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuStart::Button_Back_Clicked, this));

    Update_Lists();

    // ### I18n ###
    // buttons
    button_new->setText(UTF8_("New"));
    button_edit->setText(UTF8_("Edit"));
    button_delete->setText(UTF8_("Delete"));
    button_enter->setText(UTF8_("Enter"));
    button_back->setText(UTF8_("Back"));

    // several texts
    CEGUI::Window* text = static_cast<CEGUI::Window*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/text_level_select"));
    text->setText(UTF8_("Select Level"));
    text = static_cast<CEGUI::Window*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_campaign/text_campaign_select"));
    text->setText(UTF8_("Select Campaign"));
    text = static_cast<CEGUI::Window*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_world/text_world_select"));
    text->setText(UTF8_("Select Overworld"));
    text = static_cast<CEGUI::Window*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_campaign/text_campaign_description"));
    text->setText(UTF8_("Description"));
    text = static_cast<CEGUI::Window*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_world/text_world_description"));
    text->setText(UTF8_("Description"));

    text = static_cast<CEGUI::Window*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/text_level_info"));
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

void MenuStart::Exit(void)
{
    if (m_campaign_editor) {
        Close_Campaign_Editor();
        return;
    }
    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_MAIN));
    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }
}

void MenuStart::Update(void)
{
    Listbox_Searchbuffer_Update();
    MenuBase::Update();

    if (!m_action) {
        return;
    }

    m_action = false;

    // enter
    Load_Selected();
}

void MenuStart::Draw(void)
{
    MenuBase::Draw();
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

void MenuStart::Get_Levels(const fs::path& dir, bool user_level)
{
    CEGUI::Window* root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();
    auto* list = static_cast<CEGUI::Listbox*>(root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/listbox_levels"));

    for (const char* extension : {".tsclvl", ".smclvl"}) {
        for (const fs::path& path : Get_Directory_Files(dir, extension, false, false)) {
            list->addItem(new LevelListItem(path, user_level));
        }
    }
}

bool MenuStart::Highlight_Level(std::string lvl_name)
{
    if (lvl_name.empty()) {
        return false;
    }

    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // get tab control
    CEGUI::TabControl* tabcontrol = static_cast<CEGUI::TabControl*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main"));

    // select level tab
    tabcontrol->setSelectedTab("tab_level");

    // get levels listbox
    CEGUI::Listbox* listbox_levels = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/listbox_levels"));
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

void MenuStart::Load_Selected(void)
{
    if (m_campaign_editor)
        return;
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // Get Tab Control
    CEGUI::TabControl* tabcontrol = static_cast<CEGUI::TabControl*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main"));

    // Campaign
    if (tabcontrol->getSelectedTabIndex() == 0) {
        CEGUI::Listbox* listbox_campaigns = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_campaign/listbox_campaigns"));
        CEGUI::ListboxItem* item = listbox_campaigns->getFirstSelectedItem();

        if (item) {
            Load_Campaign(static_cast<const Campaign*>(item->getUserData())->m_name);
        }
    }
    // World
    else if (tabcontrol->getSelectedTabIndex() == 1) {
        CEGUI::Listbox* listbox_worlds = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_world/listbox_worlds"));
        CEGUI::ListboxItem* item = listbox_worlds->getFirstSelectedItem();

        if (item) {
            Load_World(static_cast<const Overworld*>(item->getUserData())->Get_Name());
        }
    }
    // Level
    else {
        CEGUI::Listbox* listbox_levels = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/listbox_levels"));
        CEGUI::ListboxItem* item = listbox_levels->getFirstSelectedItem();

        if (item) {
            Load_Level(static_cast<const LevelListItem*>(item)->path);
        }
    }
}

static void Begin_Menu_Game()
{
    Game_Action_Data_Middle.add("reset_save", "1");
    if (pMenuCore->m_two_player_start)
        Game_Action_Data_Middle.add("two_players", "1");
}

void MenuStart::Load_Campaign(std::string name)
{
    if (gp_hud->Get_Points() > 0 && !Box_Question(_("This will reset your current progress.\nContinue ?"))) {
        return;
    }

    Campaign* new_campaign = pCampaign_Manager->Get_from_Name(name);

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
        Begin_Menu_Game();
        Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_RANDOM));
        Game_Action_Data_End.add("screen_fadein_speed", "3");
    }
}

void MenuStart::Load_World(std::string name)
{
    if (gp_hud->Get_Points() > 0 && !Box_Question(_("This will reset your current progress.\nContinue ?"))) {
        return;
    }

    Overworld* new_world = pOverworld_Manager->Get_from_Name(name);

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
        Begin_Menu_Game();
        Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_RANDOM));
        Game_Action_Data_End.add("screen_fadein_speed", "3");
    }
}

bool MenuStart::Load_Level(const fs::path& level_path)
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
    Begin_Menu_Game();
    Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_RANDOM));
    Game_Action_Data_End.add("screen_fadein_speed", "3");

    return true;
}

void MenuStart::Update_Lists(void)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // ### Campaign ###
    CEGUI::Listbox* listbox_campaigns = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_campaign/listbox_campaigns"));
    listbox_campaigns->resetList();

    // campaign names
    for (vector<Campaign*>::const_iterator itr = pCampaign_Manager->objects.begin(); itr != pCampaign_Manager->objects.end(); ++itr) {
        Campaign* campaign = (*itr);

        const char* name = campaign->m_name.c_str();
        if (campaign->m_user == 0)
            name = pgettext_expr("campaign name", name);
        CEGUI::ListboxTextItem* item = new CEGUI::ListboxTextItem(reinterpret_cast<const CEGUI::utf8*>(name));
        item->setUserData(campaign);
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
    CEGUI::Listbox* listbox_worlds = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_world/listbox_worlds"));
    listbox_worlds->resetList();

    // overworld names
    for (vector<Overworld*>::const_iterator itr = pOverworld_Manager->objects.begin(); itr != pOverworld_Manager->objects.end(); ++itr) {
        Overworld* world = *itr;

        if (!world->Is_Visible()) {
#ifdef _DEBUG
            // show all worlds in debug builds
            cout << "Showing invisible world '" << world->Get_Name() << "' because this is a debug build." << endl;
#else
            continue;
#endif
        }

        CEGUI::ListboxTextItem* item = new CEGUI::ListboxTextItem(reinterpret_cast<const CEGUI::utf8*>(world->Get_Display_Name()));
        item->setUserData(world);
        // is in game dir
        if (world->Get_Source() == 0) {
            item->setTextColours(CEGUI::Colour(1, 0.8f, 0.6f));
        }
        // is in user dir
        else if (world->Get_Source() == 1) {
            item->setTextColours(CEGUI::Colour(0.8f, 1, 0.6f));
        }
        // is in both
        else if (world->Get_Source() == 2) {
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
    CEGUI::Listbox* listbox_levels = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/listbox_levels"));
    listbox_levels->resetList();

    // get game level
    Get_Levels(pResource_Manager->Get_Game_Level_Directory(), false);
    // get user level
    Get_Levels(pResource_Manager->Get_User_Level_Directory(), true);
}

bool MenuStart::TabControl_Selection_Changed(const CEGUI::EventArgs& e)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(e);
    CEGUI::TabControl* tabcontrol = static_cast<CEGUI::TabControl*>(windowEventArgs.window);

    if (tabcontrol->getSelectedTabIndex() == 0) {
        static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_campaign/listbox_campaigns"))->activate();
    }
    else if (tabcontrol->getSelectedTabIndex() == 1) {
        static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_world/listbox_worlds"))->activate();
    }
    else if (tabcontrol->getSelectedTabIndex() == 2) {
        static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/listbox_levels"))->activate();
    }

    return true;
}

bool MenuStart::Navigate_Tab(int direction)
{
    if (m_campaign_editor)
        return true;
    auto* tabs = static_cast<CEGUI::TabControl*>(m_gui_window->getChild("window_start/tabcontrol_main"));
    const int next = static_cast<int>(tabs->getSelectedTabIndex()) + direction;
    const int count = static_cast<int>(tabs->getTabCount());
    if (count) {
        tabs->setSelectedTabAtIndex((next + count) % count);
    }
    return true;
}

bool MenuStart::Navigate_List(int direction)
{
    if (m_campaign_editor)
        return true;
    auto* tabs = static_cast<CEGUI::TabControl*>(m_gui_window->getChild("window_start/tabcontrol_main"));
    const auto index = tabs->getSelectedTabIndex();
    const char* names[] = {"listbox_campaigns", "listbox_worlds", "listbox_levels"};
    if (index >= std::size(names)) {
        return false;
    }

    auto* listbox = static_cast<CEGUI::Listbox*>(tabs->getTabContentsAtIndex(index)->getChild(names[index]));
    return Listbox_Move_Selection(*listbox, direction);
}

bool MenuStart::TabControl_Keydown(const CEGUI::EventArgs& e)
{
    const CEGUI::KeyEventArgs& ke = static_cast<const CEGUI::KeyEventArgs&>(e);
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();
    CEGUI::TabControl* tabcontrol = static_cast<CEGUI::TabControl*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main"));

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

bool MenuStart::Open_Campaign_Editor(Campaign* campaign)
{
    if (m_campaign_editor)
        return false;

    m_edited_campaign = campaign;
    m_campaign_editor = Load_Translated_Layout("menu/campaign_editor.layout");
    m_gui_window->addChild(m_campaign_editor);
    m_campaign_editor->setText(campaign ? UTF8_("Edit Campaign") : UTF8_("New Campaign"));
    m_campaign_editor->getChild("name_label")->setText(UTF8_("Name"));
    m_campaign_editor->getChild("type_label")->setText(UTF8_("Start Type"));
    m_campaign_editor->getChild("target_label")->setText(UTF8_("Starting Point"));
    m_campaign_editor->getChild("description_label")->setText(UTF8_("Description"));

    auto* types = static_cast<CEGUI::Combobox*>(m_campaign_editor->getChild("target_type"));
    types->addItem(new CEGUI::ListboxTextItem(UTF8_("Level"), CMP_TARGET_LEVEL));
    types->addItem(new CEGUI::ListboxTextItem(UTF8_("Overworld"), CMP_TARGET_WORLD));
    types->addItem(new CEGUI::ListboxTextItem(UTF8_("Scene"), CMP_TARGET_SCENE));
    const auto type = campaign ? campaign->m_target_type : CMP_TARGET_WORLD;
    auto* selected = types->getListboxItemFromIndex(type);
    types->setItemSelectState(selected, true);
    types->setText(selected->getText());
    Set_Campaign_Targets(type, campaign ? campaign->m_target : "");
    types->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted,
        [this, types](const CEGUI::EventArgs&) {
            if (const auto* item = types->getSelectedItem())
                Set_Campaign_Targets(item->getID());
            return true;
        });

    if (campaign) {
        m_campaign_editor->getChild("campaign_name")->setText(campaign->m_name);
        m_campaign_editor->getChild("description")->setText(campaign->m_description);
    }
    auto* save = m_campaign_editor->getChild("save");
    save->setText(UTF8_("Save"));
    save->subscribeEvent(CEGUI::PushButton::EventClicked,
        [this](const CEGUI::EventArgs&) { return Save_Campaign_Editor(); });
    auto* cancel = m_campaign_editor->getChild("cancel");
    cancel->setText(UTF8_("Cancel"));
    cancel->subscribeEvent(CEGUI::PushButton::EventClicked,
        [this](const CEGUI::EventArgs&) {
            Close_Campaign_Editor();
            return true;
        });

    m_campaign_editor->setModalState(true);
    m_campaign_editor->getChild("campaign_name")->activate();
    return true;
}

void MenuStart::Set_Campaign_Targets(unsigned int type, const std::string& selected)
{
    std::set<std::string> names;
    if (type == CMP_TARGET_WORLD) {
        for (const auto* world : pOverworld_Manager->objects)
            names.insert(world->Get_Name());
    }
    else if (type == CMP_TARGET_LEVEL) {
        auto* levels = static_cast<CEGUI::Listbox*>(
            m_gui_window->getChild("window_start/tabcontrol_main/tab_level/listbox_levels"));
        for (std::size_t i = 0; i < levels->getItemCount(); ++i)
            names.insert(path_to_utf8(static_cast<LevelListItem*>(levels->getListboxItemFromIndex(i))->path.stem()));
    }
    else {
        const auto scenes = Scene::Get_Scene_Names();
        names.insert(scenes.begin(), scenes.end());
    }

    auto* targets = static_cast<CEGUI::Combobox*>(m_campaign_editor->getChild("target"));
    targets->resetList();
    targets->setText("");
    for (const auto& name : names) {
        auto* item = new CEGUI::ListboxTextItem(name);
        targets->addItem(item);
        if (name == selected) {
            targets->setItemSelectState(item, true);
            targets->setText(item->getText());
        }
    }
}

bool MenuStart::Save_Campaign_Editor()
{
    auto* form = m_campaign_editor;
    auto* status = form->getChild("status");
    auto* types = static_cast<CEGUI::Combobox*>(form->getChild("target_type"));
    auto* targets = static_cast<CEGUI::Combobox*>(form->getChild("target"));
    if (!types->getSelectedItem() || !targets->getSelectedItem()) {
        status->setText(UTF8_("Choose a starting point."));
        return true;
    }

    Campaign draft;
    draft.m_name = form->getChild("campaign_name")->getText().c_str();
    string_trim(draft.m_name, ' ');
    if (draft.m_name.empty()) {
        status->setText(UTF8_("Enter a campaign name."));
        return true;
    }

    draft.m_description = form->getChild("description")->getText().c_str();
    // CEGUI appends one newline to the text in a multiline edit box.
    if (!draft.m_description.empty() && draft.m_description.back() == '\n')
        draft.m_description.pop_back();
    draft.m_target_type = static_cast<CampaignTargetType>(types->getSelectedItem()->getID());
    draft.m_target = targets->getSelectedItem()->getText().c_str();

    Campaign* saved;
    try {
        saved = pCampaign_Manager->Save_User_Campaign(std::move(draft), m_edited_campaign,
            pResource_Manager->Get_User_Campaign_Directory());
    }
    catch (const std::invalid_argument&) {
        status->setText(UTF8_("A campaign with this name already exists."));
        return true;
    }
    catch (const std::exception& error) {
        cerr << "Could not save campaign: " << error.what() << endl;
        status->setText(UTF8_("Could not save the campaign."));
        return true;
    }

    Close_Campaign_Editor();
    Update_Lists();
    auto* list = static_cast<CEGUI::Listbox*>(m_gui_window->getChild("window_start/tabcontrol_main/tab_campaign/listbox_campaigns"));
    for (std::size_t i = 0; i < list->getItemCount(); ++i) {
        auto* item = list->getListboxItemFromIndex(i);
        if (item->getUserData() == saved) {
            list->setItemSelectState(item, true);
            list->ensureItemIsVisible(item);
            break;
        }
    }
    return true;
}

void MenuStart::Close_Campaign_Editor()
{
    auto* form = m_campaign_editor;
    m_campaign_editor = nullptr;
    m_edited_campaign = nullptr;
    form->setModalState(false);
    CEGUI::WindowManager::getSingleton().destroyWindow(form);
    m_gui_window->getChild("window_start/tabcontrol_main/tab_campaign/listbox_campaigns")->activate();
}

bool MenuStart::Campaign_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Listbox*>(windowEventArgs.window)->getFirstSelectedItem();
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // description
    auto* editbox_campaign_description = p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_campaign/editbox_campaign_description");

    // set description
    if (item) {
        const auto* campaign = static_cast<const Campaign*>(item->getUserData());
        const char* description = campaign->m_description.c_str();
        if (campaign->m_user == 0 && *description)
            description = pgettext_expr("campaign description", description);
        editbox_campaign_description->setText(reinterpret_cast<const CEGUI::utf8*>(description));
    }
    // clear
    else {
        editbox_campaign_description->setText("");
    }

    return true;
}

bool MenuStart::Campaign_Select_final_list(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Listbox*>(windowEventArgs.window)->getFirstSelectedItem();

    // load campaign
    if (item) {
        Load_Campaign(static_cast<const Campaign*>(item->getUserData())->m_name);
    }

    return true;
}

bool MenuStart::World_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Listbox*>(windowEventArgs.window)->getFirstSelectedItem();
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // description
    CEGUI::Editbox* editbox_world_description = static_cast<CEGUI::Editbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_world/editbox_world_description"));

    // set description
    if (item) {
        // todo : should be from the path not name (more unique)
        const auto* world = static_cast<const Overworld*>(item->getUserData());
        std::string description = world->Get_Comment();
        const auto prefix = Collection::World_Prefix(world->Get_Name());
        const auto& records = pLevel_Manager->m_game_values.global;
        const auto clears = Collection::Read(records, prefix + "levels_cleared");
        if (clears > 0) {
            if (!description.empty())
                description += "\n\n";
            description += _("Levels cleared") + std::string(": ") + std::to_string(clears) + "\n" +
                _("Total of best scores") + std::string(": ") + std::to_string(Collection::Read(records, prefix + "best_score_total"));
        }
        editbox_world_description->setText(reinterpret_cast<const CEGUI::utf8*>(description.c_str()));
    }
    // clear
    else {
        editbox_world_description->setText("");
    }

    return true;
}

bool MenuStart::World_Select_final_list(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Listbox*>(windowEventArgs.window)->getFirstSelectedItem();

    // load world
    if (item) {
        Load_World(static_cast<const Overworld*>(item->getUserData())->Get_Name());
    }

    return true;
}

bool MenuStart::Level_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Listbox*>(windowEventArgs.window)->getFirstSelectedItem();

    auto* info = windowEventArgs.window->getParent()->getChild("text_level_info");
    std::string text;
    if (item) {
        const auto* level = static_cast<const LevelListItem*>(item);
        const auto prefix = Collection::Level_Prefix(path_to_utf8(level->path.stem()), level->user_level);
        const auto& records = pLevel_Manager->m_game_values.global;
        const auto clears = Collection::Read(records, prefix + "completions");
        if (clears > 0) {
            text = _("Best score") + std::string(": ") + std::to_string(Collection::Read(records, prefix + "best_score")) + "\n" +
                _("Red jewels") + std::string(": ") + std::to_string(Collection::Read(records, prefix + "best_red_jewels")) + "\n" +
                _("Exits found") + std::string(": ") + std::to_string(Collection::Read(records, prefix + "exits_found"));
        }
    }
    info->setText(reinterpret_cast<const CEGUI::utf8*>(text.c_str()));

    return true;
}

bool MenuStart::Level_Select_Final_List(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Listbox*>(windowEventArgs.window)->getFirstSelectedItem();

    // load level
    if (item) {
        Load_Level(static_cast<const LevelListItem*>(item)->path);
    }

    return true;
}


bool MenuStart::Button_World_New_Clicked(const CEGUI::EventArgs& event)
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

bool MenuStart::Button_Level_New_Clicked(const CEGUI::EventArgs& event)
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

bool MenuStart::Button_Level_Edit_Clicked(const CEGUI::EventArgs& event)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // Get Selected Level
    CEGUI::Listbox* listbox_levels = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/listbox_levels"));
    CEGUI::ListboxItem* item = listbox_levels->getFirstSelectedItem();

    // load level
    if (item && Load_Level(static_cast<const LevelListItem*>(item)->path)) {
        Game_Action_Data_Middle.add("two_players", "0");
        Game_Action_Data_End.add("activate_editor", "1");
    }

    return true;
}

bool MenuStart::Button_Level_Delete_Clicked(const CEGUI::EventArgs& event)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // Get Selected Level
    CEGUI::Listbox* listbox_levels = static_cast<CEGUI::Listbox*>(p_root->getChild("menu_overworld/window_start/tabcontrol_main/tab_level/listbox_levels"));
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

bool MenuStart::Button_Enter_Clicked(const CEGUI::EventArgs& event)
{
    Load_Selected();
    return true;
}

bool MenuStart::Button_Back_Clicked(const CEGUI::EventArgs& event)
{
    Exit();
    return true;
}

} // namespace TSC
