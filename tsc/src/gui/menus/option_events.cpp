/***************************************************************************
 * option_events.cpp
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
#include "../../user/preferences.hpp"
#include "../../input/joystick.hpp"
#include "../../input/mouse.hpp"
#include "../../video/renderer.hpp"
#include "../../video/loading_screen.hpp"
#include "../../video/img_manager.hpp"
#include "../../level/level.hpp"
#include "../../level/level_settings.hpp"
#include "../../core/i18n.hpp"
#include "../../core/math/size.hpp"

using namespace std;

namespace TSC {

bool MenuOptions::Button_Back_Click(const CEGUI::EventArgs& event)
{
    Exit();
    return true;
}

bool MenuOptions::Game_Always_Run_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    bool always_run = false;

    if (item->getText().compare(UTF8_("On")) == 0) {
        always_run = true;
    }

    pPreferences->m_always_run = always_run;

    return true;
}

bool MenuOptions::Game_Camera_Hor_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::Spinner* spinner_camera_hor = static_cast<CEGUI::Spinner*>(windowEventArgs.window);

    pLevel_Manager->m_camera->m_hor_offset_speed = spinner_camera_hor->getCurrentValue();
    pPreferences->m_camera_hor_speed = spinner_camera_hor->getCurrentValue();

    return true;
}

bool MenuOptions::Game_Camera_Ver_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::Spinner* spinner_camera_ver = static_cast<CEGUI::Spinner*>(windowEventArgs.window);

    pLevel_Manager->m_camera->m_ver_offset_speed = spinner_camera_ver->getCurrentValue();
    pPreferences->m_camera_ver_speed = spinner_camera_ver->getCurrentValue();

    return true;
}

bool MenuOptions::Game_Language_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    if (!item || item->getID() >= m_language_codes.size())
        return false;

    // The closed combo box has its own editbox and does not inherit the item's font.
    m_game_combo_language->getEditbox()->setFont(static_cast<CEGUI::ListboxTextItem*>(item)->getFont());
    pPreferences->m_language = m_language_codes[item->getID()];
    return true;
}

bool MenuOptions::Game_Menu_Level_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    pPreferences->m_menu_level = item->getText().c_str();

    return true;
}

bool MenuOptions::Game_Menu_Level_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    pPreferences->m_menu_level = static_cast<CEGUI::Editbox*>(windowEventArgs.window)->getText().c_str();

    return true;
}

bool MenuOptions::Game_Button_Reset_Game_Clicked(const CEGUI::EventArgs& event)
{
    pPreferences->Reset_Game();

    // clear
    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_OPTIONS));
    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }

    return true;
}

bool MenuOptions::Video_Resolution_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    std::string temp = item->getText().c_str();

    // get end of height value if text is after resolution string
    std::string::size_type height_end = temp.find(" ");

    if (height_end == std::string::npos) {
        height_end = temp.length();
    }

    // get resolution
    unsigned int w = string_to_int(temp.substr(0, temp.find("x")));
    unsigned int h = string_to_int(temp.substr(temp.find("x") + 1, height_end));

    // is it supported
    if (!pVideo->Test_Video(w, h, m_vid_bpp)) {
        return false;
    }

    // set new selected resolution
    m_vid_w = w;
    m_vid_h = h;

    return true;
}

bool MenuOptions::Video_Bpp_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    unsigned int bpp = string_to_int(item->getText().c_str());

    if (!pVideo->Test_Video(m_vid_w, m_vid_h, bpp)) {
        return false;
    }

    m_vid_bpp = bpp;

    return true;
}

bool MenuOptions::Video_Fullscreen_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    bool bfullscreen = false;

    if (item->getText().compare(UTF8_("On")) == 0) {
        bfullscreen = true;
    }

    m_vid_fullscreen = bfullscreen;

    return true;
}

bool MenuOptions::Video_Vsync_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    bool bvsync = false;

    if (item->getText().compare(UTF8_("On")) == 0) {
        bvsync = true;
    }

    m_vid_vsync = bvsync;

    return true;
}

bool MenuOptions::Video_FPS_Limit_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::Spinner* spinner_fps_limit = static_cast<CEGUI::Spinner*>(windowEventArgs.window);

    pPreferences->m_video_fps_limit = spinner_fps_limit->getCurrentValue();

    return true;
}

bool MenuOptions::Video_Slider_Geometry_Quality_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    // set new value
    m_vid_geometry_detail = static_cast<CEGUI::Slider*>(windowEventArgs.window)->getCurrentValue();

    return true;
}

bool MenuOptions::Video_Slider_Texture_Quality_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    // set new value
    m_vid_texture_detail = static_cast<CEGUI::Slider*>(windowEventArgs.window)->getCurrentValue();

    return true;
}

bool MenuOptions::Video_Button_Reset_Clicked(const CEGUI::EventArgs& event)
{
    CEGUI::ListboxItem* list_item = m_video_combo_resolution->findItemWithText(int_to_string(Preferences::m_video_screen_w_default) + "x" + int_to_string(Preferences::m_video_screen_h_default), NULL);
    if (list_item) {
        m_video_combo_resolution->setItemSelectState(list_item, true);

        m_vid_w = Preferences::m_video_screen_w_default;
        m_vid_h = Preferences::m_video_screen_h_default;
    }

    list_item = m_video_combo_bpp->findItemWithText(int_to_string(Preferences::m_video_screen_bpp_default), NULL);
    if (list_item) {
        m_video_combo_bpp->setItemSelectState(list_item, true);
        m_vid_bpp = Preferences::m_video_screen_bpp_default;
    }

    if (Preferences::m_video_fullscreen_default) {
        m_video_combo_fullscreen->setText(UTF8_("On"));
    }
    else {
        m_video_combo_fullscreen->setText(UTF8_("Off"));
    }
    m_vid_fullscreen = Preferences::m_video_fullscreen_default;

    if (Preferences::m_video_vsync_default) {
        m_video_combo_vsync->setText(UTF8_("On"));
    }
    else {
        m_video_combo_vsync->setText(UTF8_("Off"));
    }
    m_vid_vsync = Preferences::m_video_vsync_default;

    m_video_spinner_fps_limit->setCurrentValue(Preferences::m_video_fps_limit_default);
    pPreferences->m_video_fps_limit = Preferences::m_video_fps_limit_default;

    m_video_slider_geometry_quality->setCurrentValue(Preferences::m_geometry_quality_default);
    m_vid_geometry_detail = Preferences::m_geometry_quality_default;

    m_video_slider_texture_quality->setCurrentValue(Preferences::m_texture_quality_default);
    m_vid_texture_detail = Preferences::m_texture_quality_default;

    return true;
}

bool MenuOptions::Video_Button_Apply_Clicked(const CEGUI::EventArgs& event)
{
    CEGUI::Window* p_options_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->getChild("options");

    // draw reinitialization text
    Draw_Static_Text(_("Reinitialization"), &green, NULL, false);

    // Hide options menu
    p_options_root->hide();

    CEGUI::System::getSingleton().renderAllGUIContexts();
    pRenderer->Render();
    pVideo->mp_window->display();

    // apply new settings
    pPreferences->Apply_Video(m_vid_w, m_vid_h, m_vid_bpp, m_vid_fullscreen, m_vid_vsync, m_vid_geometry_detail, m_vid_texture_detail);

    // Show options menu again
    p_options_root->show();

    // clear
    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_OPTIONS));
    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }

    return true;
}

bool MenuOptions::Video_Button_Recreate_Cache_Clicked(const CEGUI::EventArgs& event)
{
    CEGUI::Window* p_options_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->getChild("options");

    // Hide options menu
    p_options_root->hide();

    Loading_Screen_Init();

    // save textures for reloading from file
    pImage_Manager->Grab_Textures(true, true);

    // recreate cache
    pVideo->Init_Image_Cache(true);

    // restore textures
    pImage_Manager->Restore_Textures(true);

    Loading_Screen_Exit();

    // Show options menu again
    p_options_root->show();

    return true;
}

bool MenuOptions::Audio_Hz_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    pPreferences->m_audio_hz = string_to_int(item->getText().c_str());

    // draw reloading text
    Draw_Static_Text(_("Reloading"), &green, NULL, false);
    // reload
    pAudio->Close();
    pSound_Manager->Delete_All();
    pAudio->Init();
    // todo : add sound manager function to reload sounds and music when needed
    Preload_Sounds();

    return true;
}

bool MenuOptions::Audio_Music_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    bool music_enabled = false;

    if (item->getText().compare(UTF8_("On")) == 0) {
        music_enabled = true;
    }

    if (pPreferences->m_audio_music != music_enabled) {
        pAudio->Toggle_Music();
    }

    return true;
}

bool MenuOptions::Audio_Music_Volume_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    uint8_t val = static_cast<uint8_t>(static_cast<CEGUI::Slider*>(windowEventArgs.window)->getCurrentValue());

    pPreferences->m_music_volume = val;
    pAudio->m_music_volume = val;
    pAudio->Set_Music_Volume(val);

    return true;
}

bool MenuOptions::Audio_Sound_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    bool sound_enabled = false;

    if (item->getText().compare(UTF8_("On")) == 0) {
        sound_enabled = true;
    }

    if (pPreferences->m_audio_sound != sound_enabled) {
        pAudio->Toggle_Sounds();
    }

    return true;
}

bool MenuOptions::Audio_Sound_Volume_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    uint8_t val = static_cast<uint8_t>(static_cast<CEGUI::Slider*>(windowEventArgs.window)->getCurrentValue());

    pPreferences->m_sound_volume = val;
    pAudio->m_sound_volume = val;
    pAudio->Set_Sound_Volume(val);

    return true;
}

bool MenuOptions::Audio_Button_Reset_Clicked(const CEGUI::EventArgs& event)
{
    pPreferences->Reset_Audio();
    pAudio->Init();
    pAudio->m_music_volume = pPreferences->m_music_volume;
    pAudio->m_sound_volume = pPreferences->m_sound_volume;
    pAudio->Set_Music_Volume(pPreferences->m_music_volume);
    pAudio->Set_Sound_Volume(pPreferences->m_sound_volume);

    // clear
    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_OPTIONS));
    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }

    return true;
}

bool MenuOptions::Game_Editor_Show_Item_Images_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    bool show_item_images = false;

    if (item->getText().compare(UTF8_("On")) == 0) {
        show_item_images = true;
    }

    pPreferences->m_editor_show_item_images = show_item_images;

    return true;
}

bool MenuOptions::Game_Editor_Item_Image_Size_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::Spinner* spinner_item_image_size = static_cast<CEGUI::Spinner*>(windowEventArgs.window);

    pPreferences->m_editor_item_image_size = static_cast<unsigned int>(spinner_item_image_size->getCurrentValue());

    return true;
}

bool MenuOptions::Game_Editor_Backup_Interval_Changed(const CEGUI::EventArgs& event)
{
    const auto& args = static_cast<const CEGUI::WindowEventArgs&>(event);
    auto* spinner = static_cast<CEGUI::Spinner*>(args.window);
    pPreferences->m_editor_backup_minutes = static_cast<unsigned int>(spinner->getCurrentValue());
    return true;
}

bool MenuOptions::Game_Editor_Auto_Hide_Mouse_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    bool auto_hide_mouse = false;

    if (item->getText().compare(UTF8_("On")) == 0) {
        auto_hide_mouse = true;
    }

    pPreferences->m_editor_mouse_auto_hide = auto_hide_mouse;

    return true;
}

bool MenuOptions::Game_Button_Reset_Editor_Clicked(const CEGUI::EventArgs& event)
{
    pPreferences->Reset_Editor();

    // clear
    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_OPTIONS));
    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }

    return true;
}

} // namespace TSC
