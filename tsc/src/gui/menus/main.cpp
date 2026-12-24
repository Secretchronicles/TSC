/***************************************************************************
 * main.cpp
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
#include "../../level/level.hpp"
#include "../../level/level_manager.hpp"
#include "../generic.hpp"
#include "../network_window.hpp"
#include "../../core/game_core.hpp"
#include "../../core/main.hpp"
#include "../../core/i18n.hpp"

namespace TSC {

void MenuMain::Init()
{
    MenuBase::Init();
    m_layout_file = "menu/main.layout";
    Init_GUI();
}

void MenuMain::Init_GUI()
{
    MenuBase::Init_GUI();

    auto* version = m_gui_window->getChild("text_version");
    std::string version_text = int_to_string(TSC_VERSION_MAJOR) + "." +
        int_to_string(TSC_VERSION_MINOR) + "." + int_to_string(TSC_VERSION_PATCH);
#ifdef TSC_VERSION_POSTFIX
    version_text += "-" TSC_VERSION_POSTFIX;
#endif
    version->setText(version_text);

    const bool title = m_exit_to_gamemode == MODE_NOTHING;
    m_gui_window->getChild("text_website")->setVisible(title);

    auto* panel = static_cast<CEGUI::TabControl*>(m_gui_window->getChild("panel"));
    auto* page = panel->getTabContentsAtIndex(0);
    page->setText(UTF8_("Menu"));

    const auto add = [this, page](const char* name, const CEGUI::String& label, Action action) {
        auto& windows = CEGUI::WindowManager::getSingleton();
        auto* button = windows.createWindow("TSCLook256/Button", name);
        button->setText(label);
        button->setInheritsAlpha(false);
        button->setAlpha(0.82f);
        button->setProperty("NormalTextColour", "FF49352B");
        button->setProperty("HoverTextColour", "FF271A13");
        page->addChild(button);

        auto* marker = windows.createWindow("TSCLook256/StaticText");
        marker->setText(">");
        marker->setMousePassThroughEnabled(true);
        marker->hide();
        page->addChild(marker);
        m_entries.push_back({button, marker, action});
        auto* handler = pMenuCore->m_handler;
        const int index = handler->Add_Menu_Item(sf::FloatRect(), nullptr);
        button->subscribeEvent(CEGUI::Window::EventMouseEntersArea, [handler, index](const CEGUI::EventArgs&) {
            handler->Set_Active(index);
            return true;
        });
        button->subscribeEvent(CEGUI::PushButton::EventClicked, [this, handler, index](const CEGUI::EventArgs&) {
            handler->Set_Active(index);
            Item_Activated(index);
            return true;
        });
    };

    if (!title)
        add("resume", UTF8_("Resume"), Action::Resume);
    add("start", UTF8_("Start"), Action::Start);
    if (title)
        add("two_players", UTF8_("Two players"), Action::TwoPlayers);
    add("network", UTF8_("Multiplayer"), Action::Network);
    add("options", UTF8_("Options"), Action::Options);
    add("load", UTF8_("Load"), Action::Load);
    if (title)
        add("replay", UTF8_("Open replay"), Action::Replay);
    if (!title)
        add("save", UTF8_("Save"), Action::Save);
    if (m_exit_to_gamemode == MODE_LEVEL && pActive_Level && pActive_Level->Is_Loaded())
        add("leave_level", UTF8_("Leave level"), Action::Leave);
    if (title)
        add("credits", UTF8_("Credits"), Action::Credits);
    add("quit", UTF8_("Quit"), Action::Quit);
    const float row_height = 0.94f / static_cast<float>(m_entries.size());
    const float height = 0.072f + static_cast<float>(m_entries.size()) * 0.083f;
    panel->setHeight(CEGUI::UDim(std::min(height, 0.68f), 0));
    for (std::size_t row = 0; row < m_entries.size(); ++row) {
        auto* button = m_entries[row].button;
        auto* marker = m_entries[row].marker;
        marker->setPosition(CEGUI::UVector2(CEGUI::UDim(0, 0), CEGUI::UDim(0.03f + row * row_height, 0)));
        marker->setSize(CEGUI::USize(CEGUI::UDim(0.10f, 0), CEGUI::UDim(row_height * 0.87f, 0)));
        button->setPosition(CEGUI::UVector2(CEGUI::UDim(0.10f, 0), CEGUI::UDim(0.03f + row * row_height, 0)));
        button->setSize(CEGUI::USize(CEGUI::UDim(0.80f, 0), CEGUI::UDim(row_height * 0.87f, 0)));
    }
}

void MenuMain::Show_Replay_Result(const std::string& result)
{
    auto* label = m_gui_window->getChild("replay_result");
    label->setText(reinterpret_cast<const CEGUI::utf8*>(result.c_str()));
    label->show();
}

void MenuMain::Exit()
{
    if (m_exit_to_gamemode == MODE_LEVEL)
        Game_Action = GA_ENTER_LEVEL;
    else if (m_exit_to_gamemode == MODE_OVERWORLD)
        Game_Action = GA_ENTER_WORLD;
    else
        return;

    Game_Action_Data_Middle.add("unload_menu", "1");
}

void MenuMain::Selected_Item_Changed(int selected)
{
    for (unsigned int row = 0; row < m_entries.size(); ++row) {
        auto* button = m_entries[row].button;
        const bool active = static_cast<int>(row) == selected;
        m_entries[row].marker->setVisible(active);
        button->setAlpha(active ? 1.0f : 0.82f);
        button->setProperty("NormalTextColour", active ? "FF271A13" : "FF49352B");
    }
}

void MenuMain::Update()
{
    MenuBase::Update();
    if (!m_action)
        return;

    m_action = false;
    const auto selected = pMenuCore->m_handler->m_active;
    if (selected < 0 || static_cast<unsigned int>(selected) >= m_entries.size())
        return;

    MenuID next_menu;
    switch (m_entries[selected].action) {
    case Action::Resume:
        Exit();
        return;
    case Action::Start:
    case Action::TwoPlayers:
        pMenuCore->m_two_player_start = m_entries[selected].action == Action::TwoPlayers;
        next_menu = MENU_START;
        break;
    case Action::Options:
        next_menu = MENU_OPTIONS;
        break;
    case Action::Load:
        next_menu = MENU_LOAD;
        break;
    case Action::Replay: {
        const auto filename = Box_Text_Input("", _("Replay file. Space plays, V exports, Esc returns."), false);
        if (!filename.empty() && !game_exit) {
            try {
                Start_Menu_Replay(filename);
            }
            catch (const std::exception& error) {
                Draw_Static_Text(error.what(), &orange);
            }
        }
        return;
    }
    case Action::Network:
        Show_Network_Setup();
        return;
    case Action::Save:
        next_menu = MENU_SAVE;
        break;
    case Action::Credits:
        next_menu = MENU_CREDITS;
        Game_Action_Data_Start.add("music_fadeout", "500");
        break;
    case Action::Leave:
        if (Box_Question(_("Leave this level and abandon the current attempt?")))
            pLevel_Manager->Abandon_Level();
        return;
    case Action::Quit:
        game_exit = true;
        return;
    default:
        return;
    }

    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(next_menu));
    if (m_exit_to_gamemode != MODE_NOTHING)
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
}

} // namespace TSC
