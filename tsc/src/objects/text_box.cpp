/***************************************************************************
 * text_box.cpp  -  box speaking to you
 *
 * Copyright © 2007 - 2011 Florian Richter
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
#include "../objects/text_box.hpp"
#include "../core/framerate.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../user/preferences.hpp"
#include "../input/joystick.hpp"
#include "../input/replay.hpp"
#include "../core/main.hpp"
#include "../input/keyboard.hpp"
#include "../core/i18n.hpp"
#include "../audio/audio.hpp"
#include "../audio/text_speech.hpp"
#include "../level/level.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"

#include <algorithm>

namespace TSC {

/* *** *** *** *** *** *** *** *** TextBox *** *** *** *** *** *** *** *** *** */

static unsigned int text_box_window_width = 300;
static unsigned int text_box_window_height = 200;

TextBox::TextBox(SpriteManager* sprite_manager)
    : BaseBox(sprite_manager)
{
    TextBox::Init();
}

TextBox::TextBox(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : BaseBox(sprite_manager)
{
    TextBox::Init();
    Load_Box_Properties(attributes);
    Set_Animation_Type(attributes.fetch("animation", m_anim_type));

    // text
    Set_Text(xml_string_to_string(attributes["text"]));
    m_translated_text.clear();
    m_script_text.reset();
    for (const auto& entry : attributes) {
        if (entry.first.compare(0, 5, "text-") == 0 && entry.first.size() > 5) {
            std::string locale = entry.first.substr(5);
            std::replace(locale.begin(), locale.end(), '-', '_');
            m_translated_text[locale] = xml_string_to_string(entry.second);
        }
    }
}

TextBox::~TextBox(void)
{

}

void TextBox::Init(void)
{
    m_type = TYPE_TEXT_BOX;
    box_type = m_type;
    m_can_be_on_ground = false;
    m_name = _("Text Box");

    // default is infinite times activate-able
    Set_Useable_Count(-1, true);
    Set_Animation_Type("Text");
}

TextBox* TextBox::Create_Copy() const
{
    TextBox* text_box = new TextBox(m_sprite_manager);
    text_box->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    text_box->Set_Animation_Type(m_anim_type);
    text_box->Set_Text(m_text);
    text_box->m_translated_text = m_translated_text;
    text_box->m_script_text = m_script_text;
    text_box->Set_Invisible(m_box_invisible);
    return text_box;
}

xmlpp::Element* TextBox::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = BaseBox::Save_To_XML_Node(p_element);

    Add_Property(p_node, "animation", m_anim_type);
    Add_Property(p_node, "text", m_text);
    for (const auto& entry : m_translated_text) {
        Add_Property(p_node, "text-" + entry.first, entry.second);
    }

    return p_node;
}

void TextBox::Activate(void)
{
    Activate_For(0.0);
}

void TextBox::Activate_For(double seconds)
{
    if (!Run_Activation())
        return;

    std::string language;
    const auto& text = Get_Text(&language);
    Show_Dialog(*this, text, language, seconds);
}

void TextBox::Show_Dialog(Sprite& speaker, const std::string& text, const std::string& language, double seconds)
{
    const auto& replay = Get_Level_Replay();
    const bool presentation_only = replay.Uses_Presentation_Dialogs();
    if (presentation_only && replay.Playing())
        return;

    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();
    CEGUI::MultiLineEditbox* editbox = static_cast<CEGUI::MultiLineEditbox*>(wmgr.createWindow("TSCLook256/MultiLineEditbox", "text_box_text"));

    // add to main window
    CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->addChild(editbox);

    // set on top
    editbox->setAlwaysOnTop(true);
    // set position
    float text_pos_x = speaker.m_pos_x - (text_box_window_width * 0.5f) + (speaker.m_rect.m_w * 0.5f);
    float text_pos_y = speaker.m_pos_y - 5 - text_box_window_height;

    const auto viewport = pActive_Camera->Get_Rect();
    text_pos_x = std::clamp(text_pos_x, viewport.m_x,
        viewport.m_x + viewport.m_w - text_box_window_width);
    text_pos_y = std::clamp(text_pos_y, viewport.m_y,
        viewport.m_y + viewport.m_h - text_box_window_height);

    editbox->setXPosition(CEGUI::UDim(0, (text_pos_x - pActive_Camera->m_x) * global_upscalex));
    editbox->setYPosition(CEGUI::UDim(0, (text_pos_y - pActive_Camera->m_y) * global_upscaley));
    // set size
    editbox->setWidth(CEGUI::UDim(0, text_box_window_width * global_upscalex));
    editbox->setHeight(CEGUI::UDim(0, text_box_window_height * global_upscaley));

    editbox->setText(reinterpret_cast<const CEGUI::utf8*>(text.c_str()));
    TextSpeech speech;
    if (pPreferences->m_read_text_boxes)
        speech.Speak(text, language);
    // always hide horizontal scrollbar
    editbox->getHorzScrollbar()->hide();

    bool display = true;
    const sf::Clock display_clock;

    while (!game_exit && display && (seconds <= 0.0 || display_clock.getElapsedTime().asSeconds() < seconds)) {
        while (std::optional<sf::Event> opt_event = pVideo->PollEvent()) {
            const sf::Event& input_event = *opt_event;

            if (input_event.is<sf::Event::Closed>()) {
                Handle_Input_Global(input_event);
                break;
            }
            if (const auto* keyPressed = input_event.getIf<sf::Event::KeyPressed>()) {

                // exit keys
                if (keyPressed->code == pPreferences->m_key_action || keyPressed->code == sf::Keyboard::Key::Escape || keyPressed->code == sf::Keyboard::Key::Enter || keyPressed->code == sf::Keyboard::Key::Space) {
                    display = false;
                    break;
                }
                // handled keys
                else if (!presentation_only && (keyPressed->code == pPreferences->m_key_right || keyPressed->code == pPreferences->m_key_left)) {
                    pKeyboard->Key_Down(input_event);
                }
            }
            else if (const auto* keyReleased = input_event.getIf<sf::Event::KeyReleased>()) {

                // handled keys
                if (!presentation_only && (keyReleased->code == pPreferences->m_key_right || keyReleased->code == pPreferences->m_key_left)) {
                    pKeyboard->Key_Up(input_event);
                }
            }
            else if (const auto* joyButtonPressed = input_event.getIf<sf::Event::JoystickButtonPressed>()) {
                if (joyButtonPressed->button == pPreferences->m_joy_button_action || joyButtonPressed->button == pPreferences->m_joy_button_exit) {
                    display = false;
                    break;
                }
            }
            else if (const auto* joyMoved = input_event.getIf<sf::Event::JoystickMoved>()) {
                if (!presentation_only)
                    pJoystick->Handle_Motion(input_event);
                break;
            }
        }

        if (game_exit)
            break;

        // down
        if (sf::Keyboard::isKeyPressed(pPreferences->m_key_down) || pJoystick->Down()) {
            editbox->getVertScrollbar()->setScrollPosition(editbox->getVertScrollbar()->getScrollPosition() + (editbox->getVertScrollbar()->getStepSize() * 0.25f * pFramerate->m_speed_factor));
        }
        // up
        if (sf::Keyboard::isKeyPressed(pPreferences->m_key_up) || pJoystick->Up()) {
            editbox->getVertScrollbar()->setScrollPosition(editbox->getVertScrollbar()->getScrollPosition() - (editbox->getVertScrollbar()->getStepSize() * 0.25f * pFramerate->m_speed_factor));
        }

        // Reading time must not advance the replay simulation.
        if (!presentation_only)
            speaker.Update();

        // update audio
        pAudio->Update();
        // draw
        Draw_Game();
        // render
        pVideo->Render();
        if (!presentation_only)
            pFramerate->Update();
    }

    wmgr.destroyWindow(editbox);
}

void TextBox::Update(void)
{
    if (!Can_Update_In_Range()) {
        return;
    }

    BaseBox::Update();
}

void TextBox::Set_Text(const std::string& str_text)
{
    m_text = str_text;
}

void TextBox::Set_Script_Text(const std::string& text)
{
    if (m_translated_text.empty()) {
        Set_Text(text);
    }
    else {
        m_script_text = text;
    }
}

const std::string& TextBox::Get_Text(std::string* language) const
{
    if (language)
        language->clear();
    const std::string locale = I18N_Get_Locale();
    if (m_script_text) {
        if (language)
            *language = locale;
        return *m_script_text;
    }

    const auto exact = m_translated_text.find(locale);
    if (exact != m_translated_text.end() && !exact->second.empty()) {
        if (language)
            *language = exact->first;
        return exact->second;
    }
    const auto separator = locale.find('_');
    if (separator != std::string::npos) {
        const auto translation = m_translated_text.find(locale.substr(0, separator));
        if (translation != m_translated_text.end() && !translation->second.empty()) {
            if (language)
                *language = translation->first;
            return translation->second;
        }
    }
    return m_text;
}

void TextBox::Editor_Activate(void)
{
    // BaseBox Settings first
    BaseBox::Editor_Activate();

    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    auto* appearance = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "text_box_appearance"));
    appearance->setReadOnly(true);
    for (const char* style : {"Text", "Default", "Bonus", "Power"}) {
        auto* item = new CEGUI::ListboxTextItem(style);
        appearance->addItem(item);
        if (m_anim_type == style) {
            appearance->setItemSelectState(item, true);
            appearance->setText(item->getText());
        }
    }
    appearance->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted,
        [this, appearance](const CEGUI::EventArgs&) {
            const auto* item = appearance->getSelectedItem();
            if (!item) {
                return false;
            }
            Set_Animation_Type(item->getText().c_str());
            return true;
        });
    pLevel_Editor->Add_Config_Widget(UTF8_("Animation"), UTF8_("Box appearance"), appearance);

    m_editor_text_locale.clear();

    auto* languages = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "text_box_language"));
    languages->setReadOnly(true);
    auto* default_item = new CEGUI::ListboxTextItem(UTF8_("Default text"), 0);
    languages->addItem(default_item);

    std::set<std::string> locales = {"en"};
    for (const auto& path : Get_Directory_Files(pResource_Manager->Get_Game_Translation_Directory(), ".none", true, false)) {
        locales.insert(path_to_utf8(path.filename()));
    }
    for (const auto& entry : m_translated_text) {
        locales.insert(entry.first);
    }
    for (const auto& locale : locales) {
        languages->addItem(new CEGUI::ListboxTextItem(locale, 1));
    }
    languages->setItemSelectState(default_item, true);
    languages->setText(default_item->getText());
    pLevel_Editor->Add_Config_Widget(UTF8_("Language"), UTF8_("Language of the text being edited"), languages);

    // text
    CEGUI::MultiLineEditbox* editbox = static_cast<CEGUI::MultiLineEditbox*>(wmgr.createWindow("TSCLook256/MultiLineEditbox", "text_box_text"));
    pLevel_Editor->Add_Config_Widget(UTF8_("Text"), UTF8_("Text to display when activated"), editbox, static_cast<float>(text_box_window_height));

    editbox->setWordWrapping(false);
    editbox->setText(reinterpret_cast<const CEGUI::utf8*>(m_text.c_str()));
    editbox->subscribeEvent(CEGUI::MultiLineEditbox::EventTextChanged, CEGUI::Event::Subscriber(&TextBox::Editor_Text_Text_Changed, this));
    languages->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted,
        [this, languages, editbox](const CEGUI::EventArgs&) {
            const CEGUI::ListboxItem* item = languages->getSelectedItem();
            if (!item) {
                return false;
            }
            m_editor_text_locale = item->getID() == 0 ? "" : item->getText().c_str();
            const auto translation = m_translated_text.find(m_editor_text_locale);
            std::string text;
            if (m_editor_text_locale.empty()) {
                text = m_text;
            }
            else if (translation != m_translated_text.end()) {
                text = translation->second;
            }
            m_switching_editor_locale = true;
            editbox->setText(reinterpret_cast<const CEGUI::utf8*>(text.c_str()));
            m_switching_editor_locale = false;
            return true;
        });

    // init
    Editor_Init();
}

bool TextBox::Editor_Text_Text_Changed(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    std::string str_text = static_cast<CEGUI::MultiLineEditbox*>(windowEventArgs.window)->getText().c_str();

    if (m_switching_editor_locale) {
        return true;
    }

    if (m_editor_text_locale.empty()) {
        Set_Text(str_text);
    }
    else if (str_text.empty() || str_text == "\n") {
        m_translated_text.erase(m_editor_text_locale);
    }
    else {
        m_translated_text[m_editor_text_locale] = str_text;
    }

    return true;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

const bool registered_text = Register_Level_Object<TextBox>("box", "text");

} // namespace
} // namespace TSC
