/***************************************************************************
 * options.cpp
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
#include "../../audio/text_speech.hpp"
#include "../../core/game_core.hpp"
#include "../../user/preferences.hpp"
#include "../../input/joystick.hpp"
#include "../../input/mouse.hpp"
#include "../../core/framerate.hpp"
#include "../../level/level.hpp"
#include "../../core/i18n.hpp"
#include "../../core/math/size.hpp"
#include "../../core/filesystem/filesystem.hpp"
#include "../../core/filesystem/resource_manager.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** *** MenuOptions *** *** *** *** *** *** *** *** *** */

MenuOptions::MenuOptions(void)
    : MenuBase()
{

}

MenuOptions::~MenuOptions(void)
{

}

void MenuOptions::Init(void)
{
    MenuBase::Init();
    m_layout_file = "menu/options_main.layout";

    // video settings
    m_vid_w = pPreferences->m_video_screen_w;
    m_vid_h = pPreferences->m_video_screen_h;
    m_vid_bpp = pPreferences->m_video_screen_bpp;
    m_vid_fullscreen = pPreferences->m_video_fullscreen;
    m_vid_vsync = pPreferences->m_video_vsync;
    m_vid_geometry_detail = pPreferences->m_geometry_quality;
    m_vid_texture_detail = pPreferences->m_texture_quality;

    // options image
    HudSprite* hud_sprite = new HudSprite(pMenuCore->m_handler->m_level->m_sprite_manager);
    hud_sprite->Set_Image(pVideo->Get_Surface("menu/options.png"));
    hud_sprite->Set_Pos(game_res_w * 0.01f, 100);
    m_draw_list.push_back(hud_sprite);

    Init_GUI();
}

void MenuOptions::Init_GUI(void)
{
    MenuBase::Init_GUI();
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // back button
    CEGUI::PushButton* button_back = static_cast<CEGUI::PushButton*>(p_root->getChild("options/window_options/button_back"));
    button_back->setText(UTF8_("Back"));
    button_back->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuOptions::Button_Back_Click, this));

    // Tab Control
    m_tabcontrol = static_cast<CEGUI::TabControl*>(p_root->getChild("options/window_options/tabcontrol_main"));
    // tab game
    CEGUI::Window* tabwindow = wmgr.loadLayoutFromFile("menu/tab_game.layout");
    m_tabcontrol->addTab(tabwindow);
    // tab video
    tabwindow = wmgr.loadLayoutFromFile("menu/tab_video.layout");
    m_tabcontrol->addTab(tabwindow);
    // tab audio
    tabwindow = wmgr.loadLayoutFromFile("menu/tab_audio.layout");
    m_tabcontrol->addTab(tabwindow);
    // tab keyboard
    tabwindow = wmgr.loadLayoutFromFile("menu/tab_keyboard.layout");
    m_tabcontrol->addTab(tabwindow);
    // tab joystick
    tabwindow = wmgr.loadLayoutFromFile("menu/tab_joystick.layout");
    m_tabcontrol->addTab(tabwindow);
    // tab editor
    tabwindow = wmgr.loadLayoutFromFile("menu/tab_editor.layout");
    m_tabcontrol->addTab(tabwindow);

    Init_GUI_Game();
    Init_GUI_Video();
    Init_GUI_Audio();
    Init_GUI_Keyboard();
    Init_GUI_Joystick();
    Init_GUI_Editor();
}

bool MenuOptions::Navigate_Tab(int direction)
{
    const int count = static_cast<int>(m_tabcontrol->getTabCount());
    const int current = static_cast<int>(m_tabcontrol->getSelectedTabIndex());
    m_tabcontrol->setSelectedTabAtIndex((current + direction + count) % count);
    return true;
}

void MenuOptions::Init_GUI_Game(void)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // always run
    CEGUI::Window* text_always_run = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_game/game_text_always_run"));
    text_always_run->setText(UTF8_("Always Run"));

    m_game_combo_always_run = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_game/game_combo_always_run"));

    CEGUI::ListboxTextItem* item = new CEGUI::ListboxTextItem(UTF8_("On"));
    item->setTextColours(CEGUI::Colour(0, 1, 0));
    m_game_combo_always_run->addItem(item);
    item = new CEGUI::ListboxTextItem(UTF8_("Off"));
    item->setTextColours(CEGUI::Colour(0, 0, 1));
    m_game_combo_always_run->addItem(item);

    if (pPreferences->m_always_run) {
        m_game_combo_always_run->setText(UTF8_("On"));
    }
    else {
        m_game_combo_always_run->setText(UTF8_("Off"));
    }

    m_game_combo_always_run->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Game_Always_Run_Select, this));

    auto* speech = static_cast<CEGUI::ToggleButton*>(p_root->getChild(
        "options/window_options/tabcontrol_main/tab_game/game_read_text_boxes"));
    speech->setText(UTF8_("Read text boxes aloud"));
    speech->setSelected(pPreferences->m_read_text_boxes);
    speech->setEnabled(TextSpeech::Is_Available());
    if (!TextSpeech::Is_Available())
        speech->setTooltipText(UTF8_("Speech synthesis is unavailable in this build."));
    speech->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged,
        [speech](const CEGUI::EventArgs&) {
            pPreferences->m_read_text_boxes = speech->isSelected();
            return true;
        });

    // Camera Horizontal Speed
    CEGUI::Window* text_camera_hor_speed = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_game/game_text_camera_hor_speed"));
    text_camera_hor_speed->setText(UTF8_("Camera Hor Speed"));

    m_game_spinner_camera_hor_speed = static_cast<CEGUI::Spinner*>(p_root->getChild("options/window_options/tabcontrol_main/tab_game/game_spinner_camera_hor_speed"));
    m_game_spinner_camera_hor_speed->setCurrentValue(pLevel_Manager->m_camera->m_hor_offset_speed);

    m_game_spinner_camera_hor_speed->subscribeEvent(CEGUI::Spinner::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Game_Camera_Hor_Select, this));

    // Camera Vertical Speed
    CEGUI::Window* text_camera_ver_speed = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_game/game_text_camera_ver_speed"));
    text_camera_ver_speed->setText(UTF8_("Camera Ver Speed"));

    m_game_spinner_camera_ver_speed = static_cast<CEGUI::Spinner*>(p_root->getChild("options/window_options/tabcontrol_main/tab_game/game_spinner_camera_ver_speed"));
    m_game_spinner_camera_ver_speed->setCurrentValue(pLevel_Manager->m_camera->m_ver_offset_speed);

    m_game_spinner_camera_ver_speed->subscribeEvent(CEGUI::Spinner::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Game_Camera_Ver_Select, this));

    // language
    CEGUI::Window* text_language = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_game/game_text_language"));
    text_language->setText(UTF8_("Language"));
    CEGUI::Window* text_language_restart = p_root->getChild("options/window_options/tabcontrol_main/tab_game/game_text_language_restart");
    text_language_restart->setText(UTF8_("Restart the game after changing the language."));

    m_game_combo_language = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_game/game_combo_language"));

    item = new CEGUI::ListboxTextItem(UTF8_("default"));
    item->setTextColours(CEGUI::Colour(0, 1, 0));
    m_game_combo_language->addItem(item);

    // get available languages
    vector<fs::path> language_files = Get_Directory_Files(pResource_Manager->Get_Game_Translation_Directory(), ".none", true, false);
    // add english as it is the base language and not in the translation directory
    language_files.push_back(pResource_Manager->Get_Game_Translation("en"));

    for (vector<fs::path>::iterator itr = language_files.begin(); itr != language_files.end(); ++itr) {
        // get filename
        fs::path this_path = (*itr);

        item = new CEGUI::ListboxTextItem(path_to_utf8(this_path.filename()));
        item->setTextColours(CEGUI::Colour(0, 0, 1));
        m_game_combo_language->addItem(item);
    }

    if (pPreferences->m_language.empty()) {
        m_game_combo_language->setText(UTF8_("default"));
    }
    else {
        m_game_combo_language->setText(pPreferences->m_language);
    }

    m_game_combo_language->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Game_Language_Select, this));

    // menu level
    CEGUI::Window* text_menu_level = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_game/game_text_menu_level"));
    text_menu_level->setText(UTF8_("Menu Level"));

    m_game_combo_menu_level = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_game/game_combo_menu_level"));

    m_game_combo_menu_level->addItem(new CEGUI::ListboxTextItem("auto"));
    m_game_combo_menu_level->addItem(new CEGUI::ListboxTextItem("menu_green_1"));
    m_game_combo_menu_level->addItem(new CEGUI::ListboxTextItem("menu_blue_1"));
    m_game_combo_menu_level->addItem(new CEGUI::ListboxTextItem("menu_brown_1"));

    m_game_combo_menu_level->setText(pPreferences->m_menu_level);

    m_game_combo_menu_level->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Game_Menu_Level_Select, this));
    m_game_combo_menu_level->getEditbox()->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(&MenuOptions::Game_Menu_Level_Text_Changed, this));

    // Reset Game
    CEGUI::PushButton* button_reset_game = static_cast<CEGUI::PushButton*>(p_root->getChild("options/window_options/tabcontrol_main/tab_game/game_button_reset"));
    button_reset_game->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuOptions::Game_Button_Reset_Game_Clicked, this));
    button_reset_game->setText(UTF8_("Reset"));
}

void MenuOptions::Init_GUI_Video(void)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // Resolution
    CEGUI::Window* text_resolution = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_text_resolution"));
    text_resolution->setText(UTF8_("Resolution"));

    m_video_combo_resolution = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_combo_resolution"));

    vector<SizeInt> valid_resolutions = pVideo->Get_Supported_Resolutions();
    CEGUI::ListboxTextItem* item;

    // add to listbox
    for (vector<SizeInt>::iterator itr = valid_resolutions.begin(); itr != valid_resolutions.end(); ++itr) {
        // get resolution
        SizeInt res = (*itr);

        if (res.m_width <= 0 || res.m_height <= 0) {
            continue;
        }

        // calculate aspect ratio
        float ar = static_cast<float>(res.m_width) / static_cast<float>(res.m_height);

        item = new CEGUI::ListboxTextItem(int_to_string(res.m_width) + "x" + int_to_string(res.m_height));
        CEGUI::Colour color(0, 0, 0);
        // if a badly stretched resolution, display it in red
        if (ar < 1.1f || ar > 1.5f) {
            color.setGreen(0);
            color.setRed(1);
        }
        // good resolution
        else {
            // calculate difference from a default 1.333 resolution
            float diff_from_default;

            if (ar > 1.333f) {
                diff_from_default = (ar - 1.333f) * 4;
            }
            else {
                diff_from_default = -(ar - 1.333f) * 4;
            }

            color.setGreen(1 - diff_from_default);
            color.setRed(diff_from_default);
        }
        item->setTextColours(color);
        m_video_combo_resolution->addItem(item);
    }

    std::string temp = int_to_string(pPreferences->m_video_screen_w) + "x" + int_to_string(pPreferences->m_video_screen_h);
    m_video_combo_resolution->setText(temp.c_str());

    m_video_combo_resolution->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Video_Resolution_Select, this));

    // Bpp
    CEGUI::Window* text_bpp = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_text_bpp"));
    text_bpp->setText(UTF8_("Bpp"));

    m_video_combo_bpp = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_combo_bpp"));

    item = new CEGUI::ListboxTextItem("16");
    item->setTextColours(CEGUI::Colour(1, 0.6f, 0.3f));
    m_video_combo_bpp->addItem(item);
    item = new CEGUI::ListboxTextItem("32");
    item->setTextColours(CEGUI::Colour(0, 1, 0));
    m_video_combo_bpp->addItem(item);

    m_video_combo_bpp->setText(int_to_string(pPreferences->m_video_screen_bpp));

    m_video_combo_bpp->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Video_Bpp_Select, this));

    // Fullscreen
    CEGUI::Window* text_fullscreen = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_text_fullscreen"));
    text_fullscreen->setText(UTF8_("Fullscreen"));

    m_video_combo_fullscreen = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_combo_fullscreen"));

    item = new CEGUI::ListboxTextItem(UTF8_("On"));
    item->setTextColours(CEGUI::Colour(0, 1, 0));
    m_video_combo_fullscreen->addItem(item);
    item = new CEGUI::ListboxTextItem(UTF8_("Off"));
    item->setTextColours(CEGUI::Colour(0, 0, 1));
    m_video_combo_fullscreen->addItem(item);

    if (pPreferences->m_video_fullscreen) {
        m_video_combo_fullscreen->setText(UTF8_("On"));
    }
    else {
        m_video_combo_fullscreen->setText(UTF8_("Off"));
    }

    m_video_combo_fullscreen->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Video_Fullscreen_Select, this));

    // VSync
    CEGUI::Window* text_vsync = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_text_vsync"));
    text_vsync->setText(UTF8_("VSync"));

    m_video_combo_vsync = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_combo_vsync"));

    item = new CEGUI::ListboxTextItem(UTF8_("On"));
    item->setTextColours(CEGUI::Colour(0, 1, 0));
    m_video_combo_vsync->addItem(item);
    item = new CEGUI::ListboxTextItem(UTF8_("Off"));
    item->setTextColours(CEGUI::Colour(0, 0, 1));
    m_video_combo_vsync->addItem(item);

    if (pPreferences->m_video_vsync) {
        m_video_combo_vsync->setText(UTF8_("On"));
    }
    else {
        m_video_combo_vsync->setText(UTF8_("Off"));
    }

    m_video_combo_vsync->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Video_Vsync_Select, this));

    // FPS Limit
    CEGUI::Window* text_fps_limit = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_text_fps_limit"));
    text_fps_limit->setText(UTF8_("FPS Limit"));

    m_video_spinner_fps_limit = static_cast<CEGUI::Spinner*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_spinner_fps_limit"));
    m_video_spinner_fps_limit->setCurrentValue(pPreferences->m_video_fps_limit);

    m_video_spinner_fps_limit->subscribeEvent(CEGUI::Spinner::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Video_FPS_Limit_Select, this));

    // Geometry quality
    CEGUI::Window* text_geometry_quality = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_text_geometry_quality"));
    text_geometry_quality->setText(UTF8_("Geometry Quality"));

    m_video_slider_geometry_quality = static_cast<CEGUI::Slider*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_slider_geometry_quality"));
    m_video_slider_geometry_quality->setCurrentValue(pPreferences->m_geometry_quality);
    m_video_slider_geometry_quality->subscribeEvent(CEGUI::Slider::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Video_Slider_Geometry_Quality_Changed, this));

    // Texture quality
    CEGUI::Window* text_texture_quality = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_text_texture_quality"));
    text_texture_quality->setText(UTF8_("Texture Quality"));

    m_video_slider_texture_quality = static_cast<CEGUI::Slider*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_slider_texture_quality"));
    m_video_slider_texture_quality->setCurrentValue(pPreferences->m_texture_quality);
    m_video_slider_texture_quality->subscribeEvent(CEGUI::Slider::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Video_Slider_Texture_Quality_Changed, this));

    // Reset
    CEGUI::PushButton* button_reset = static_cast<CEGUI::PushButton*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_button_reset"));
    button_reset->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuOptions::Video_Button_Reset_Clicked, this));
    button_reset->setText(UTF8_("Reset"));

    // Apply
    CEGUI::PushButton* button_apply = static_cast<CEGUI::PushButton*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_button_apply"));
    button_apply->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuOptions::Video_Button_Apply_Clicked, this));
    button_apply->setText(UTF8_("Apply"));

    // Recreate Cache
    CEGUI::PushButton* button_recreate_cache = static_cast<CEGUI::PushButton*>(p_root->getChild("options/window_options/tabcontrol_main/tab_video/video_button_recreate_cache"));
    button_recreate_cache->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuOptions::Video_Button_Recreate_Cache_Clicked, this));
    button_recreate_cache->setText(UTF8_("Recreate Cache"));
}

void MenuOptions::Init_GUI_Audio(void)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // Audio Hz
    CEGUI::Window* text_hz = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_audio/audio_text_hz"));
    text_hz->setText(UTF8_("Hertz (Hz)"));
    text_hz->setTooltipText(UTF8_("You should only change the value if the audio is scratchy."));

    m_audio_combo_hz = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_audio/audio_combo_hz"));

    CEGUI::ListboxTextItem* item = new CEGUI::ListboxTextItem("22050");
    item->setTextColours(CEGUI::Colour(1, 0, 0));
    m_audio_combo_hz->addItem(item);
    item = new CEGUI::ListboxTextItem("44100");
    item->setTextColours(CEGUI::Colour(0, 1, 0));
    m_audio_combo_hz->addItem(item);
    item = new CEGUI::ListboxTextItem("48000");
    item->setTextColours(CEGUI::Colour(0, 0, 1));
    m_audio_combo_hz->addItem(item);

    // Set current value
    m_audio_combo_hz->setText(int_to_string(pPreferences->m_audio_hz));

    m_audio_combo_hz->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Audio_Hz_Select, this));


    // Music
    CEGUI::Window* text_music = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_audio/audio_text_music"));
    text_music->setText(UTF8_("Music"));
    text_music->setTooltipText(UTF8_("Enable to play music. You need to have the Music Addon installed."));

    m_audio_combo_music = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_audio/audio_combo_music"));

    item = new CEGUI::ListboxTextItem(UTF8_("On"));
    item->setTextColours(CEGUI::Colour(0, 1, 0));
    m_audio_combo_music->addItem(item);
    item = new CEGUI::ListboxTextItem(UTF8_("Off"));
    item->setTextColours(CEGUI::Colour(0, 0, 1));
    m_audio_combo_music->addItem(item);

    if (pAudio->m_music_enabled) {
        m_audio_combo_music->setText(UTF8_("On"));
    }
    else {
        m_audio_combo_music->setText(UTF8_("Off"));
    }

    m_audio_combo_music->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Audio_Music_Select, this));

    // music volume slider
    m_audio_slider_music = static_cast<CEGUI::Slider*>(p_root->getChild("options/window_options/tabcontrol_main/tab_audio/audio_slider_music_volume"));
    m_audio_slider_music->setTooltipText(UTF8_("Set the Music Volume."));

    m_audio_slider_music->setCurrentValue(static_cast<float>(pPreferences->m_music_volume));
    m_audio_slider_music->subscribeEvent(CEGUI::Slider::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Audio_Music_Volume_Changed, this));


    // Sounds
    CEGUI::Window* text_sound = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_audio/audio_text_sound"));
    text_sound->setText(UTF8_("Sound"));
    text_sound->setTooltipText(UTF8_("Enable to play Sounds.")) ;

    m_audio_combo_sounds = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_audio/audio_combo_sounds"));

    item = new CEGUI::ListboxTextItem(UTF8_("On"));
    item->setTextColours(CEGUI::Colour(0, 1, 0));
    m_audio_combo_sounds->addItem(item);
    item = new CEGUI::ListboxTextItem(UTF8_("Off"));
    item->setTextColours(CEGUI::Colour(1, 0.6f, 0.3f));
    m_audio_combo_sounds->addItem(item);

    if (pAudio->m_sound_enabled) {
        m_audio_combo_sounds->setText(UTF8_("On"));
    }
    else {
        m_audio_combo_sounds->setText(UTF8_("Off"));
    }

    m_audio_combo_sounds->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Audio_Sound_Select, this));

    // sound volume slider
    m_audio_slider_sound = static_cast<CEGUI::Slider*>(p_root->getChild("options/window_options/tabcontrol_main/tab_audio/audio_slider_sound_volume"));
    m_audio_slider_sound->setTooltipText(UTF8_("Set the Sound Volume."));

    m_audio_slider_sound->setCurrentValue(static_cast<float>(pPreferences->m_sound_volume));
    m_audio_slider_sound->subscribeEvent(CEGUI::Slider::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Audio_Sound_Volume_Changed, this));

    // Reset
    CEGUI::PushButton* button_reset = static_cast<CEGUI::PushButton*>(p_root->getChild("options/window_options/tabcontrol_main/tab_audio/audio_button_reset"));
    button_reset->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuOptions::Audio_Button_Reset_Clicked, this));
    button_reset->setText(UTF8_("Reset"));
}

void MenuOptions::Init_GUI_Keyboard(void)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // Keyboard listbox
    CEGUI::Window* text_keyboard_shortcuts = p_root->getChild("options/window_options/tabcontrol_main/tab_keyboard/keyboard_text_shortcuts");
    text_keyboard_shortcuts->setText(UTF8_("Shortcuts"));

    CEGUI::MultiColumnList* listbox_keyboard = static_cast<CEGUI::MultiColumnList*>(p_root->getChild("options/window_options/tabcontrol_main/tab_keyboard/keyboard_listbox"));

    listbox_keyboard->addColumn(UTF8_("Name"), 0, CEGUI::UDim(0.47f, 0));
    listbox_keyboard->addColumn(UTF8_("Key"), 1, CEGUI::UDim(0.47f, 0));
    Build_Shortcut_List();

    listbox_keyboard->subscribeEvent(CEGUI::MultiColumnList::EventMouseDoubleClick, CEGUI::Event::Subscriber(&MenuOptions::Keyboard_List_Double_Click, this));

    // Keyboard scroll speed
    CEGUI::Window* text_keyboard_scroll_speed = p_root->getChild("options/window_options/tabcontrol_main/tab_keyboard/keyboard_text_scroll_speed");
    text_keyboard_scroll_speed->setText(UTF8_("Scroll Speed"));

    CEGUI::Slider* slider_scoll_speed = static_cast<CEGUI::Slider*>(p_root->getChild("options/window_options/tabcontrol_main/tab_keyboard/keyboard_slider_scroll_speed"));
    slider_scoll_speed->setCurrentValue(pPreferences->m_scroll_speed);
    slider_scoll_speed->subscribeEvent(CEGUI::Slider::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Keyboard_Slider_Scroll_Speed_Changed, this));

    // Reset Keyboard
    CEGUI::PushButton* button_reset_keyboard = static_cast<CEGUI::PushButton*>(p_root->getChild("options/window_options/tabcontrol_main/tab_keyboard/keyboard_button_reset"));
    button_reset_keyboard->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuOptions::Keyboard_Button_Reset_Clicked, this));
    button_reset_keyboard->setText(UTF8_("Reset"));
}

void MenuOptions::Init_GUI_Joystick(void)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // Joystick dead zone
    CEGUI::Window* text_joystick_sensitivity = p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_text_sensitivity");
    text_joystick_sensitivity->setText(UTF8_("Dead zone"));

    // Joystick name
    CEGUI::Window* text_joystick_name = p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_text_name");
    text_joystick_name->setText(UTF8_("Joystick"));

    text_joystick_name->subscribeEvent(CEGUI::Window::EventMouseClick, CEGUI::Event::Subscriber(&MenuOptions::Joystick_Name_Click, this));

    CEGUI::Combobox* combo_joy = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_combo"));

    // Add None
    CEGUI::ListboxTextItem* item = new CEGUI::ListboxTextItem(UTF8_("None"));
    item->setTextColours(CEGUI::Colour(0, 0, 1));
    combo_joy->addItem(item);

    // Add all Joy names
    vector<std::string> joy_names = pJoystick->Get_Names();

    for (unsigned int i = 0; i < joy_names.size(); i++) {
        item = new CEGUI::ListboxTextItem(joy_names[i]);
        item->setTextColours(CEGUI::Colour(0.3f, 1, 0.3f));
        combo_joy->addItem(item);
    }

    // Selected Item
    CEGUI::ListboxTextItem* selected_item = NULL;

    // Set current Joy name
    if (pPreferences->m_joy_enabled) {
        selected_item = static_cast<CEGUI::ListboxTextItem*>(combo_joy->findItemWithText(pJoystick->Get_Name(), NULL));
    }
    // disabled
    else {
        selected_item = static_cast<CEGUI::ListboxTextItem*>(combo_joy->getListboxItemFromIndex(0));
    }
    // set Item
    combo_joy->setText(selected_item->getText());

    combo_joy->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Joystick_Name_Select, this));

    auto* rumble = static_cast<CEGUI::ToggleButton*>(p_root->getChild(
        "options/window_options/tabcontrol_main/tab_joystick/joystick_rumble"));
    rumble->setText(UTF8_("Controller vibration"));
    rumble->setSelected(pPreferences->m_joy_rumble);
    rumble->setEnabled(ControllerRumble::Is_Available());
    rumble->subscribeEvent(CEGUI::ToggleButton::EventSelectStateChanged,
        [rumble](const CEGUI::EventArgs&) {
            pPreferences->m_joy_rumble = rumble->isSelected();
            if (!pPreferences->m_joy_rumble)
                pJoystick->Stop_Rumble();
            return true;
        });

    // Joystick dead zone
    CEGUI::Slider* slider_joy_sensitivity = static_cast<CEGUI::Slider*>(p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_slider_sensitivity"));
    slider_joy_sensitivity->setTooltipText(UTF8_("Increase the dead zone if the stick moves the player on its own."));
    slider_joy_sensitivity->setMaxValue(Preferences::m_joy_axis_dead_zone_max);
    slider_joy_sensitivity->setCurrentValue(pPreferences->m_joy_axis_dead_zone);
    slider_joy_sensitivity->subscribeEvent(CEGUI::Slider::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Joystick_Dead_Zone_Changed, this));

    // First horizontal joystick axis
    CEGUI::Window* text_joystick_axis_hor = p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_text_axis_hor");
    text_joystick_axis_hor->setText(UTF8_("Axis Hor"));

    CEGUI::Spinner* spinner_joystick_axis_hor = static_cast<CEGUI::Spinner*>(p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_spinner_axis_hor"));
    spinner_joystick_axis_hor->setCurrentValue(static_cast<float>(pPreferences->m_joy_axis_hor[0]));
    spinner_joystick_axis_hor->subscribeEvent(CEGUI::Spinner::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Joystick_Spinner_Axis_Hor_Changed, this));

    // First vertical joystick axis
    CEGUI::Window* text_joystick_axis_ver = p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_text_axis_ver");
    text_joystick_axis_ver->setText(UTF8_("Ver"));

    CEGUI::Spinner* spinner_joystick_axis_ver = static_cast<CEGUI::Spinner*>(p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_spinner_axis_ver"));
    spinner_joystick_axis_ver->setCurrentValue(static_cast<float>(pPreferences->m_joy_axis_ver[0]));
    spinner_joystick_axis_ver->subscribeEvent(CEGUI::Spinner::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Joystick_Spinner_Axis_Ver_Changed, this));

    // Second horizontal joystick axis
    CEGUI::Window* text_joystick_axis_hor2 = p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_text_axis_hor2");
    text_joystick_axis_hor2->setText(UTF8_("Axis Hor2"));

    CEGUI::Spinner* spinner_joystick_axis_hor2 = static_cast<CEGUI::Spinner*>(p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_spinner_axis_hor2"));
    spinner_joystick_axis_hor2->setCurrentValue(static_cast<float>(pPreferences->m_joy_axis_hor[1]));
    spinner_joystick_axis_hor2->subscribeEvent(CEGUI::Spinner::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Joystick_Spinner_Axis_Hor2_Changed, this));

    // Second vertical joystick axis
    CEGUI::Window* text_joystick_axis_ver2 = p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_text_axis_ver2");
    text_joystick_axis_ver2->setText(UTF8_("Ver2"));

    CEGUI::Spinner* spinner_joystick_axis_ver2 = static_cast<CEGUI::Spinner*>(p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_spinner_axis_ver2"));
    spinner_joystick_axis_ver2->setCurrentValue(static_cast<float>(pPreferences->m_joy_axis_ver[1]));
    spinner_joystick_axis_ver2->subscribeEvent(CEGUI::Spinner::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Joystick_Spinner_Axis_Ver2_Changed, this));

    // Joystick shortcut listbox
    CEGUI::Window* text_joystick_shortcuts = p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_text_shortcuts");
    text_joystick_shortcuts->setText(UTF8_("Shortcuts"));

    CEGUI::MultiColumnList* listbox_joystick = static_cast<CEGUI::MultiColumnList*>(p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_listbox"));

    listbox_joystick->addColumn(UTF8_("Name"), 0, CEGUI::UDim(0.47f, 0));
    listbox_joystick->addColumn(UTF8_("Button"), 1, CEGUI::UDim(0.47f, 0));
    Build_Shortcut_List(true);

    listbox_joystick->subscribeEvent(CEGUI::MultiColumnList::EventMouseDoubleClick, CEGUI::Event::Subscriber(&MenuOptions::Joystick_List_Double_Click, this));

    // Reset Joystick
    CEGUI::PushButton* button_reset_joystick = static_cast<CEGUI::PushButton*>(p_root->getChild("options/window_options/tabcontrol_main/tab_joystick/joystick_button_reset"));
    button_reset_joystick->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuOptions::Joystick_Button_Reset_Clicked, this));
    button_reset_joystick->setText(UTF8_("Reset"));
}

void MenuOptions::Init_GUI_Editor(void)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // show item images
    CEGUI::Window* text_editor_show_item_images = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_editor/editor_text_show_item_images"));
    text_editor_show_item_images->setText(UTF8_("Show images"));

    m_game_combo_editor_show_item_images = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_editor/editor_combo_show_item_images"));

    CEGUI::ListboxTextItem* item = new CEGUI::ListboxTextItem(UTF8_("On"));
    item->setTextColours(CEGUI::Colour(0, 1, 0));
    m_game_combo_editor_show_item_images->addItem(item);
    item = new CEGUI::ListboxTextItem(UTF8_("Off"));
    item->setTextColours(CEGUI::Colour(0, 0, 1));
    m_game_combo_editor_show_item_images->addItem(item);

    if (pPreferences->m_editor_show_item_images) {
        m_game_combo_editor_show_item_images->setText(UTF8_("On"));
    }
    else {
        m_game_combo_editor_show_item_images->setText(UTF8_("Off"));
    }

    m_game_combo_editor_show_item_images->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Game_Editor_Show_Item_Images_Select, this));

    // item image size
    CEGUI::Window* text_editor_item_image_size = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_editor/editor_text_item_image_size"));
    text_editor_item_image_size->setText(UTF8_("Item image size"));

    m_game_spinner_editor_item_image_size = static_cast<CEGUI::Spinner*>(p_root->getChild("options/window_options/tabcontrol_main/tab_editor/editor_spinner_item_image_size"));
    m_game_spinner_editor_item_image_size->setCurrentValue(static_cast<float>(pPreferences->m_editor_item_image_size));

    m_game_spinner_editor_item_image_size->subscribeEvent(CEGUI::Spinner::EventValueChanged, CEGUI::Event::Subscriber(&MenuOptions::Game_Editor_Item_Image_Size_Select, this));

    auto* editor_tab = p_root->getChild("options/window_options/tabcontrol_main/tab_editor");
    editor_tab->getChild("editor_text_backup_interval")->setText(UTF8_("Level backup interval (minutes)"));
    auto* interval = static_cast<CEGUI::Spinner*>(editor_tab->getChild("editor_spinner_backup_interval"));
    interval->setTooltipText(UTF8_("Set to 0 to turn off automatic level backups."));
    interval->setMaximumValue(Preferences::m_editor_backup_max_minutes);
    interval->setCurrentValue(static_cast<float>(pPreferences->m_editor_backup_minutes));
    interval->subscribeEvent(CEGUI::Spinner::EventValueChanged,
        CEGUI::Event::Subscriber(&MenuOptions::Game_Editor_Backup_Interval_Changed, this));

    // editor mouse auto hide
    CEGUI::Window* text_editor_mouse_auto_hide = static_cast<CEGUI::Window*>(p_root->getChild("options/window_options/tabcontrol_main/tab_editor/editor_text_mouse_auto_hide"));
    text_editor_mouse_auto_hide->setText(UTF8_("Auto-Hide Mouse"));

    m_game_combo_editor_mouse_auto_hide = static_cast<CEGUI::Combobox*>(p_root->getChild("options/window_options/tabcontrol_main/tab_editor/editor_combo_mouse_auto_hide"));

    item = new CEGUI::ListboxTextItem(UTF8_("On"));
    item->setTextColours(CEGUI::Colour(0, 1, 0));
    m_game_combo_editor_mouse_auto_hide->addItem(item);
    item = new CEGUI::ListboxTextItem(UTF8_("Off"));
    item->setTextColours(CEGUI::Colour(0, 0, 1));
    m_game_combo_editor_mouse_auto_hide->addItem(item);

    if (pPreferences->m_editor_mouse_auto_hide) {
        m_game_combo_editor_mouse_auto_hide->setText(UTF8_("On"));
    }
    else {
        m_game_combo_editor_mouse_auto_hide->setText(UTF8_("Off"));
    }

    m_game_combo_editor_mouse_auto_hide->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&MenuOptions::Game_Editor_Auto_Hide_Mouse_Select, this));

    // Reset Editor
    CEGUI::PushButton* button_reset_editor = static_cast<CEGUI::PushButton*>(p_root->getChild("options/window_options/tabcontrol_main/tab_editor/editor_button_reset"));
    button_reset_editor->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&MenuOptions::Game_Button_Reset_Editor_Clicked, this));
    button_reset_editor->setText(UTF8_("Reset"));
}

void MenuOptions::Exit(void)
{
    pPreferences->Save();
    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_MAIN));
    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }
}

void MenuOptions::Update(void)
{
    MenuBase::Update();

    if (!m_action) {
        return;
    }

    m_action = false;

    // only menu actions
    if (pMenuCore->m_handler->m_active > 0) {
        return;
    }

    // todo : use this functionality again
    Change_Game_Setting(pMenuCore->m_handler->m_active);
    Change_Video_Setting(pMenuCore->m_handler->m_active);
    Change_Audio_Setting(pMenuCore->m_handler->m_active);
    Change_Keyboard_Setting(pMenuCore->m_handler->m_active);
    Change_Joystick_Setting(pMenuCore->m_handler->m_active);
    Change_Editor_Setting(pMenuCore->m_handler->m_active);
}

void MenuOptions::Change_Game_Setting(int setting)
{
    // always run
    if (pMenuCore->m_handler->m_active == 5) {
        pPreferences->m_always_run = !pPreferences->m_always_run;

        if (pPreferences->m_always_run) {
            m_game_combo_always_run->setText(UTF8_("On"));
        }
        else {
            m_game_combo_always_run->setText(UTF8_("Off"));
        }
    }
    // Camera Horizontal
    else if (pMenuCore->m_handler->m_active == 6) {
        // nothing
    }
    // Camera Vertical
    else if (pMenuCore->m_handler->m_active == 7) {
        // nothing
    }
    // language
    else if (pMenuCore->m_handler->m_active == 8) {
        unsigned int selected = m_game_combo_language->getItemIndex(m_game_combo_language->findItemWithText(m_game_combo_language->getText(), NULL));

        CEGUI::ListboxItem* new_selected = NULL;

        // last item selected
        if (selected == m_game_combo_language->getItemCount() - 1) {
            new_selected = m_game_combo_language->getListboxItemFromIndex(0);
        }
        // select next item
        else {
            new_selected = m_game_combo_language->getListboxItemFromIndex(selected + 1);
        }

        m_game_combo_language->setText(new_selected->getText());
        m_game_combo_language->setItemSelectState(new_selected, true);
        Game_Language_Select(CEGUI::WindowEventArgs(m_game_combo_language));
    }
    // menu level
    else if (pMenuCore->m_handler->m_active == 9) {
        unsigned int selected = m_game_combo_menu_level->getItemIndex(m_game_combo_menu_level->findItemWithText(m_game_combo_menu_level->getText(), NULL));

        CEGUI::ListboxItem* new_selected = NULL;

        // last item selected
        if (selected == m_game_combo_menu_level->getItemCount() - 1) {
            new_selected = m_game_combo_menu_level->getListboxItemFromIndex(0);
        }
        // select next item
        else {
            new_selected = m_game_combo_menu_level->getListboxItemFromIndex(selected + 1);
        }

        m_game_combo_menu_level->setText(new_selected->getText());
        m_game_combo_menu_level->setItemSelectState(new_selected, true);
        Game_Menu_Level_Select(CEGUI::WindowEventArgs(m_game_combo_menu_level));
    }
}

void MenuOptions::Change_Video_Setting(int setting)
{
    // Resolution
    if (pMenuCore->m_handler->m_active == 5) {
        // Resolution
        unsigned int selected = m_video_combo_resolution->getItemIndex(m_video_combo_resolution->findItemWithText(m_video_combo_resolution->getText(), NULL));

        CEGUI::ListboxItem* new_selected = NULL;

        // last item selected
        if (selected == m_video_combo_resolution->getItemCount() - 1) {
            new_selected = m_video_combo_resolution->getListboxItemFromIndex(0);
        }
        // select next item
        else {
            new_selected = m_video_combo_resolution->getListboxItemFromIndex(selected + 1);
        }

        m_video_combo_resolution->setText(new_selected->getText());
        m_video_combo_resolution->setItemSelectState(new_selected, true);
        Video_Resolution_Select(CEGUI::WindowEventArgs(m_video_combo_resolution));
    }
    // BPP
    else if (pMenuCore->m_handler->m_active == 6) {
        if (m_vid_bpp == 16) {
            m_vid_bpp = 32;
        }
        else if (m_vid_bpp == 32) {
            m_vid_bpp = 16;
        }

        m_video_combo_bpp->setText(int_to_string(m_vid_bpp).c_str());
    }
    // Fullscreen
    else if (pMenuCore->m_handler->m_active == 7) {
        m_vid_fullscreen = !m_vid_fullscreen;

        if (m_vid_fullscreen) {
            m_video_combo_fullscreen->setText(UTF8_("On"));
        }
        else {
            m_video_combo_fullscreen->setText(UTF8_("Off"));
        }
    }
    // VSync
    else if (pMenuCore->m_handler->m_active == 8) {
        m_vid_vsync = !m_vid_vsync;

        if (m_vid_vsync) {
            m_video_combo_vsync->setText(UTF8_("On"));
        }
        else {
            m_video_combo_vsync->setText(UTF8_("Off"));
        }
    }
    // FPS Limit
    else if (pMenuCore->m_handler->m_active == 8) {
        // nothing
    }
}

void MenuOptions::Change_Audio_Setting(int setting)
{
    // Hz
    if (pMenuCore->m_handler->m_active == 5) {
        unsigned int selected = m_audio_combo_hz->getItemIndex(m_audio_combo_hz->findItemWithText(m_audio_combo_hz->getText(), NULL));

        CEGUI::ListboxItem* new_selected = NULL;

        // last item selected
        if (selected == m_audio_combo_hz->getItemCount() - 1) {
            new_selected = m_audio_combo_hz->getListboxItemFromIndex(0);
        }
        // select next item
        else {
            new_selected = m_audio_combo_hz->getListboxItemFromIndex(selected + 1);
        }

        m_audio_combo_hz->setText(new_selected->getText());
        m_audio_combo_hz->setItemSelectState(new_selected, true);
        Audio_Hz_Select(CEGUI::WindowEventArgs(m_audio_combo_hz));
    }
    // Music
    else if (pMenuCore->m_handler->m_active == 6) {
        pAudio->Toggle_Music();

        if (pAudio->m_music_enabled) {
            m_audio_combo_music->setText(UTF8_("On"));
        }
        else {
            m_audio_combo_music->setText(UTF8_("Off"));
        }
    }
    // Sounds
    else if (pMenuCore->m_handler->m_active == 7) {
        pAudio->Toggle_Sounds();

        if (pAudio->m_sound_enabled) {
            m_audio_combo_sounds->setText(UTF8_("On"));
        }
        else {
            m_audio_combo_sounds->setText(UTF8_("Off"));
        }
    }
}

void MenuOptions::Change_Keyboard_Setting(int setting)
{
    // todo
}

void MenuOptions::Change_Joystick_Setting(int setting)
{
    // todo
}

void MenuOptions::Change_Editor_Setting(int setting)
{
    // editor show item images
    if (pMenuCore->m_handler->m_active == 10) {
        pPreferences->m_editor_show_item_images = !pPreferences->m_editor_show_item_images;

        if (pPreferences->m_editor_show_item_images) {
            m_game_combo_editor_show_item_images->setText(UTF8_("On"));
        }
        else {
            m_game_combo_editor_show_item_images->setText(UTF8_("Off"));
        }
    }
    // editor item image size
    else if (pMenuCore->m_handler->m_active == 11) {
        // nothing
    }
    // editor auto mouse hide
    else if (pMenuCore->m_handler->m_active == 12) {
        pPreferences->m_editor_mouse_auto_hide = !pPreferences->m_editor_mouse_auto_hide;

        if (pPreferences->m_editor_mouse_auto_hide) {
            m_game_combo_editor_show_item_images->setText(UTF8_("On"));
        }
        else {
            m_game_combo_editor_show_item_images->setText(UTF8_("Off"));
        }
    }
}

void MenuOptions::Draw(void)
{
    MenuBase::Draw();
    Draw_End();
}

} // namespace TSC
