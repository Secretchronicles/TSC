/***************************************************************************
 * level_settings.cpp  - level editor settings class
 *
 * Copyright © 2006 - 2011 Florian Richter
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
#include <charconv>
#include "ruby_syntax.hpp"

#include "../core/global_basic.hpp"
#include <cassert>
#include "../core/game_core.hpp"
#include "../level/level_settings.hpp"
#include "../input/mouse.hpp"
#include "../level/level.hpp"
#include "../video/renderer.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/framerate.hpp"
#include "../audio/audio.hpp"
#include "../gui/generic.hpp"
#include "../core/i18n.hpp"
#include "../core/filesystem/relative.hpp"

namespace TSC {

/* *** *** *** *** *** LevelSettings *** *** *** *** *** *** *** *** *** *** *** *** */

namespace {

bool Render_Ruby_Syntax(CEGUI::MultiLineEditbox& editor)
{
    const auto* font = editor.getFont();
    if (!font || font->getLineSpacing() <= 0.0f)
        return false;

    const auto& text = editor.getText();
    const auto& visual_text = editor.getTextVisual();
    // The base renderer can reorder bidirectional text. Keep its rendering
    // when the logical source offsets would no longer match the visible text.
    if (text != visual_text)
        return false;

    std::u32string source;
    source.reserve(text.size());
    for (auto codepoint : text)
        source.push_back(static_cast<char32_t>(codepoint));
    const auto spans = Highlight_Ruby(source);
    const auto area = editor.getTextRenderArea();
    const float spacing = font->getLineSpacing();
    const float scroll_y = editor.getVertScrollbar()->getScrollPosition();
    const float x = area.left() - editor.getHorzScrollbar()->getScrollPosition();
    const auto& lines = editor.getFormattedLines();
    const auto selection_start = editor.getSelectionStartIndex();
    const auto selection_end = editor.getSelectionEndIndex();
    auto span = spans.begin();

    for (std::size_t row = static_cast<std::size_t>(scroll_y / spacing); row < lines.size(); ++row) {
        const float row_top = area.top() + row * spacing - scroll_y;
        if (row_top >= area.bottom())
            break;
        const auto start = lines[row].d_startIdx;
        const auto end = start + lines[row].d_length;
        while (span != spans.end() && span->start + span->length <= start)
            ++span;

        for (auto token = span; token != spans.end() && token->start < end; ++token) {
            const auto first = std::max(start, token->start);
            const auto last = std::min(end, token->start + token->length);
            CEGUI::Colour colour;
            switch (token->kind) {
            case RubySyntax::Keyword: colour = CEGUI::Colour(0.55f, 0.78f, 1.0f); break;
            case RubySyntax::Comment: colour = CEGUI::Colour(0.60f, 0.81f, 0.56f); break;
            case RubySyntax::String: colour = CEGUI::Colour(1.0f, 0.78f, 0.48f); break;
            }
            colour.setAlpha(editor.getEffectiveAlpha());

            const auto draw = [&](std::size_t begin, std::size_t finish) {
                if (begin >= finish)
                    return;
                const float offset = font->getTextAdvance(text.substr(start, begin - start));
                const float y = row_top + (spacing - font->getFontHeight()) * 0.5f;
                font->drawText(editor.getGeometryBuffer(), text.substr(begin, finish - begin),
                               CEGUI::Vector2f(x + offset, y), &area, CEGUI::ColourRect(colour));
            };

            // Leave selected characters and the caret to the edit box.
            if (selection_start < selection_end && first < selection_end && selection_start < last) {
                draw(first, selection_start);
                draw(selection_end, last);
            }
            else {
                draw(first, last);
            }
        }
    }
    return false;
}

} // namespace

LevelSettings::LevelSettings()
{
    m_active = false;

    m_level = NULL;
    m_camera = NULL;
    m_gui_window = NULL;
    m_tabcontrol = NULL;
}

LevelSettings::~LevelSettings(void)
{
    Unload();

    if (m_camera)
        delete m_camera;
}

void LevelSettings::Init(void)
{
    if (m_gui_window) {
        Unload();
    }

    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();

    // GUI
    m_gui_window = Load_Translated_Layout("level_settings/main.layout");
    p_root->addChild(m_gui_window);

    // Tab Control
    m_tabcontrol = static_cast<CEGUI::TabControl*>(p_root->getChild("level_settings/tabcontrol_main"));
    m_tabcontrol->addTab(Load_Translated_Layout("level_settings/tab_main.layout"));
    m_tabcontrol->addTab(Load_Translated_Layout("level_settings/tab_background.layout"));
    auto* effects = Load_Translated_Layout("level_settings/tab_global_effect.layout");
    m_tabcontrol->addTab(effects);
    effects->getChild("text_ambient_light")->setText(UTF8_("Ambient brightness (%)"));
    auto* ambient_light = static_cast<CEGUI::Spinner*>(effects->getChild("spinner_ambient_light"));
    ambient_light->setCurrentValue(m_level->Get_Authored_Ambient_Light() * 100.0f);
    effects->getChild("text_sun_angle")->setText(UTF8_("Sun direction (degrees)"));
    effects->getChild("text_sun_strength")->setText(UTF8_("Sun strength (%)"));
    const auto sun = m_level->Get_Authored_Sun_Light();
    static_cast<CEGUI::Spinner*>(effects->getChild("spinner_sun_angle"))->setCurrentValue(sun.angle);
    static_cast<CEGUI::Spinner*>(effects->getChild("spinner_sun_strength"))->setCurrentValue(sun.strength * 100.0f);
    m_tabcontrol->addTab(Load_Translated_Layout("level_settings/tab_script.layout"));
    auto* course_clear_tab = Load_Translated_Layout("level_settings/tab_course_clear.layout");
    course_clear_tab->setText(UTF8_("Finish Music"));
    m_tabcontrol->addTab(course_clear_tab);
    course_clear_tab->getChild("instructions")->setText(
        UTF8_("Points earned since entering this course. Leave a rank blank to skip it. The default song is E."));

    for (std::size_t i = 0; i < course_clear_ranks.size(); ++i) {
        const float row_y = 0.21f + 0.105f * i;
        auto* label = wmgr.createWindow("TSCLook256/StaticText");
        label->setProperty("FrameEnabled", "False");
        label->setProperty("BackgroundEnabled", "False");
        label->setPosition(CEGUI::UVector2(CEGUI::UDim(0.10f, 0), CEGUI::UDim(row_y, 0)));
        label->setSize(CEGUI::USize(CEGUI::UDim(0.15f, 0), CEGUI::UDim(0.09f, 0)));
        label->setText(course_clear_ranks[i]);
        course_clear_tab->addChild(label);

        auto* field = static_cast<CEGUI::Editbox*>(
            wmgr.createWindow("TSCLook256/Editbox", Course_Clear_Threshold_Key(i)));
        field->setPosition(CEGUI::UVector2(CEGUI::UDim(0.27f, 0), CEGUI::UDim(row_y, 0)));
        field->setSize(CEGUI::USize(CEGUI::UDim(0.40f, 0), CEGUI::UDim(0.09f, 0)));
        field->setMaxTextLength(10);
        field->setValidationString("[0-9]{0,10}");
        const int threshold = m_level->Get_Course_Clear_Thresholds()[i];
        if (threshold >= 0)
            field->setText(std::to_string(threshold));
        course_clear_tab->addChild(field);
    }


    // apply button
    CEGUI::PushButton* button_apply = static_cast<CEGUI::PushButton*>(m_gui_window->getChild("button_apply"));
    button_apply->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&LevelSettings::Button_Apply, this));

    //////////////////// Main ////////////////////
    // level filename
    CEGUI::Editbox* editbox_level_filename = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_main/editbox_level_filename"));
    editbox_level_filename->setText(m_level->Get_Level_Name().c_str());
    // author
    CEGUI::Editbox* editbox_author = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_main/editbox_author"));
    editbox_author->setText(reinterpret_cast<const CEGUI::utf8*>(m_level->Get_Author().c_str()));
    // version
    CEGUI::Editbox* editbox_version = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_main/editbox_version"));
    editbox_version->setText(m_level->Get_Version().c_str());
    // difficulty
    m_spinner_difficulty = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_main/spinner_difficulty"));
    m_spinner_difficulty->setCurrentValue(static_cast<float>(m_level->Get_Difficulty()));
    m_spinner_difficulty->subscribeEvent(CEGUI::Spinner::EventValueChanged, CEGUI::Event::Subscriber(&LevelSettings::Spinner_Difficulty_Changed, this));

    m_slider_difficulty = static_cast<CEGUI::Slider*>(m_tabcontrol->getChild("level_settings_tab_main/slider_difficulty"));
    m_slider_difficulty->setCurrentValue(static_cast<float>(m_level->Get_Difficulty()));
    m_slider_difficulty->subscribeEvent(CEGUI::Slider::EventValueChanged, CEGUI::Event::Subscriber(&LevelSettings::Slider_Difficulty_Changed, this));

    m_text_difficulty_name = m_tabcontrol->getChild("level_settings_tab_main/text_difficulty_name");
    m_text_difficulty_name->setText(reinterpret_cast<const CEGUI::utf8*>(Get_Difficulty_Name(m_level->Get_Difficulty()).c_str()));

    // music filename
    CEGUI::Combobox* combo_music_filename = static_cast<CEGUI::Combobox*>(m_tabcontrol->getChild("level_settings_tab_main/combo_music_filename"));
    std::vector<fs::path> filenames = Get_Directory_Files(pResource_Manager->Get_Game_Music_Directory(), ".ogg");
    std::sort(filenames.begin(), filenames.end());
    for (fs::path path: filenames) {
        fs::path filename = fs_relative(pResource_Manager->Get_Game_Music_Directory(), path);
        combo_music_filename->addItem(new CEGUI::ListboxTextItem(reinterpret_cast<const CEGUI::utf8*>(path_to_utf8(filename).c_str())));
    }
    combo_music_filename->setText(reinterpret_cast<const CEGUI::utf8*>(path_to_utf8(m_level->Get_Music_Filename()).c_str()));
    combo_music_filename->setReadOnly(true);
    auto* volume = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_main/spinner_music_volume"));
    volume->setCurrentValue(static_cast<float>(m_level->Get_Music_Volume()));
    auto* preview = m_tabcontrol->getChild("level_settings_tab_main/button_music_preview");
    preview->setText(UTF8_("Preview"));
    preview->setEnabled(pAudio->m_music_enabled && !combo_music_filename->getText().empty());
    preview->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(
        [preview, combo_music_filename, volume](const CEGUI::EventArgs&) {
            if (pAudio->Has_Music_Preview()) {
                pAudio->Stop_Music_Preview();
                preview->setText(UTF8_("Preview"));
            }
            else if (pAudio->Start_Music_Preview(utf8_to_path(combo_music_filename->getText().c_str()),
                                                static_cast<int>(volume->getCurrentValue()))) {
                preview->setText(UTF8_("Stop"));
            }
            return true;
        }));
    combo_music_filename->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(
        [preview, combo_music_filename](const CEGUI::EventArgs&) {
            pAudio->Stop_Music_Preview();
            preview->setText(UTF8_("Preview"));
            preview->setEnabled(pAudio->m_music_enabled && !combo_music_filename->getText().empty());
            return true;
        }));

    // land type
    CEGUI::Combobox* combo_land_type = static_cast<CEGUI::Combobox*>(m_tabcontrol->getChild("level_settings_tab_main/combo_land_type"));
    // add all types
    for (unsigned int i = 0; i < LLT_LAST; i++) {
        combo_land_type->addItem(new CEGUI::ListboxTextItem(UTF8_(Get_Level_Land_Type_Name(static_cast<LevelLandType>(i)).c_str()), i));
    }
    combo_land_type->setReadOnly(true);
    const auto land_type = m_level->Get_Land_Type();
    if (land_type < LLT_LAST) {
        auto* current = combo_land_type->getListboxItemFromIndex(land_type);
        combo_land_type->setItemSelectState(current, true);
        combo_land_type->setText(current->getText());
    }
    // description
    CEGUI::MultiLineEditbox* multieditbox_description = static_cast<CEGUI::MultiLineEditbox*>(m_tabcontrol->getChild("level_settings_tab_main/multieditbox_description"));
    multieditbox_description->setText(reinterpret_cast<const CEGUI::utf8*>(m_level->Get_Description().c_str()));

    // camera limits
    CEGUI::Spinner* spinner = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_main/spinner_camera_limit_w"));
    spinner->setCurrentValue(m_level->Get_Camera_Limits().m_w);
    spinner = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_main/spinner_camera_limit_h"));
    spinner->setCurrentValue(m_level->Get_Camera_Limits().m_h);
    // fixed camera horizontal velocity
    spinner = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_main/spinner_camera_hor_vel"));
    spinner->setCurrentValue(m_level->Get_Fixed_Camera_Horizontal_Velocity());
    // last save time
    CEGUI::Editbox* editbox_save_time = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_main/editbox_save_time"));
    editbox_save_time->setText(Time_to_String(m_level->Get_Last_Saved(), "%Y-%m-%d  %H:%M:%S"));

    // unload after exit
    CEGUI::Combobox* combo_unload_after_exit = static_cast<CEGUI::Combobox*>(m_tabcontrol->getChild("level_settings_tab_main/unload_after_exit"));
    combo_unload_after_exit->addItem(new CEGUI::ListboxTextItem(UTF8_("Do not unload"), 0));
    combo_unload_after_exit->addItem(new CEGUI::ListboxTextItem(UTF8_("Unload"), 1));
    const bool unload = m_level->Unloads_After_Exit();
    combo_unload_after_exit->setText(unload ? UTF8_("Unload") : UTF8_("Do not unload"));
    combo_unload_after_exit->setItemSelectState(combo_unload_after_exit->getListboxItemFromIndex(unload ? 1 : 0), true);

    //////////////////// Background ////////////////////

    // add background image button
    CEGUI::PushButton* button_add_background_image = static_cast<CEGUI::PushButton*>(m_tabcontrol->getChild("level_settings_tab_background/button_add_background_image"));
    button_add_background_image->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&LevelSettings::Add_Background_Image, this));
    // delete background image button
    CEGUI::PushButton* button_delete_background_image = static_cast<CEGUI::PushButton*>(m_tabcontrol->getChild("level_settings_tab_background/button_delete_background_image"));
    button_delete_background_image->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&LevelSettings::Delete_Background_Image, this));

    // listbox
    CEGUI::Listbox* listbox = static_cast<CEGUI::Listbox*>(m_tabcontrol->getChild("level_settings_tab_background/listbox_backgrounds"));
    listbox->setSortingEnabled(true);
    listbox->subscribeEvent(CEGUI::Listbox::EventSelectionChanged, CEGUI::Event::Subscriber(&LevelSettings::Set_Background_Image, this));
    // type
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(m_tabcontrol->getChild("level_settings_tab_background/combo_bg_image_type"));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Disabled"), BG_NONE));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Top"), BG_IMG_TOP));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Bottom"), BG_IMG_BOTTOM));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("All"), BG_IMG_ALL));
    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Image, this));
    // speed
    spinner = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_speed_x"));
    spinner->subscribeEvent(CEGUI::Spinner::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Image, this));
    spinner = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_speed_y"));
    spinner->subscribeEvent(CEGUI::Spinner::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Image, this));
    // position
    CEGUI::Editbox* editbox = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_image_posx"));
    editbox->subscribeEvent(CEGUI::Editbox::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Image, this));
    editbox = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_image_posy"));
    editbox->subscribeEvent(CEGUI::Editbox::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Image, this));
    editbox = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_image_posz"));
    editbox->subscribeEvent(CEGUI::Editbox::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Image, this));
    // constant velocity
    spinner = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_const_vel_x"));
    spinner->subscribeEvent(CEGUI::Spinner::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Image, this));
    spinner = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_const_vel_y"));
    spinner->subscribeEvent(CEGUI::Spinner::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Image, this));
    // Gradient colors
    m_bg_color_1 = Color(m_level->Get_Background_Manager()->Get_Pointer(0)->m_color_1.red, m_level->Get_Background_Manager()->Get_Pointer(0)->m_color_1.green, m_level->Get_Background_Manager()->Get_Pointer(0)->m_color_1.blue, 255);
    m_bg_color_2 = Color(m_level->Get_Background_Manager()->Get_Pointer(0)->m_color_2.red, m_level->Get_Background_Manager()->Get_Pointer(0)->m_color_2.green, m_level->Get_Background_Manager()->Get_Pointer(0)->m_color_2.blue, 255);

    // filename
    combobox = static_cast<CEGUI::Combobox*>(m_tabcontrol->getChild("level_settings_tab_background/combo_bg_image_name"));
    fs::path bgdir = pResource_Manager->Get_Game_Pixmaps_Directory() / utf8_to_path("game") / utf8_to_path("background");
    filenames = Get_Directory_Files(bgdir, ".png");
    std::sort(filenames.begin(), filenames.end());
    for (fs::path path: filenames) {
        fs::path filename = fs_relative(bgdir.parent_path().parent_path(), path);
        combobox->addItem(new CEGUI::ListboxTextItem(reinterpret_cast<const CEGUI::utf8*>(path_to_utf8(filename).c_str())));
    }
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("(None)"))); // Item for no background image
    combobox->setText(UTF8_("None"));
    combobox->setReadOnly(true);
    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Image, this));

    // color 1
    editbox = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_color_start_red"));
    editbox->subscribeEvent(CEGUI::Editbox::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Colors, this));
    editbox->setText(int_to_string(m_bg_color_1.red).c_str());
    editbox = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_color_start_green"));
    editbox->subscribeEvent(CEGUI::Editbox::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Colors, this));
    editbox->setText(int_to_string(m_bg_color_1.green).c_str());
    editbox = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_color_start_blue"));
    editbox->subscribeEvent(CEGUI::Editbox::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Colors, this));
    editbox->setText(int_to_string(m_bg_color_1.blue).c_str());
    // color 2
    editbox = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_color_end_red"));
    editbox->subscribeEvent(CEGUI::Editbox::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Colors, this));
    editbox->setText(int_to_string(m_bg_color_2.red).c_str());
    editbox = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_color_end_green"));
    editbox->subscribeEvent(CEGUI::Editbox::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Colors, this));
    editbox->setText(int_to_string(m_bg_color_2.green).c_str());
    editbox = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_color_end_blue"));
    editbox->subscribeEvent(CEGUI::Editbox::EventKeyUp, CEGUI::Event::Subscriber(&LevelSettings::Update_BG_Colors, this));
    editbox->setText(int_to_string(m_bg_color_2.blue).c_str());

    //////////////////// Script ////////////////////
    // script edit field
    CEGUI::MultiLineEditbox* multieditbox_script = static_cast<CEGUI::MultiLineEditbox*>(m_tabcontrol->getChild("level_settings_tab_script/multieditbox_script"));
    multieditbox_script->setText(reinterpret_cast<const CEGUI::utf8*>(m_level->Get_Script().c_str()));

    CEGUI::Font& monofont = CEGUI::FontManager::getSingleton().get("DejaVuSansMono");
    multieditbox_script->setFont(&monofont);
    multieditbox_script->subscribeEvent(CEGUI::Window::EventRenderingEnded,
        [multieditbox_script](const CEGUI::EventArgs&) {
            return Render_Ruby_Syntax(*multieditbox_script);
        });
    multieditbox_script->subscribeEvent(CEGUI::Window::EventKeyDown,
        [multieditbox_script](const CEGUI::EventArgs& event) {
            const auto& key = static_cast<const CEGUI::KeyEventArgs&>(event);
            if (key.scancode != CEGUI::Key::Tab || (key.sysKeys & (CEGUI::Shift | CEGUI::Control | CEGUI::Alt))
                || multieditbox_script->isReadOnly()) {
                return false;
            }

            // Use spaces because CEGUI does not lay out tab stops in editable text.
            const CEGUI::String indent("  ");
            const size_t start = multieditbox_script->getSelectionStartIndex();
            const size_t selected = multieditbox_script->getSelectionLength();
            CEGUI::String text = multieditbox_script->getText();
            // The multiline widget keeps a trailing newline outside the editable text.
            if (text.length() - 1 - selected + indent.length() <= multieditbox_script->getMaxTextLength()) {
                text.replace(start, selected, indent);
                multieditbox_script->setText(text);
                multieditbox_script->setSelection(start + indent.length(), start + indent.length());
                multieditbox_script->setCaretIndex(start + indent.length());
                multieditbox_script->ensureCaretIsVisible();
            }
            return true;
        });
    multieditbox_script->subscribeEvent(CEGUI::Window::EventCharacterKey, [](const CEGUI::EventArgs& event) {
        return static_cast<const CEGUI::KeyEventArgs&>(event).codepoint == '\t';
    });
    const auto refresh_line_numbers = [this](const CEGUI::EventArgs&) {
        m_script_line_numbers_dirty = true;
        return false;
    };
    multieditbox_script->subscribeEvent(CEGUI::Window::EventTextChanged, refresh_line_numbers);
    multieditbox_script->subscribeEvent(CEGUI::Window::EventSized, refresh_line_numbers);
    multieditbox_script->subscribeEvent(CEGUI::Window::EventFontChanged, refresh_line_numbers);
    multieditbox_script->getVertScrollbar()->subscribeEvent(CEGUI::Scrollbar::EventScrollPositionChanged, refresh_line_numbers);
    m_script_line_numbers_dirty = true;

    Update_BG_Colors(CEGUI::EventArgs());
    Clear_Layer_Field();
    Load_BG_Image_List();
}

void LevelSettings::Update_Script_Line_Numbers()
{
    CEGUI::Window* script_tab = m_tabcontrol->getChild("level_settings_tab_script");
    auto* editor = static_cast<CEGUI::MultiLineEditbox*>(script_tab->getChild("multieditbox_script"));
    CEGUI::Window* gutter = script_tab->getChild("script_line_numbers");

    const float line_height = editor->getFont()->getLineSpacing();
    const CEGUI::Rectf text_area = editor->getTextRenderArea();
    if (line_height <= 0.0f || text_area.getHeight() <= 0.0f) {
        return;
    }

    gutter->setYPosition(editor->getYPosition() + CEGUI::UDim(0, text_area.top()));
    gutter->setHeight(CEGUI::UDim(0, text_area.getHeight()));

    const float offset = editor->getVertScrollbar()->getScrollPosition();
    const size_t first = static_cast<size_t>(offset / line_height);
    const size_t count = editor->getFormattedLines().size();
    float y = static_cast<float>(first) * line_height - offset;
    size_t row_index = 0;
    for (size_t line = first; line < count && y < text_area.getHeight(); ++line, ++row_index, y += line_height) {
        CEGUI::Window* row;
        if (row_index < gutter->getChildCount()) {
            row = gutter->getChildAtIdx(row_index);
        }
        else {
            row = CEGUI::WindowManager::getSingleton().createWindow("TSCLook256/StaticText");
            row->setProperty("FrameEnabled", "False");
            row->setProperty("BackgroundEnabled", "False");
            row->setProperty("HorzFormatting", "RightAligned");
            row->setProperty("VertFormatting", "CentreAligned");
            row->setMousePassThroughEnabled(true);
            gutter->addChild(row);
        }
        row->setFont(editor->getFont());
        row->setArea(CEGUI::UDim(0, 0), CEGUI::UDim(0, y), CEGUI::UDim(1, -3), CEGUI::UDim(0, line_height));
        row->setText(std::to_string(line + 1));
        row->show();
    }

    for (; row_index < gutter->getChildCount(); ++row_index) {
        gutter->getChildAtIdx(row_index)->hide();
    }
}

void LevelSettings::Exit(void)
{
    // back to level
    Game_Action = GA_ENTER_LEVEL;
    Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_BLACK));
    Game_Action_Data_Start.add("screen_fadeout_speed", "3");
    Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_BLACK));
    Game_Action_Data_End.add("screen_fadein_speed", "3");
    Game_Action_Data_End.add("activate_editor", "1");

    pMouseCursor->Set_Active(false);
}

void LevelSettings::Enter(void)
{
    if (!m_level)
        throw(std::runtime_error("No level set with LevelSettings::Set_Level()!"));

    // set active camera
    pActive_Camera = m_camera;

    editor_enabled = false;

    if (pMouseCursor->m_active_object) {
        pMouseCursor->Clear_Active_Object();
    }

    // Initialize level data
    Init();
    // set active
    m_active = true;

    // update camera
    m_camera->Update_Position();

    pMouseCursor->Set_Active(true);
}

void LevelSettings::Leave(void)
{
    pAudio->Stop_Music_Preview();
    const auto* course_clear_tab = m_tabcontrol->getChild("level_settings_tab_course_clear");
    for (std::size_t i = 0; i < course_clear_ranks.size(); ++i) {
        const std::string text = course_clear_tab->getChild(Course_Clear_Threshold_Key(i))->getText().c_str();
        if (text.empty()) {
            m_level->Set_Course_Clear_Threshold(i, -1);
        }
        else {
            int value;
            const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
            if (result.ec == std::errc{} && result.ptr == text.data() + text.size() && value >= 0)
                m_level->Set_Course_Clear_Threshold(i, value);
        }
    }

    // # Main Tab
    const auto* volume = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_main/spinner_music_volume"));
    const int music_volume = static_cast<int>(volume->getCurrentValue());
    const fs::path new_music = utf8_to_path(m_tabcontrol->getChild("level_settings_tab_main/combo_music_filename")->getText().c_str());
    const bool music_changed = new_music != m_level->Get_Music_Filename();
    if (pAudio->Is_Music_Playing() && (music_changed || music_volume != m_level->Get_Music_Volume()))
        pAudio->Fadeout_Music(1000);
    if (music_changed)
        m_level->Set_Music(new_music);
    m_level->Set_Music_Volume(music_volume);
    const auto* ambient_light = static_cast<CEGUI::Spinner*>(
        m_tabcontrol->getChild("level_settings_tab_global_effects/spinner_ambient_light"));
    const float brightness = static_cast<float>(ambient_light->getCurrentValue()) / 100.0f;
    if (!Is_Float_Equal(brightness, m_level->Get_Authored_Ambient_Light()))
        m_level->Set_Authored_Ambient_Light(brightness);
    const auto* effects = m_tabcontrol->getChild("level_settings_tab_global_effects");
    const auto* angle = static_cast<CEGUI::Spinner*>(effects->getChild("spinner_sun_angle"));
    const auto* strength = static_cast<CEGUI::Spinner*>(effects->getChild("spinner_sun_strength"));
    const auto old_sun = m_level->Get_Authored_Sun_Light();
    const float sun_angle = static_cast<float>(angle->getCurrentValue());
    const float sun_strength = static_cast<float>(strength->getCurrentValue()) / 100.0f;
    if (!Is_Float_Equal(old_sun.angle, sun_angle) || !Is_Float_Equal(old_sun.strength, sun_strength))
        m_level->Set_Authored_Sun_Light(sun_angle, sun_strength);

    // filename
    fs::path level_filename = utf8_to_path(m_tabcontrol->getChild("level_settings_tab_main/editbox_level_filename")->getText().c_str());
    if (!level_filename.empty() && utf8_to_path(m_level->Get_Level_Name()) != level_filename) {
        m_level->Set_Filename(level_filename);
        if (Box_Question(_("Save ") + path_to_utf8(Trim_Filename(level_filename, false, false)) + " ?")) {
            m_level->Save();
        }
    }
    // author
    m_level->Set_Author(m_tabcontrol->getChild("level_settings_tab_main/editbox_author")->getText().c_str());
    // version
    m_level->Set_Version(m_tabcontrol->getChild("level_settings_tab_main/editbox_version")->getText().c_str());
    // difficulty
    m_level->Set_Difficulty(static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_main/spinner_difficulty"))->getCurrentValue());
    // land type
    const auto* land_types = static_cast<CEGUI::Combobox*>(m_tabcontrol->getChild("level_settings_tab_main/combo_land_type"));
    if (const auto* land_type = land_types->getSelectedItem())
        m_level->Set_Land_Type(static_cast<LevelLandType>(land_type->getID()));
    // description
    m_level->Set_Description(static_cast<CEGUI::MultiLineEditbox*>(m_tabcontrol->getChild("level_settings_tab_main/multieditbox_description"))->getText().c_str());

    // Camera Limits
    pLevel_Manager->m_camera->Set_Limit_W((static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_main/spinner_camera_limit_w")))->getCurrentValue());
    pLevel_Manager->m_camera->Set_Limit_H((static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_main/spinner_camera_limit_h")))->getCurrentValue());
    auto limits = m_level->Get_Camera_Limits();
    limits.m_w = pLevel_Manager->m_camera->m_limit_rect.m_w;
    limits.m_h = pLevel_Manager->m_camera->m_limit_rect.m_h;
    m_level->Set_Camera_Limits(limits);
    // fixed camera horizontal velocity
    pLevel_Manager->m_camera->m_fixed_hor_vel = (static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_main/spinner_camera_hor_vel")))->getCurrentValue();
    m_level->Set_Fixed_Camera_Horizontal_Velocity(pLevel_Manager->m_camera->m_fixed_hor_vel);

    // Unload after exit
    m_level->Set_Unload_After_Exit(static_cast<CEGUI::Combobox*>(m_tabcontrol->getChild("level_settings_tab_main/unload_after_exit"))->isItemSelected(1));

    // # Background Tab
    // Gradient
    m_level->Get_Background_Manager()->Get_Pointer(0)->Set_Color_1(m_bg_color_1);
    m_level->Get_Background_Manager()->Get_Pointer(0)->Set_Color_2(m_bg_color_2);

    // # Script tab
    std::string new_code = static_cast<CEGUI::MultiLineEditbox*>(m_tabcontrol->getChild("level_settings_tab_script/multieditbox_script"))->getText().c_str();

    // Only force re-init when new code has been specified
    if (m_level->Get_Script() != new_code) {
        m_level->Set_Script(std::move(new_code));
        /* Wipe out the existing mruby context. This is necessary, because
         * if we don’t do this, we either have to ignore that the script code
         * has changed (requiring the user to reload the level) or we would
         * end up running unchanged code again (with unpredictable side effects
         * including event handlers to be registered twice). */
        m_level->Reinitialize_MRuby_Interpreter();
    }

    Unload();
}

void LevelSettings::Unload(void)
{
    if (!m_gui_window) {
        return;
    }

    if (pAudio)
        pAudio->Stop_Music_Preview();

    // destroy CEGUI window
    CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->removeChild(m_gui_window);
    CEGUI::WindowManager::getSingleton().destroyWindow(m_gui_window);
    m_gui_window = NULL;
    m_tabcontrol = NULL;

    m_active = false;
}

void LevelSettings::Update(void)
{
    // CEGUI fires TextChanged before it recalculates the formatted lines.
    if (m_script_line_numbers_dirty && m_tabcontrol) {
        m_script_line_numbers_dirty = false;
        Update_Script_Line_Numbers();
    }

    if (m_tabcontrol && !pAudio->Has_Music_Preview()) {
        auto* preview = m_tabcontrol->getChild("level_settings_tab_main/button_music_preview");
        if (preview->getText() != UTF8_("Preview"))
            preview->setText(UTF8_("Preview"));
    }

    // update performance timer
    pFramerate->m_perf_timer[PERF_UPDATE_LEVEL_SETTINGS]->Update();
}

void LevelSettings::Draw(void)
{
    pVideo->Clear_Screen();
    pVideo->Draw_Rect(NULL, 0.00001f, &black);

    // update performance timer
    pFramerate->m_perf_timer[PERF_DRAW_LEVEL_SETTINGS]->Update();
}

bool LevelSettings::Key_Down(const sf::Event& evt)
{
    const sf::Event::KeyPressed* keyPressed = evt.getIf<sf::Event::KeyPressed>();
    assert(keyPressed); // Caller in Handle_Input_Global() ensures this is a KeyPressed event

    if (!m_active) {
        return false;
    }

    if (keyPressed->code == sf::Keyboard::Key::Escape) {
        Exit();
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

void LevelSettings::Set_Level(Level* level)
{
    m_level = level;

    if (m_camera)
        delete m_camera;

    m_camera = level ? new Camera(level->Get_Sprite_Manager()) : nullptr;
}

bool LevelSettings::Add_Background_Image(const CEGUI::EventArgs& event)
{
    Background* background = new Background(m_level->Get_Sprite_Manager());
    background->Set_Type(BG_IMG_BOTTOM);
    background->Set_Image(LEVEL_DEFAULT_BACKGROUND);

    m_level->Get_Background_Manager()->Add(background);

    Load_BG_Image_List(background);

    return true;
}

bool LevelSettings::Delete_Background_Image(const CEGUI::EventArgs& event)
{
    CEGUI::Listbox* listbox = static_cast<CEGUI::Listbox*>(m_tabcontrol->getChild("level_settings_tab_background/listbox_backgrounds"));
    CEGUI::ListboxItem* item = listbox->getFirstSelectedItem();

    if (!item) {
        return true;
    }

    // get background
    Background* background = static_cast<Background*>(item->getUserData());
    // delete it
    m_level->Get_Background_Manager()->Delete(background);

    // update list
    Load_BG_Image_List();
    Clear_Layer_Field();

    return true;
}

// This event handler method updates the GUI controls to reflect the
// background the user has selected in the list box.
bool LevelSettings::Set_Background_Image(const CEGUI::EventArgs& event)
{
    CEGUI::Listbox* listbox = static_cast<CEGUI::Listbox*>(m_tabcontrol->getChild("level_settings_tab_background/listbox_backgrounds"));
    CEGUI::ListboxItem* item = listbox->getFirstSelectedItem();

    // selected
    if (item) {
        Set_Layer_Controls_Enabled(true);
        // get background
        Background* background = static_cast<Background*>(item->getUserData());
        fs::path background_filename = background->m_image_1_filename;

        // type
        auto* type = static_cast<CEGUI::Combobox*>(m_tabcontrol->getChild("level_settings_tab_background/combo_bg_image_type"));
        type->clearAllSelections();
        type->setText(UTF8_(background->Get_Type_Name().c_str()));
        for (size_t index = 0; index < type->getItemCount(); ++index) {
            auto* choice = type->getListboxItemFromIndex(index);
            if (choice->getID() == static_cast<size_t>(background->m_type)) {
                type->setItemSelectState(choice, true);
                break;
            }
        }
        // filename
        CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(m_tabcontrol->getChild("level_settings_tab_background/combo_bg_image_name"));
        if (background_filename == fs::path())
            combobox->setText(UTF8_("(None)"));
        else
            combobox->setText(reinterpret_cast<const CEGUI::utf8*>(path_to_utf8(background_filename).c_str()));
        // position
        auto* editbox = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_image_posx"));
        editbox->setText(float_to_string(background->m_start_pos_x, 6, false).c_str());
        editbox = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_image_posy"));
        editbox->setText(float_to_string(background->m_start_pos_y, 6, false).c_str());
        editbox = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_image_posz"));
        editbox->setText(float_to_string(background->m_pos_z, 6, false).c_str());
        // speed
        CEGUI::Spinner* spinner = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_speed_x"));
        spinner->setCurrentValue(background->m_speed_x);
        spinner = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_speed_y"));
        spinner->setCurrentValue(background->m_speed_y);
        // constant velocity
        spinner = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_const_vel_x"));
        spinner->setCurrentValue(background->m_const_vel_x);
        spinner = static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_const_vel_y"));
        spinner->setCurrentValue(background->m_const_vel_y);
    }
    // deselected
    else {
        Clear_Layer_Field();
    }

    return true;
}

bool LevelSettings::Button_Apply(const CEGUI::EventArgs& event)
{
    Exit();
    return true;
}

bool LevelSettings::Update_BG_Colors(const CEGUI::EventArgs& event)
{
    CEGUI::Editbox* color_start_red = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_color_start_red"));
    CEGUI::Editbox* color_start_green = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_color_start_green"));
    CEGUI::Editbox* color_start_blue = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_color_start_blue"));
    CEGUI::Editbox* color_end_red = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_color_end_red"));
    CEGUI::Editbox* color_end_green = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_color_end_green"));
    CEGUI::Editbox* color_end_blue = static_cast<CEGUI::Editbox*>(m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_color_end_blue"));

    m_bg_color_1.red = string_to_int(color_start_red->getText().c_str());
    m_bg_color_1.green = string_to_int(color_start_green->getText().c_str());
    m_bg_color_1.blue = string_to_int(color_start_blue->getText().c_str());
    m_bg_color_2.red = string_to_int(color_end_red->getText().c_str());
    m_bg_color_2.green = string_to_int(color_end_green->getText().c_str());
    m_bg_color_2.blue = string_to_int(color_end_blue->getText().c_str());


    // color start
    color_start_red->setProperty("NormalTextColour", CEGUI::PropertyHelper<CEGUI::Colour>::toString(CEGUI::Colour(1, 1 - (static_cast<float>(m_bg_color_1.red) / 255), 1 - (static_cast<float>(m_bg_color_1.red) / 255), 1)));
    color_start_green->setProperty("NormalTextColour", CEGUI::PropertyHelper<CEGUI::Colour>::toString(CEGUI::Colour(1 - (static_cast<float>(m_bg_color_1.green) / 255), 1, 1 - (static_cast<float>(m_bg_color_1.green) / 255), 1)));
    color_start_blue->setProperty("NormalTextColour", CEGUI::PropertyHelper<CEGUI::Colour>::toString(CEGUI::Colour(1 - (static_cast<float>(m_bg_color_1.blue) / 255), 1 - (static_cast<float>(m_bg_color_1.blue) / 255), 1, 1)));
    // color end
    color_end_red->setProperty("NormalTextColour", CEGUI::PropertyHelper<CEGUI::Colour>::toString(CEGUI::Colour(1, 1 - (static_cast<float>(m_bg_color_2.red) / 255), 1 - (static_cast<float>(m_bg_color_2.red) / 255), 1)));
    color_end_green->setProperty("NormalTextColour", CEGUI::PropertyHelper<CEGUI::Colour>::toString(CEGUI::Colour(1 - (static_cast<float>(m_bg_color_2.green) / 255), 1, 1 - (static_cast<float>(m_bg_color_2.green) / 255), 1)));
    color_end_blue->setProperty("NormalTextColour", CEGUI::PropertyHelper<CEGUI::Colour>::toString(CEGUI::Colour(1 - (static_cast<float>(m_bg_color_2.blue) / 255), 1 - (static_cast<float>(m_bg_color_2.blue) / 255), 1, 1)));

    CEGUI::Window* statictext = m_tabcontrol->getChild("level_settings_tab_background/text_color_start");
    statictext->setProperty("TextColours", CEGUI::PropertyHelper<CEGUI::Colour>::toString(m_bg_color_1.Get_cegui_Color()));
    statictext = m_tabcontrol->getChild("level_settings_tab_background/text_color_end");
    statictext->setProperty("TextColours", CEGUI::PropertyHelper<CEGUI::Colour>::toString(m_bg_color_2.Get_cegui_Color()));

    CEGUI::Window* gradient_image = m_tabcontrol->getChild("level_settings_tab_background/window_background_preview_gradient");
    gradient_image->setProperty("ImageColours",
                                std::string("tl:") + m_bg_color_1.Get_cegui_Colorstr() +
                                "tr:" + m_bg_color_1.Get_cegui_Colorstr() +
                                "bl:" + m_bg_color_2.Get_cegui_Colorstr() +
                                "br:" + m_bg_color_2.Get_cegui_Colorstr());

    return true;
}

void LevelSettings::Load_BG_Image_List(Background* selected)
{
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // Clear list
    CEGUI::Listbox* listbox = static_cast<CEGUI::Listbox*>(m_tabcontrol->getChild("level_settings_tab_background/listbox_backgrounds"));
    listbox->resetList();

    // Clear preview images
    CEGUI::Window* img_container = m_tabcontrol->getChild("level_settings_tab_background/window_background_preview_images");
    while (img_container->getChildCount() > 0)
        img_container->removeChild(img_container->getChildAtIdx(0));

    std::vector<std::pair<std::string, float>> backgrounds;
    CEGUI::ListboxItem* selected_item = nullptr;

    for (vector<Background*>::iterator itr = m_level->Get_Background_Manager()->objects.begin(); itr != m_level->Get_Background_Manager()->objects.end(); ++itr) {
        Background* background = (*itr);

        // skip gradients
        if (background->m_type == BG_GR_HOR || background->m_type == BG_GR_VER) {
            continue;
        }

        // Add list entry for this background
        CEGUI::ListboxTextItem* item = new CEGUI::ListboxTextItem(float_to_string(background->m_pos_z).c_str(), 0, background);
        item->setSelectionColours(CEGUI::Colour(0.33f, 0.33f, 0.33f));
        item->setSelectionBrushImage("TSCLook256/ListboxSelectionBrush");
        listbox->addItem(item);
        if (background == selected)
            selected_item = item;

        // Add bgname-Z pair for this background
        if (!background->m_image_1_filename.empty()) {
            // Replicate CEGUI background name as set in EditorLevel::load_background_images_into_cegui().
            std::string cegui_bg_image = path_to_utf8(background->m_image_1_filename.filename());
            size_t pos = cegui_bg_image.find(".png");
            cegui_bg_image.replace(pos, 4, "");

            backgrounds.push_back(std::make_pair(cegui_bg_image, background->m_pos_z));
        }
    }

    // Add the preview images, respecting the Z order
    std::sort(
        backgrounds.begin(),
        backgrounds.end(),
        [](const std::pair<std::string, float>& a,
           const std::pair<std::string, float>& b) {
            return std::get<1>(a) < std::get<1>(b);
        });
    for(std::pair<std::string, float> p: backgrounds) {
        // Add preview image for this background
        CEGUI::Window* preview_image = wmgr.createWindow("TSCLook256/StaticImage");
        preview_image->setPosition(CEGUI::UVector2(CEGUI::UDim(0, 0), CEGUI::UDim(0, 0)));
        preview_image->setSize(CEGUI::USize(CEGUI::UDim(1, 0), CEGUI::UDim(1, 0)));
        preview_image->setProperty("FrameEnabled", "False");
        preview_image->setProperty("BackgroundEnabled", "False");
        preview_image->setProperty("Image", std::get<0>(p));
        img_container->addChild(preview_image);
    }

    if (selected_item)
        listbox->setItemSelectState(selected_item, true);

    CEGUI::PushButton* button_add = static_cast<CEGUI::PushButton*>(m_tabcontrol->getChild("level_settings_tab_background/button_add_background_image"));

    // 9 layers + default background is the maximum
    if (m_level->Get_Background_Manager()->size() >= 10) {
        button_add->disable();
    }
    else {
        button_add->enable();
    }
}

bool LevelSettings::Update_BG_Image(const CEGUI::EventArgs& event)
{
    CEGUI::Listbox* listbox = static_cast<CEGUI::Listbox*>(m_tabcontrol->getChild("level_settings_tab_background/listbox_backgrounds"));
    CEGUI::ListboxItem* item = listbox->getFirstSelectedItem();

    // clear
    if (!item) {
        Clear_Layer_Field();
        return true;
    }

    const auto* type = static_cast<CEGUI::Combobox*>(m_tabcontrol->getChild("level_settings_tab_background/combo_bg_image_type"))->getSelectedItem();
    std::string bg_name = m_tabcontrol->getChild("level_settings_tab_background/combo_bg_image_name")->getText().c_str();
    float posx = string_to_float((m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_image_posx"))->getText().c_str());
    float posy = string_to_float((m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_image_posy"))->getText().c_str());
    float posz = string_to_float((m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_image_posz"))->getText().c_str());
    float speed_x = (static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_speed_x")))->getCurrentValue();
    float speed_y = (static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_speed_y")))->getCurrentValue();
    float const_vel_x = (static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_const_vel_x")))->getCurrentValue();
    float const_vel_y = (static_cast<CEGUI::Spinner*>(m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_const_vel_y")))->getCurrentValue();

    // get background
    Background* background = static_cast<Background*>(item->getUserData());
    // set type
    if (type)
        background->Set_Type(static_cast<BackgroundType>(type->getID()));
    // set position
    background->Set_Start_Pos(posx, posy);
    // set position z
    background->Set_Pos_Z(posz);
    // set scroll speed
    background->Set_Scroll_Speed(speed_x, speed_y);
    // set constant velocity
    background->Set_Const_Velocity_X(const_vel_x);
    background->Set_Const_Velocity_Y(const_vel_y);

    // full filename for validation
    fs::path bg_filename = pResource_Manager->Get_Game_Pixmap(bg_name);

    // invalid file
    if (!File_Exists(bg_filename)) {
        // clear image
        bg_filename.clear();
    }

    // set image
    background->Set_Image(bg_filename);
    // set new item name
    item->setText(float_to_string(posz).c_str());
    // fixme : should update sorting because of the new name
    listbox->handleUpdatedItemData();

    return true;
}

void LevelSettings::Set_Layer_Controls_Enabled(bool enabled)
{
    CEGUI::Window* tab = m_tabcontrol->getChild("level_settings_tab_background");
    for (const char* name : {"button_delete_background_image", "combo_bg_image_type",
                             "combo_bg_image_name", "editbox_bg_image_posx",
                             "editbox_bg_image_posy", "editbox_bg_image_posz",
                             "spinner_bg_image_speed_x", "spinner_bg_image_speed_y",
                             "spinner_bg_image_const_vel_x", "spinner_bg_image_const_vel_y"}) {
        tab->getChild(name)->setDisabled(!enabled);
    }
}

void LevelSettings::Clear_Layer_Field(void)
{
    Set_Layer_Controls_Enabled(false);
    m_tabcontrol->getChild("level_settings_tab_background/combo_bg_image_type")->setText(UTF8_("Disabled"));
    m_tabcontrol->getChild("level_settings_tab_background/combo_bg_image_name")->setText(UTF8_("(None)"));
    m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_image_posx")->setText("");
    m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_image_posy")->setText("");
    m_tabcontrol->getChild("level_settings_tab_background/editbox_bg_image_posz")->setText("");
    m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_speed_x")->setText("");
    m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_speed_y")->setText("");
    m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_const_vel_x")->setText("");
    m_tabcontrol->getChild("level_settings_tab_background/spinner_bg_image_const_vel_y")->setText("");
}

bool LevelSettings::Spinner_Difficulty_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::Spinner* spinner = static_cast<CEGUI::Spinner*>(windowEventArgs.window);
    float val = spinner->getCurrentValue();

    m_slider_difficulty->setCurrentValue(val);
    m_text_difficulty_name->setText(reinterpret_cast<const CEGUI::utf8*>(Get_Difficulty_Name(val).c_str()));

    return true;
}

bool LevelSettings::Slider_Difficulty_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    float val = static_cast<CEGUI::Slider*>(windowEventArgs.window)->getCurrentValue();

    m_spinner_difficulty->setCurrentValue(val);
    m_text_difficulty_name->setText(reinterpret_cast<const CEGUI::utf8*>(Get_Difficulty_Name(val).c_str()));

    return true;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
