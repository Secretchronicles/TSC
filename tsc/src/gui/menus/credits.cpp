/***************************************************************************
 * credits.cpp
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

#include "../../core/math/random.hpp"
#include "../../core/global_basic.hpp"
#include "../../gui/menu_data.hpp"
#include "../../level/level.hpp"
#include "../../audio/audio.hpp"
#include "../../core/game_core.hpp"
#include "../../gui/generic.hpp"
#include "../../user/preferences.hpp"
#include "../../input/joystick.hpp"
#include "../../core/framerate.hpp"
#include "../../video/renderer.hpp"
#include "../../core/i18n.hpp"
#include "../../core/main.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** *** MenuCredits *** *** *** *** *** *** *** *** *** */

MenuCredits::MenuCredits(HudSprite* p_tsc_logo)
    : MenuBase()
{
    mp_tsc_logo = p_tsc_logo;
}

MenuCredits::~MenuCredits(void)
{
    mp_tsc_logo = NULL;

    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();
    std::vector<CEGUI::Window*>::iterator iter;
    for(iter=m_credit_lines.begin(); iter != m_credit_lines.end(); iter++) {
        p_root->removeChild(*iter);
        wmgr.destroyWindow(*iter);
    }
}

void MenuCredits::Init(void)
{
    MenuBase::Init();

    // clear credits
    m_draw_list.clear();

    // Load all our credits from the g_credits global string.
    size_t position = 0;
    size_t last_position = 0;
    float pos_y = game_res_h * 1.4f;
    std::string credits(g_credits);
    credits += "\n";
    while (true) {
        position = credits.find("\n", last_position + 1);

        if (position == std::string::npos)
            break;

        if (position != last_position + 1) { // Not empty line
            std::string line = credits.substr(last_position, position - last_position);

            // Strip leading newline if any (first line has none)
            if (line[0] == '\n')
                line = line.substr(1, std::string::npos);

            if (line[0] == '-') // Separator line
                Add_Credits_Line(line, pos_y, red);
            else if (line[0] == '*') // Separator line
                Add_Credits_Line(line, pos_y, red);
            else {
                float r =  Presentation_Random(80) / 100.0; // Don’t conflict with separator line color
                float g = Presentation_Random(255) / 100.0;
                float b = Presentation_Random(255) / 100.0;
                Add_Credits_Line(line, pos_y, Color(r, g, b));
            }
        }
        else { // Empty line
            Add_Credits_Line("", pos_y, white);
        }

        pos_y += 20.0f * global_upscaley;
        last_position = position;
    }

    Init_GUI();
}

void MenuCredits::Init_GUI(void)
{
    MenuBase::Init_GUI();
}

void MenuCredits::Enter(const GameMode old_mode /* = MODE_NOTHING */)
{
    // black background because of fade alpha
    glClearColor(0, 0, 0, 1);

    if (old_mode == MODE_MENU) {
        // fade in
        Menu_Fade();
    }
}

void MenuCredits::Leave(const GameMode next_mode /* = MODE_NOTHING */)
{
    if (m_exit_to_gamemode == MODE_NOTHING || m_exit_to_gamemode == MODE_MENU) {
        // fade out
        Menu_Fade(false);

        // white background
        glClearColor(1, 1, 1, 1);
    }

    // set menu gradient colors back
    pMenuCore->m_handler->m_level->Get_Background_Manager()->Get_Pointer(0)->m_color_1.alpha = 255;
    pMenuCore->m_handler->m_level->Get_Background_Manager()->Get_Pointer(0)->m_color_2.alpha = 255;
}

void MenuCredits::Exit(void)
{
    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Start.add("music_fadeout", "500");
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_MAIN));
    if (m_exit_to_gamemode != MODE_NOTHING) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(m_exit_to_gamemode));
    }
}

void MenuCredits::Update(void)
{
    MenuBase::Update();

    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    std::vector<CEGUI::Window*>::iterator iter;
    for(iter=m_credit_lines.begin(); iter != m_credit_lines.end(); iter++) {
        CEGUI::Window* text = *iter;

        // When the respective line is long out of sight, remove it from the
        // list of lines to draw.
        if (text->getYPosition().d_offset < -300) {
            p_root->removeChild(text);
            wmgr.destroyWindow(text);
            iter = m_credit_lines.erase(iter);

            // Exit loop if this was the last item (so we don't accidentally
            // do a loop with the second-past-the-end item).
            if (iter == m_credit_lines.end())
                break;
        }
        // fading out
        else if (text->getYPosition().d_offset < game_res_h * 0.3f) {
            CEGUI::ColourRect colrect = CEGUI::PropertyHelper<CEGUI::ColourRect>::fromString(text->getProperty("TextColours"));
            CEGUI::Colour color = colrect.getColourAtPoint(0.0f, 0.0f); // Entire rect has one colour
            float new_value = color.getAlpha() - 0.01;

            if (new_value < 0.0f) {
                new_value = 0.0f;
            }

            colrect.setAlpha(new_value);
            text->setProperty("TextColours", CEGUI::PropertyHelper<CEGUI::ColourRect>::toString(colrect));
        }
        // fading in
        else if (text->getYPosition().d_offset < game_res_h * 0.9f) {
            CEGUI::ColourRect colrect = CEGUI::PropertyHelper<CEGUI::ColourRect>::fromString(text->getProperty("TextColours"));
            CEGUI::Colour color = colrect.getColourAtPoint(0.0f, 0.0f); // Entire rect has one colour
            float new_value = color.getAlpha() + 0.02;

            if (new_value > 1.0f) {
                new_value = 1.0f;
            }

            colrect.setAlpha(new_value);
            text->setProperty("TextColours", CEGUI::PropertyHelper<CEGUI::ColourRect>::toString(colrect));
        }

        // default upwards scroll
        text->setYPosition(text->getYPosition() - CEGUI::UDim::px());
    }

    if (Presentation_Random(100) > 95) {
        // add particles
        ParticleEmitter* anim = new ParticleEmitter(pMenuCore->m_handler->m_level->Get_Sprite_Manager());
        anim->Set_Emitter_Rect(Presentation_Random_Float(game_res_w * 0.1f, game_res_w * 0.8f), -Presentation_Random_Float(game_res_h * 0.8f, game_res_h * 0.9f), Presentation_Random_Float(0.0f, 5.0f), Presentation_Random_Float(0.0f, 5.0f));
        unsigned int quota = 4;

        // multi-explosion
        if (Presentation_Random(2)) {
            anim->Set_Image_Filename(utf8_to_path("animation/particles/fire_2.png"));
            anim->Set_Emitter_Time_to_Live(0.4f);
            anim->Set_Emitter_Iteration_Interval(0.05f);
            anim->Set_Direction_Range(0, 360);
            anim->Set_Scale(0.3f, 0.2f);
            anim->Set_Blending(BLEND_ADD);
            anim->Set_Time_to_Live(1.8f, 1.2f);
            anim->Set_Speed(2.1f, 0.5f);
        }
        // star explosion
        else {
            quota += Presentation_Random(25);
            anim->Set_Image_Filename(utf8_to_path("animation/particles/fire_3.png"));
            anim->Set_Direction_Range(0, 360);
            anim->Set_Scale(0.2f, 0.1f);

            if (quota < 10) {
                anim->Set_Time_to_Live(2.8f, 0.5f);
                anim->Set_Speed(0.8f, 0.3f);
            }
            else {
                anim->Set_Time_to_Live(1.4f, 0.5f);
                anim->Set_Fading_Size(true);
                anim->Set_Speed(1.6f, 0.5f);
            }
        }

        anim->Set_Quota(quota);
        anim->Set_Color(Color(static_cast<uint8_t>(100 + Presentation_Random(155)), 100 + Presentation_Random(155), 100 + Presentation_Random(155)));
        anim->Set_Const_Rotation_Z(-5, 10);
        anim->Set_Vertical_Gravity(0.02f);
        anim->Set_Pos_Z(0.16f);
        anim->Emit();
        pMenuCore->m_animation_manager->Add(anim);
    }

    if (m_credit_lines.empty()) {
        Exit();
    }

    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Escape) || sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Enter) ||
            pJoystick->Button(pPreferences->m_joy_button_action) || pJoystick->Button(pPreferences->m_joy_button_exit)) {
        Exit();
    }
}

void MenuCredits::Draw(void)
{
    // do not draw if exiting
    if (Game_Action != GA_NONE) {
        return;
    }

    MenuBase::Draw();

    // darken background
    RectRequest* request = new RectRequest();
    pVideo->Draw_Rect(NULL, 0.095f, &pMenuCore->m_handler->m_level->Get_Background_Manager()->Get_Pointer(0)->m_color_2, request);
    request->m_color.red = static_cast<uint8_t>(request->m_color.red * 0.1f);
    request->m_color.green = static_cast<uint8_t>(request->m_color.green * 0.1f);
    request->m_color.blue = static_cast<uint8_t>(request->m_color.blue * 0.1f);
    request->m_color.alpha = 195;
    pRenderer->Add(request);

    Draw_End();
}

void MenuCredits::Add_Credits_Line(const std::string& text, float posy, const Color& color /* = black */)
{
    CEGUI::ColourRect colrect(color.Get_cegui_Color());
    CEGUI::String strcolrect = CEGUI::PropertyHelper<CEGUI::ColourRect>::toString(colrect);

    CEGUI::Window* p_line = CEGUI::WindowManager::getSingleton().createWindow("TSCLook256/StaticText");
    p_line->setText(reinterpret_cast<const CEGUI::utf8*>(text.c_str()));
    p_line->setProperty("FrameEnabled", "False");
    p_line->setProperty("BackgroundEnabled", "False");
    p_line->setProperty("HorzFormatting", "CentreAligned");
    p_line->setProperty("TextColours", strcolrect);
    p_line->setSize(CEGUI::USize(CEGUI::UDim(1.0f, 0.0f), CEGUI::UDim(0.05f, 0)));
    p_line->setPosition(CEGUI::UVector2(CEGUI::UDim(0.0f, 0.0f), CEGUI::UDim(0.0f, posy)));

    m_credit_lines.push_back(p_line);
    CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->addChild(p_line);
}

void MenuCredits::Menu_Fade(bool fade_in /* = true */)
{
    // logo position y
    int logo_pos_y = 0;
    // fade counter
    float counter;
    // move speed
    float move_speed;

    if (fade_in) {
        logo_pos_y = 20;
        counter = 255.0f;
        move_speed = -2.0f;
    }
    else {
        logo_pos_y = -200;
        counter = 60.0f;
        move_speed = 2.0f;
    }

    // fade out
    while (true) {
        // # Update

        if (fade_in) {
            counter -= 4.5f * pFramerate->m_speed_factor;
            move_speed -= 1.0f * pFramerate->m_speed_factor;

            if (counter < 60.0f) {
                break;
            }

            // move logo out
            if (mp_tsc_logo && mp_tsc_logo->m_pos_y > -200.0f) {
                mp_tsc_logo->Move(0.0f, move_speed);

                if (mp_tsc_logo->m_pos_y < -200.0f) {
                    mp_tsc_logo->Set_Pos_Y(-200.0f);
                }
            }
        }
        else {
            counter += 5.0f * pFramerate->m_speed_factor;
            move_speed += 1.0f * pFramerate->m_speed_factor;

            if (counter > 255.0f) {
                break;
            }

            // move logo in
            if (mp_tsc_logo && mp_tsc_logo->m_pos_y < 20.0f) {
                mp_tsc_logo->Move(0.0f, move_speed);

                if (mp_tsc_logo->m_pos_y > 20.0f) {
                    mp_tsc_logo->Set_Pos_Y(20.0f);
                }
            }
        }

        // set menu gradient colors
        pMenuCore->m_handler->m_level->Get_Background_Manager()->Get_Pointer(0)->m_color_1.alpha = static_cast<uint8_t>(counter);
        pMenuCore->m_handler->m_level->Get_Background_Manager()->Get_Pointer(0)->m_color_2.alpha = static_cast<uint8_t>(counter);

        // # Draw

        // clear
        pVideo->Clear_Screen();

        // draw menu
        pMenuCore->m_handler->Draw();
        pMenuCore->m_animation_manager->Draw();

        // create request
        RectRequest* request = new RectRequest();
        pVideo->Draw_Rect(NULL, 0.095f, &pMenuCore->m_handler->m_level->Get_Background_Manager()->Get_Pointer(0)->m_color_2, request);
        request->m_color.red = static_cast<uint8_t>(request->m_color.red * 0.1f);
        request->m_color.green = static_cast<uint8_t>(request->m_color.green * 0.1f);
        request->m_color.blue = static_cast<uint8_t>(request->m_color.blue * 0.1f);
        request->m_color.alpha = 255 - static_cast<uint8_t>(counter);
        // add request
        pRenderer->Add(request);

        pVideo->Render();

        // # framerate
        pFramerate->Update();
        // if vsync is disabled then limit the fps to reduce the CPU usage
        if (!pPreferences->m_video_vsync) {
            Correct_Frame_Time(100);
        }
    }
}

} // namespace TSC
