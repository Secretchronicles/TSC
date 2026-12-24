#include "../string_format.hpp"
#include "../global_basic.hpp"
#include "../game_core.hpp"
#include "../../gui/generic.hpp"
#include "../framerate.hpp"
#include "../../audio/audio.hpp"
#include "../../video/animation.hpp"
#include "../../input/keyboard.hpp"
#include "../../input/mouse.hpp"
#include "../../input/joystick.hpp"
#include "../../user/preferences.hpp"
#include "../../level/level.hpp"
#include "../../level/level_player.hpp"
#include "../../overworld/world_manager.hpp"
#include "../../video/renderer.hpp"
#include "../sprite_manager.hpp"
#include "../../overworld/overworld.hpp"
#include "../i18n.hpp"
#include "../filesystem/filesystem.hpp"
#include "../filesystem/relative.hpp"
#include "../filesystem/resource_manager.hpp"
#include "../../video/img_settings.hpp"
#include "../../objects/level_exit.hpp"
#include "../../objects/level_entry.hpp"
#include "../../objects/powerups/berry.hpp"
#include "../../objects/rescue_item.hpp"
#include "../../enemies/furball.hpp"
#include "../errors.hpp"
#include "editor.hpp"
#include <CEGUI/BasicImage.h>
#include <CEGUI/Texture.h>
#include <filesystem>
#include <functional>

#define TABPANE_OUT_OF_SIGHT_X -0.19f
#define CONFIGPANE_OUT_OF_SIGHT_X 0.99f

using namespace TSC;

namespace {

class ArtworkDialog : public DialogBoxText {
public:
    explicit ArtworkDialog(std::function<std::string(const fs::path&)> load_image)
        : m_load_image(std::move(load_image))
    {
        layout_file = "box_artwork.layout";
    }

    void Init(std::string title) override
    {
        DialogBoxText::Init(std::move(title));
        window->setModalState(true);
        auto* files = static_cast<CEGUI::Listbox*>(window->getChild("artwork_files"));
        auto* preview = window->getChild("artwork_preview");
        auto* choose = window->getChild("artwork_choose");
        choose->setText(UTF8_("Choose"));

        const auto directory = pResource_Manager->Get_Game_Pixmaps_Directory();
        auto paths = Get_Directory_Files(directory);
        paths.erase(std::remove_if(paths.begin(), paths.end(), [](const fs::path& path) {
            const auto extension = Lowercase_File_Extension(path);
            return extension != ".png" && extension != ".imgset";
        }), paths.end());
        std::sort(paths.begin(), paths.end());
        for (const auto& path : paths) {
            const auto label = path_to_utf8(path.lexically_relative(directory).generic_path());
            auto* item = new CEGUI::ListboxTextItem(reinterpret_cast<const CEGUI::utf8*>(label.c_str()));
            item->setSelectionBrushImage("TSCLook256/MultiListSelectionBrush");
            files->addItem(item);
        }

        files->subscribeEvent(CEGUI::Listbox::EventSelectionChanged, CEGUI::Event::Subscriber(
            [this, files](const CEGUI::EventArgs&) {
                if (const auto* item = files->getFirstSelectedItem())
                    box_editbox->setText(item->getText());
                return true;
            }));
        box_editbox->subscribeEvent(CEGUI::Editbox::EventTextChanged, CEGUI::Event::Subscriber(
            [this, preview](const CEGUI::EventArgs&) {
                const auto path = utf8_to_path(box_editbox->getText().c_str());
                preview->setProperty("Image", path.empty() ? std::string() : m_load_image(path));
                return true;
            }));
        choose->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(
            [this](const CEGUI::EventArgs&) {
                finished = true;
                return true;
            }));
    }

private:
    std::function<std::string(const fs::path&)> m_load_image;
};

CEGUI::Quaternion Thumbnail_Rotation(const Sprite& sprite)
{
    SurfaceRequest appearance;
    if (sprite.m_start_image) {
        sprite.Draw_Image_Editor(&appearance);
    }
    else {
        appearance.m_rot_x = sprite.Get_Start_Rotation_X();
        appearance.m_rot_y = sprite.Get_Start_Rotation_Y();
        appearance.m_rot_z = sprite.m_start_rotation;
    }

    using CEGUI::Quaternion;
    // Match SurfaceRequest's tile rotation followed by its X, Y and Z matrices.
    return Quaternion::axisAngleDegrees({0, 0, 1}, appearance.m_tile_rotation) *
           Quaternion::axisAngleDegrees({1, 0, 0}, appearance.m_rot_x) *
           Quaternion::axisAngleDegrees({0, 1, 0}, appearance.m_rot_y) *
           Quaternion::axisAngleDegrees({0, 0, 1}, appearance.m_rot_z);
}

}

Editor::Editor()
{
    mp_editor_tabpane = NULL;
    mp_menu_listbox = NULL;
    mp_object_config_pane = NULL;
    mp_status_bar = NULL;
    m_enabled = false;
    m_rested = false;
    m_visibility_timer = 0.0f;
    m_mouse_inside = false;
    m_menu_filename = boost::filesystem::path(path_to_utf8("Needs to be set by subclasses"));
    m_editor_item_tag = "Must be set by subclass";
    m_help_window_visible = false;
    m_object_config_pane_shown = false;
    mp_edited_sprite_manager = NULL;
}

Editor::~Editor()
{
    Unload();
}

/**
 * Load the CEGUI layout from disk and attach it to the root window.
 * Does not show it, use Enable() for that.
 *
 * Override in subclasses to fill the editor pane with your custom
 * items. Be sure to call this parent method before doing so, though.
 */
void Editor::Init(void)
{
    mp_editor_root = Load_Translated_Layout("editor.layout");
    mp_editor_tabpane = static_cast<CEGUI::TabControl*>(mp_editor_root->getChild("editor_tabpane"));
    mp_object_config_pane = mp_editor_root->getChild("object_config_pane");
    mp_status_bar = mp_editor_root->getChild("status_bar");
    m_tabpane_target_x_position = mp_editor_tabpane->getXPosition();
    m_object_config_pane_target_x_position = mp_object_config_pane->getXPosition();

    mp_editor_root->hide(); // Do not show for now

    // Object settings window only pops up when selecting an object.
    mp_object_config_pane->setXPosition(CEGUI::UDim(CONFIGPANE_OUT_OF_SIGHT_X, 0.0f));
    m_object_config_pane_shown = false;

    // Status bar
    mp_status_bar->setText("");

    // Ensure multiple editors (level and world) can coexist. CEGUI requires unique
    // window names in that case; m_editor_item_tag must be set by subclasses, so
    // it is a good fit for making a unique name.
    mp_editor_root->setName(m_editor_item_tag + "_editor_root");

    // Add it to the GUI root window
    CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->addChild(mp_editor_root);

    mp_menu_listbox = static_cast<CEGUI::Listbox*>(mp_editor_tabpane->getChild("editor_tab_menu/editor_menu"));
    mp_selector_radio_selection = static_cast<CEGUI::RadioButton*>(mp_editor_tabpane->getChild("editor_tab_selector/selection"));
    mp_selector_radio_secretarea = static_cast<CEGUI::RadioButton*>(mp_editor_tabpane->getChild("editor_tab_selector/secretarea"));
    mp_selector_radio_selection->setSelected(true);

    // Create the menu hierarchy
    parse_menu_file();
    populate_menu();
    Refresh_Language();

    mp_editor_tabpane->subscribeEvent(CEGUI::Window::EventMouseEntersArea, CEGUI::Event::Subscriber(&Editor::on_mouse_enter, this));
    mp_editor_tabpane->subscribeEvent(CEGUI::Window::EventMouseLeavesArea, CEGUI::Event::Subscriber(&Editor::on_mouse_leave, this));

    mp_menu_listbox->subscribeEvent(CEGUI::Listbox::EventSelectionChanged, CEGUI::Event::Subscriber(&Editor::on_menu_selection_changed, this));
    mp_selector_radio_selection->subscribeEvent(CEGUI::RadioButton::EventSelectStateChanged, CEGUI::Event::Subscriber(&Editor::on_selector_radio_changed, this));
    mp_selector_radio_secretarea->subscribeEvent(CEGUI::RadioButton::EventSelectStateChanged, CEGUI::Event::Subscriber(&Editor::on_selector_radio_changed, this));
}

void Editor::Refresh_Language()
{
    // TRANS: Editor left menu 1st tab heading. Keep this short.
    mp_editor_tabpane->getChild("editor_tab_menu")->setText(UTF8_("Menu"));
    // TRANS: Editor left menu 2nd tab heading. Keep this short.
    mp_editor_tabpane->getChild("editor_tab_items")->setText(UTF8_("Items"));
    // TRANS: Editor left menu 3rd tab heading. Keep this short.
    mp_editor_tabpane->getChild("editor_tab_selector")->setText(UTF8_("Selector"));

    mp_selector_radio_selection->setText(UTF8_("Selection"));
    mp_selector_radio_secretarea->setText(UTF8_("Secret Area"));

    for (size_t i = 0; i < mp_menu_listbox->getItemCount(); ++i) {
        auto* item = mp_menu_listbox->getListboxItemFromIndex(i);
        auto* entry = static_cast<EditorMenuEntry*>(item->getUserData());
        item->setText(UTF8_(entry->Get_Name().c_str()));
    }
    mp_menu_listbox->handleUpdatedItemData();
}

/**
 * Empties the editor panel, detaches it from the CEGUI root window
 * and destroys it. After calling this you need to call Init()
 * again to use the editor.
 */
void Editor::Unload(void)
{
    std::vector<EditorMenuEntry*>::iterator iter;
    for(iter=m_menu_entries.begin(); iter != m_menu_entries.end(); iter++)
        delete *iter;
    m_menu_entries.clear();
    m_item_catalog_loaded = false;

    if (mp_editor_root) {
        CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->removeChild(mp_editor_root);
        CEGUI::WindowManager::getSingleton().destroyWindow(mp_editor_root); // destroys child windows
        mp_editor_root = NULL;
        mp_editor_tabpane = NULL;
        mp_menu_listbox = NULL;
        mp_object_config_pane = NULL;
        mp_status_bar = NULL;
    }
}

void Editor::Toggle(SpriteManager* p_sprite_manager)
{
    if (m_enabled)
        Disable();
    else
        Enable(p_sprite_manager);
}

void Editor::Enable(SpriteManager* p_edited_sprite_manager)
{
    if (m_enabled)
        return;

    // TRANS: displayed to the user when opening the editor
    Draw_Static_Text(_("Loading"), &orange, NULL, false);
    Load_Item_Catalog();

    pAudio->Play_Sound("editor/enter.ogg");
    pMouseCursor->Set_Active(true);

    // Stop animations in the scene being edited.
    if (auto* animations = p_edited_sprite_manager->Get_Animation_Manager())
        animations->Delete_All();

    gp_hud->Hide();
    mp_editor_root->show();
    m_enabled = true;
    editor_enabled = true;
    mp_edited_sprite_manager = p_edited_sprite_manager;
    Show_Status_Message(_("Press F1 to see editor shortcuts."));

    /* Update the position rects of all objects so they are positioned
     * properly in the editor. This must come after setting
     * editor_enabled so that Update_Position_Rect() can execute the
     * editor-specific update on the initial start position. */
    SpriteList::iterator iter;
    for(iter=mp_edited_sprite_manager->objects.begin(); iter != mp_edited_sprite_manager->objects.end(); iter++) {
        Sprite*  p_sprite = *iter;
        p_sprite->Update_Position_Rect();
    }
}

void Editor::Disable(void)
{
    if (!m_enabled)
        return;

    pAudio->Play_Sound("editor/leave.ogg");
    pMouseCursor->Reset(false);
    pMouseCursor->Set_Active(false);

    Hide_Config_Panel();
    gp_hud->Show();
    m_status_message_until = {};
    mp_status_bar->setTextParsingEnabled(true);
    mp_editor_root->hide();
    m_enabled = false;
    editor_enabled = false;
    mp_edited_sprite_manager = NULL;
}

/**
 * Adds a widget to the editor's object configuration panel (that one on the right side).
 * If you pass a CEGUI::Combobox as a widget, ensure that all items are added to it
 * *before* you call this method, because this method uses the item count to calculate
 * the height of the combobox dropdown. An empty combobox still needs enough
 * height for its text field.
 *
 * Also, you should probably subscribe to the widget's change event handler so you
 * get noticed if the user interacts with the widget.
 *
 * The widget will be added together with a label to its left side whose text
 * is determined from the `name` parameter.
 *
 * \param[in] name
 * The text to display on the left-side label widget.
 *
 * \param[in] tooltip
 * A tooltip to display when hovering over the label.
 *
 * \param[in] p_settings_widget
 * The settings widget to add.
 *
 * \param obj_height
 * Height of the widget, defaulting to 28 pixels. There is usually no need to
 * specify this unless you have an unusually large widget. For the special
 * case of comboboxes, see the description above.
 */
void Editor::Add_Config_Widget(const CEGUI::String& name, const CEGUI::String& tooltip, CEGUI::Window* p_settings_widget, float obj_height /* = 28.0f */)
{
    static const float labelheight = 28.0f;

    // The settings widget must at least have the height of the label widget.
    if (obj_height < labelheight) {
        obj_height = labelheight;
    }

    // Get scrollarea
    CEGUI::ScrollablePane* p_pane = static_cast<CEGUI::ScrollablePane*>(mp_object_config_pane->getChild("tab_config/object_config_scrollarea"));
    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    CEGUI::Window* p_label = wmgr.createWindow("TSCLook256/StaticText");
    p_label->setText(name);
    p_label->setTooltipText(tooltip);

    // set size
    p_label->setWidth(CEGUI::UDim(0.5f, 0));
    p_label->setHeight(CEGUI::UDim(0, labelheight * global_upscaley));
    p_settings_widget->setWidth(CEGUI::UDim(0.5f, 0));
    p_settings_widget->setHeight(CEGUI::UDim(0, obj_height * global_upscaley));

    /* The combobox height includes the dropdown. Leave enough room to open
     * an empty list and bound longer lists so their scrollbar is available. */
    if (auto* combo = dynamic_cast<CEGUI::Combobox*>(p_settings_widget)) {
        const float list_height = std::min(combo->getItemCount() * 3 * labelheight, 8 * labelheight);
        combo->setHeight(CEGUI::UDim(0, std::max(obj_height, list_height) * global_upscaley));
    }

    // Calculate position on the scrollarea
    if (p_pane->getContentPane()->getChildCount() > 0) { // Place below existing rows
        const CEGUI::Window* p_last_window = p_pane->getContentPane()->getChildAtIdx(p_pane->getContentPane()->getChildCount() - 1);
        CEGUI::UDim new_y = p_last_window->getYPosition();
        new_y += CEGUI::UDim(0, labelheight * global_upscaley);

        p_label->setPosition(CEGUI::UVector2(CEGUI::UDim(0, 0), new_y));
        p_settings_widget->setPosition(CEGUI::UVector2(CEGUI::UDim(0.5f, 0), new_y));
    }
    else { // First entry, starting at top of container
        p_label->setPosition(CEGUI::UVector2(CEGUI::UDim(0, 0), CEGUI::UDim(0, 0)));
        p_settings_widget->setPosition(CEGUI::UVector2(CEGUI::UDim(0.5, 0), CEGUI::UDim(0, 0)));
    }

    /* Add to scrollarea. The settings window must come last as it may
     * be higher then the label window and its height is used in the
     * position calculation above. */
    p_pane->addChild(p_label);
    p_pane->addChild(p_settings_widget);
}

void Editor::Show_Config_Panel(bool centered)
{
    // Already shown
    if (m_object_config_pane_shown)
        return;

    auto position = m_object_config_pane_target_x_position;
    if (centered) {
        const auto width = mp_object_config_pane->getWidth();
        position = CEGUI::UDim((1.0f - width.d_scale) * 0.5f, -width.d_offset * 0.5f);
    }
    mp_object_config_pane->setXPosition(position);
    m_object_config_pane_shown = true;
}

void Editor::Hide_Config_Panel()
{
    // Already hidden
    if (!m_object_config_pane_shown)
        return;

    // Destroy all config widgets in the scrollarea
    CEGUI::ScrollablePane* p_pane = static_cast<CEGUI::ScrollablePane*>(mp_object_config_pane->getChild("tab_config/object_config_scrollarea"));
    while (p_pane->getContentPane()->getChildCount() > 0) {
        CEGUI::Window* p_window = p_pane->getContentPane()->getChildAtIdx(0);
        p_pane->removeChild(p_window);
        CEGUI::WindowManager::getSingleton().destroyWindow(p_window);
    }

    // Hide config panel
    mp_object_config_pane->setXPosition(CEGUI::UDim(CONFIGPANE_OUT_OF_SIGHT_X, 0.0f));
    m_object_config_pane_shown = false;
}

void Editor::Update(void)
{
    if (!m_enabled)
        return;

    // A scrollbar thumb keeps input captured while it is dragged outside the panel.
    const CEGUI::Window* capture = mp_editor_tabpane->getCaptureWindow();
    const bool panel_has_capture = capture &&
        (capture == mp_editor_tabpane || capture->isAncestor(mp_editor_tabpane));
    if (!m_mouse_inside && !panel_has_capture) {
        // Otherwise, slowly fade the panel out until it is invisible.
        // When it reaches transparency, set to fully visible again
        // and place it on the side.
        if (!m_rested) {
            float timeout = speedfactor_fps * 2;
            if (m_visibility_timer >= timeout) {
                mp_editor_tabpane->setXPosition(CEGUI::UDim(TABPANE_OUT_OF_SIGHT_X, 0.0f));
                mp_editor_tabpane->setAlpha(1.0f);

                m_rested = true;
                m_visibility_timer = 0.0f;
            }
            else {
                m_visibility_timer += pFramerate->m_speed_factor;
                float alpha_max = 1.0f;
                mp_editor_tabpane->setAlpha(alpha_max - ((alpha_max * m_visibility_timer) / timeout));
            }
        }
    }

    pMouseCursor->Editor_Update();
    Process_Input();
    update_status_bar();
}

void Editor::Draw(void)
{
    if (!m_enabled) {
        return;
    }

    const auto viewport = pActive_Camera->Get_View_Rect();
    const auto& limits = pActive_Camera->m_limit_rect;
    const float zoom = pActive_Camera->Get_View_Zoom();

    // Project the world-space camera boundaries onto the editor viewport.
    const float left = (limits.m_x - viewport.m_x) * zoom;
    const float right = (limits.m_x + limits.m_w - viewport.m_x) * zoom;
    const float top = (limits.m_y + limits.m_h - viewport.m_y) * zoom;
    const float bottom = (limits.m_y - viewport.m_y) * zoom;

    const auto horizontal = [&](float y, const Color& color) {
        if (y >= 0.0f && y <= game_res_h && right > 0.0f && left < game_res_w)
            pVideo->Draw_Line(std::max(0.0f, left), y, std::min(static_cast<float>(game_res_w), right), y, 0.124f, &color);
    };
    const auto vertical = [&](float x, const Color& color) {
        if (x >= 0.0f && x <= game_res_w && bottom > 0.0f && top < game_res_h)
            pVideo->Draw_Line(x, std::max(0.0f, top), x, std::min(static_cast<float>(game_res_h), bottom), 0.124f, &color);
    };

    // Camera limit bottom, top, left and right guides.
    horizontal(bottom, Color(static_cast<uint8_t>(0), 0, 100, 192));
    horizontal(top, Color(static_cast<uint8_t>(20), 20, 150, 192));
    vertical(left, Color(static_cast<uint8_t>(0), 100, 0, 192));
    vertical(right, Color(static_cast<uint8_t>(20), 150, 20, 192));
}

bool Editor::Key_Down(const sf::Event& evt)
{
    const sf::Event::KeyPressed* keyPressed = evt.getIf<sf::Event::KeyPressed>();
    assert(keyPressed); // Caller in Handle_Input_Global() ensures this is a KeyPressed event

    if (!m_enabled)
        return false;

    // Ignore key presses if the editor config pane is open
    if (m_object_config_pane_shown)
        return false;

    if (keyPressed->code == sf::Keyboard::Key::Z && keyPressed->control && !keyPressed->shift) {
        if (!pMouseCursor->Undo_Object_Edit())
            Show_Status_Message(_("No object edit to undo."));
        return true;
    }

    if (keyPressed->code == sf::Keyboard::Key::B && !keyPressed->control &&
        !keyPressed->shift && !keyPressed->alt && !keyPressed->system && Game_Mode == MODE_LEVEL) {
        if (pMouseCursor->Toggle_Tile_Paint()) {
            Show_Status_Message(pMouseCursor->Is_Tile_Paint_Enabled()
                ? _("Hold the left mouse button to paint tiles.")
                : _("Tile painting disabled."));
        }
        else if (!pMouseCursor->m_left && !pMouseCursor->m_mover_mode) {
            Show_Status_Message(_("Select one artwork sprite to paint with."));
        }
        return true;
    }

    // New level
    if (keyPressed->code == sf::Keyboard::Key::N && keyPressed->control) {
        Function_New();
    }
    // Save
    else if (keyPressed->code == sf::Keyboard::Key::S && keyPressed->control) {
        Function_Save();
    }
    // Save as
    else if (keyPressed->code == sf::Keyboard::Key::S && keyPressed->control && keyPressed->shift) {
        Function_Save_as();
    }
    else if (keyPressed->code == sf::Keyboard::Key::F1) {
        if (m_help_window_visible) {
            on_help_window_exit_clicked(CEGUI::EventArgs());
        }
        else {
            CEGUI::FrameWindow* p_helpframe = static_cast<CEGUI::FrameWindow*>(CEGUI::WindowManager::getSingleton().createWindow("TSCLook256/FrameWindow", "editor_help"));
            p_helpframe->setPosition(CEGUI::UVector2(CEGUI::UDim(0, (game_res_w * 0.1f) * global_upscalex), CEGUI::UDim(0, (game_res_h * 0.1f) * global_upscalex)));
            p_helpframe->setSize(CEGUI::USize(CEGUI::UDim(0, (game_res_w * 0.8f) * global_upscalex), CEGUI::UDim(0, (game_res_h * 0.8f) * global_upscalex)));
            // TRANS: Title of the editor help window
            p_helpframe->setText(UTF8_("Editor Help"));

            p_helpframe->getCloseButton()->subscribeEvent(CEGUI::PushButton::EventClicked, CEGUI::Event::Subscriber(&Editor::on_help_window_exit_clicked, this));

            CEGUI::Window* p_helptext = CEGUI::WindowManager::getSingleton().createWindow("TSCLook256/StaticText", "editor_help_text");
            p_helptext->setPosition(CEGUI::UVector2(CEGUI::UDim(0.00f, 0.0f), CEGUI::UDim(0.00f, 0.0f)));
            p_helptext->setSize(CEGUI::USize(CEGUI::UDim(1, 0.0f), CEGUI::UDim(1, 0.0f)));
            p_helptext->setProperty("VertScrollbar", "True");
            p_helptext->setProperty("FrameEnabled", "False");
            p_helptext->setProperty("BackgroundEnabled", "False");
            p_helptext->setProperty("VertFormatting", "TopAligned");

            // TRANS: This is the help window in the editor. Do not translate
            // TRANS: the color codes in the string.
            p_helptext->setText(UTF8_(" \n"
                                      "----- [colour='FFFFCF5F']General[colour='FFFFFFFF'] -----\n"
                                      " \n"
                                      "F1 - Toggle this Help Window\n"
                                      "Mouse wheel - Zoom the level editor at the pointer\n"
                                      "F8 - Open/Close the Editor\n"
                                      "F10 - Toggle sound effects\n"
                                      "F11 - Toggle music play\n"
                                      "Home - Focus Alex' start position\n"
                                      "End - Cycle camera focus through level exits\n"
                                      "PageUp - Move camera to left level edge\n"
                                      "PageDown - Move camera to right level edge\n"
                                      "Shift + PageUp - Move camera to top level edge\n"
                                      "Shift + PageDown - Move camera to bottom level edge\n"
                                      "Ctrl + G - Group selected sprites or go to a camera position\n"
                                      "Ctrl + Shift + G - Ungroup selected sprites\n"
                                      "L - In world editor: toggle walk line visibility\n"
                                      "N - Step one screen to the right ( Next Screen )\n"
                                      "P - Step one screen to the left ( Previous Screen )\n"
                                      "Ctrl + N - Create a new Level\n"
                                      "Ctrl + L - Load a Level\n"
                                      "Ctrl + W - Load an Overworld\n"
                                      "Ctrl + S - Save the current Level/World\n"
                                      "Ctrl + Shift + S - Save the current Level/World under a new name\n"
                                      " \n"
                                      "----- [colour='FFFFCF5F']Objects[colour='FFFFFFFF'] -----\n"
                                      " \n"
                                      "M - Cycle selected object(s) through collision types\n"
                                      "Collision types and their colors:\n"
                                      "   [colour='FFFF2F0F']Solid[colour='FFFFFFFF']->[colour='FFFFAF2F']Solid from above[colour='FFFFFFFF']->[colour='FFDF00FF']Climbable[colour='FFFFFFFF']->[colour='FF1FFF1F']Background[colour='FFFFFFFF']->[colour='FF1FFF1F']Foreground[colour='FFFFFFFF']\n"
                                      "O - Toggle snapping to nearby objects\n"
                                      "B - Paint with the selected artwork tile\n"
                                      "Ctrl + Z - Undo the last object edit\n"
                                      "Ctrl + A - Select all objects\n"
                                      "Ctrl + X - Cut currently selected objects\n"
                                      "Ctrl + C - Copy currently selected objects\n"
                                      "Ctrl + V or Insert - Paste current copied / cutted objects\n"
                                      "Ctrl + R - Replace the selected basic sprite(s) image with another one\n"
                                      "Del - If Mouse is over an object: Delete current object\n"
                                      "Del - If Mouse has nothing selected: Delete selected objects\n"
                                      "Numpad:\n"
                                      " + - Bring object to front\n"
                                      " - - Send object to back\n"
                                      " 2/4/6/8 - Move selected object 1 pixel into the direction\n"
                                      "Mouse:\n"
                                      " Left (Hold) - Drag objects\n"
                                      " Left (Click) - With shift to select / deselect single objects\n"
                                      " Right - Delete intersecting Object\n"
                                      " Middle - Toggle Mover Mode\n"
                                      " Ctrl + Shift + Left (Click) - Select objects with the same type\n"
                                      "Arrow keys:\n"
                                      " Use arrow keys to move around. Press shift for faster movement\n"
                                      " \n")
                );

            p_helptext->appendText(UTF8_("R - Rotate selected or hovered tiles clockwise"));

            CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();
            p_helpframe->addChild(p_helptext);
            p_root->addChild(p_helpframe);

            m_help_window_visible = true;
        }
    }
    // focus level start
    else if (keyPressed->code == sf::Keyboard::Key::Home) {
        pActive_Camera->Reset_Pos();
    }
    // move camera one screen to the right
    else if (keyPressed->code == sf::Keyboard::Key::N) {
        pActive_Camera->Move(static_cast<float>(game_res_w), 0);
    }
    // move camera one screen to the left
    else if (keyPressed->code == sf::Keyboard::Key::P) {
        pActive_Camera->Move(-static_cast<float>(game_res_w), 0);
    }
    // move camera to position
    else if (keyPressed->code == sf::Keyboard::Key::G && keyPressed->control) {
        if (keyPressed->shift) {
            pMouseCursor->Group_Selected_Objects(true);
            return true;
        }
        if (pMouseCursor->Group_Selected_Objects(false))
            return true;
        int pos_x = string_to_int(Box_Text_Input(int_to_string(static_cast<int>(pActive_Camera->m_x)), _("Position X"), true));
        int pos_y = string_to_int(Box_Text_Input(int_to_string(static_cast<int>(pActive_Camera->m_y)), _("Position Y"), true));

        pActive_Camera->Set_Pos(static_cast<float>(pos_x), static_cast<float>(pos_y));
    }
    // push selected objects into the front
    else if (keyPressed->code == sf::Keyboard::Key::Add) {
        for (SelectedObjectList::iterator itr = pMouseCursor->m_selected_objects.begin(); itr != pMouseCursor->m_selected_objects.end(); ++itr) {
            SelectedObject* sel_obj = (*itr);

            if (!sel_obj->m_obj->Is_Sprite_Managed()) {
                continue;
            }

            // last object is in front of others
            mp_edited_sprite_manager->Move_To_Back(sel_obj->m_obj);
        }
    }
    // push selected objects into the back
    else if (keyPressed->code == sf::Keyboard::Key::Subtract) {
        for (SelectedObjectList::iterator itr = pMouseCursor->m_selected_objects.begin(); itr != pMouseCursor->m_selected_objects.end(); ++itr) {
            SelectedObject* sel_obj = (*itr);

            if (!sel_obj->m_obj->Is_Sprite_Managed()) {
                continue;
            }

            // first object is behind others
            mp_edited_sprite_manager->Move_To_Front(sel_obj->m_obj);
        }
    }
    // copy into direction
    else if ((keyPressed->code == pPreferences->m_key_editor_fast_copy_up || keyPressed->code == pPreferences->m_key_editor_fast_copy_down || keyPressed->code == pPreferences->m_key_editor_fast_copy_left || keyPressed->code == pPreferences->m_key_editor_fast_copy_right) && pMouseCursor->m_hovering_object->m_obj && pMouseCursor->m_fastcopy_mode) {
        ObjectDirection dir = DIR_UNDEFINED;

        if (keyPressed->code == pPreferences->m_key_editor_fast_copy_up) {
            dir = DIR_UP;
        }
        else if (keyPressed->code == pPreferences->m_key_editor_fast_copy_down) {
            dir = DIR_DOWN;
        }
        else if (keyPressed->code == pPreferences->m_key_editor_fast_copy_left) {
            dir = DIR_LEFT;
        }
        else if (keyPressed->code == pPreferences->m_key_editor_fast_copy_right) {
            dir = DIR_RIGHT;
        }

        // get currently selected objects
        SpriteList objects = pMouseCursor->Get_Selected_Objects();
        // copy objects
        SpriteList new_objects = copy_direction(objects, dir);
        pMouseCursor->Record_Added_Objects(new_objects);

        // add new objects
        for (SpriteList::iterator itr = new_objects.begin(); itr != new_objects.end(); ++itr) {
            Sprite* obj = (*itr);

            pMouseCursor->Add_Selected_Object(obj, true);
        }

        // deselect old objects
        for (SpriteList::const_iterator itr = objects.begin(); itr != objects.end(); ++itr) {
            const Sprite* obj = (*itr);

            pMouseCursor->Remove_Selected_Object(obj);
        }
    }
    // Precise Pixel-Positioning
    else if ((keyPressed->code == pPreferences->m_key_editor_pixel_move_up || keyPressed->code == pPreferences->m_key_editor_pixel_move_down || keyPressed->code == pPreferences->m_key_editor_pixel_move_left || keyPressed->code == pPreferences->m_key_editor_pixel_move_right)) {
        int x_offset = 0;
        int y_offset = 0;

        if (keyPressed->code == pPreferences->m_key_editor_pixel_move_up) {
            y_offset = -1;
        }
        else if (keyPressed->code == pPreferences->m_key_editor_pixel_move_down) {
            y_offset = 1;
        }
        else if (keyPressed->code == pPreferences->m_key_editor_pixel_move_left) {
            x_offset = -1;
        }
        else if (keyPressed->code == pPreferences->m_key_editor_pixel_move_right) {
            x_offset = 1;
        }

        pMouseCursor->Move_Selected_Objects(x_offset, y_offset);
    }
    // deselect everything
    else if (keyPressed->code == sf::Keyboard::Key::A && keyPressed->control && keyPressed->shift) {
        pMouseCursor->Clear_Selected_Objects();
    }
    // select everything
    else if (keyPressed->code == sf::Keyboard::Key::A && keyPressed->control) {
        pMouseCursor->Clear_Selected_Objects();

        // player
        pMouseCursor->Add_Selected_Object(pActive_Player, true);
        // sprite manager
        for (SpriteList::iterator itr = mp_edited_sprite_manager->objects.begin(); itr != mp_edited_sprite_manager->objects.end(); ++itr) {
            Sprite* obj = (*itr);

            pMouseCursor->Add_Selected_Object(obj, true);
        }
    }
    // Paste copy buffer objects
    else if ((keyPressed->code == sf::Keyboard::Key::Insert || keyPressed->code == sf::Keyboard::Key::V) && keyPressed->control) {
        pMouseCursor->Paste_Copy_Objects(static_cast<float>(static_cast<int>(pMouseCursor->m_pos_x)), static_cast<float>(static_cast<int>(pMouseCursor->m_pos_y)));
    }
    // Cut selected Sprites to the copy buffer
    else if (keyPressed->code == sf::Keyboard::Key::X && keyPressed->control) {
        pMouseCursor->Clear_Copy_Objects();

        for (SelectedObjectList::iterator itr = pMouseCursor->m_selected_objects.begin(); itr != pMouseCursor->m_selected_objects.end(); ++itr) {
            SelectedObject* sel_obj = (*itr);

            pMouseCursor->Add_Copy_Object(sel_obj->m_obj);
        }

        pMouseCursor->Delete_Selected_Objects();
    }
    // Add selected Sprites to the copy buffer
    else if (keyPressed->code == sf::Keyboard::Key::C && keyPressed->control) {
        pMouseCursor->Clear_Copy_Objects();

        for (SelectedObjectList::iterator itr = pMouseCursor->m_selected_objects.begin(); itr != pMouseCursor->m_selected_objects.end(); ++itr) {
            SelectedObject* sel_obj = (*itr);

            pMouseCursor->Add_Copy_Object(sel_obj->m_obj);
        }
    }
    // Replace sprites
    else if (keyPressed->code == sf::Keyboard::Key::R && keyPressed->control) {
        replace_sprites();
    }
    else if (keyPressed->code == sf::Keyboard::Key::R && !keyPressed->alt && !keyPressed->shift && !keyPressed->system) {
        return pMouseCursor->Rotate_Selected_Tiles();
    }
    // Delete mouse object
    else if (keyPressed->code == sf::Keyboard::Key::Delete && pMouseCursor->m_hovering_object->m_obj) {
        pMouseCursor->Delete(pMouseCursor->m_hovering_object->m_obj);
    }
    // if shift got pressed remove mouse object for possible mouse selection
    else if (keyPressed->shift && pMouseCursor->m_hovering_object->m_obj) {
        pMouseCursor->Clear_Hovered_Object();
    }
    // Delete selected objects
    else if (keyPressed->code == sf::Keyboard::Key::Delete) {
        pMouseCursor->Delete_Selected_Objects();
    }
    // Snap to objects mode
    else if (keyPressed->code == sf::Keyboard::Key::O) {
        pMouseCursor->Toggle_Snap_Mode();
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;

}

bool Editor::Mouse_Down(sf::Mouse::Button button)
{
    if (!m_enabled) {
        return false;
    }

    // left
    if (button == sf::Mouse::Button::Left) {
        pMouseCursor->Left_Click_Down();

        // auto hide if enabled
        if (pMouseCursor->m_hovering_object->m_obj && pPreferences->m_editor_mouse_auto_hide) {
            pMouseCursor->Set_Active(false);
        }
    }
    // middle
    else if (button == sf::Mouse::Button::Middle) {
        // Activate fast copy mode
        if (pMouseCursor->m_hovering_object->m_obj) {
            pMouseCursor->m_fastcopy_mode = true;
            return true;
        }
        // Mover mode
        else {
            pMouseCursor->Toggle_Mover_Mode();
            return true;
        }
    }
    // right
    else if (button == sf::Mouse::Button::Right) {
        if (!pMouseCursor->m_left) {
            pMouseCursor->Delete(pMouseCursor->m_hovering_object->m_obj);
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

bool Editor::Mouse_Up(sf::Mouse::Button button)
{
    if (!m_enabled) {
        return false;
    }

    // left
    if (button == sf::Mouse::Button::Left) {
        // unhide
        if (pPreferences->m_editor_mouse_auto_hide) {
            pMouseCursor->Set_Active(true);
        }

        pMouseCursor->End_Selection();

        if (pMouseCursor->m_hovering_object->m_obj) {
            for (SelectedObjectList::iterator itr = pMouseCursor->m_selected_objects.begin(); itr != pMouseCursor->m_selected_objects.end(); ++itr) {
                SelectedObject* object = (*itr);

                // pre-update to keep particles on the correct position
                if (auto* emitter = dynamic_cast<ParticleEmitter*>(object->m_obj)) {
                    emitter->Pre_Update();
                }
            }
        }
    }
    // middle
    else if (button == sf::Mouse::Button::Middle) {
        pMouseCursor->m_fastcopy_mode = false;
    }
    else {
        // not processed
        return false;
    }

    // button got processed
    return true;
}

bool Editor::Mouse_Move(const sf::Event& evt)
{
    if (!m_enabled)
        return false;

    if (pMouseCursor->m_mover_mode) {
        if (const auto* move = evt.getIf<sf::Event::MouseMoved>())
            pMouseCursor->Mover_Update(move->position.x, move->position.y);
    }

    return false; // Bubble up
}

/**
 * Adds a graphic for a static .settings-file based object to the
 * editor menu. The object will be placed in the menu accordingly
 * (subclasses have to set the `m_editor_item_tag` member variable the
 * the master tag required for graphics to show up in this editor;
 * these are "level" and "world" for the level and world editor
 * subclasses, respectively. That is, a graphic tagged with "world"
 * will never appear in the level editor, and vice-versa.).
 *
 * \param settings_path
 * Absolute path that refers to the settings file
 * of the graphic to add.
 *
 * \param p_settings Pointer to the parsed content of the settings file.
 *
 * \returns false if the master tag is missing or the artwork cannot load,
 * true otherwise.
 */
bool Editor::Try_Add_Image_Item(boost::filesystem::path settings_path, const ImageSettingsData* p_settings)
{
    std::vector<std::string> available_tags = string_split(p_settings->m_editor_tags, ";");

    // If the master tag is not in the tag list, do not add this graphic to the
    // editor.
    if (std::find(available_tags.begin(), available_tags.end(), m_editor_item_tag) == available_tags.end())
        return false;

    // Find the menu entries that contain the tags this graphic has set.
    std::vector<EditorMenuEntry*> target_menu_entries = find_target_menu_entries_for(available_tags);
    std::vector<EditorMenuEntry*>::iterator iter;

    // Use the same resolved PNG for the thumbnail and the placed sprite.
    auto* image = pVideo->Get_Surface(settings_path);
    if (!image)
        return false;
    const auto pixmap_path = image->Get_Real_PNG_Path();
    auto* p_template_sprite = new Sprite(&m_sprite_manager);
    p_template_sprite->Set_Image(image, true);
    p_template_sprite->Set_Massive_Type(p_settings->m_massive_type);
    m_sprite_manager.Add(p_template_sprite); // Memory-manage it

    // Add the graphics to the respective menu entries' GUI panels.
    for(iter=target_menu_entries.begin(); iter != target_menu_entries.end(); iter++) {
        (*iter)->Add_Item(
            p_template_sprite,
            load_cegui_image(pixmap_path),
            p_settings->Get_Display_Name(),
            Thumbnail_Rotation(*p_template_sprite)
            );
    }

    return true;
}

/**
 * Similar to Try_Add_Image_Item(), but this method instead adds
 * a special object that is not based on a .settings file (e.g. enemies)
 * to the editor menu. Regarding tags, the function works exactly the same
 * way as Try_Add_Image_Item(), except the tags for each object are not
 * specified in a .settings file (as they don't have one), but in the
 * editor/level_items.xml or editor/world_items.xml file.
 */
bool Editor::Try_Add_Special_Item(Sprite* p_sprite)
{
    // Get the list of tags attached to this graphic.
    std::vector<std::string> available_tags = string_split(p_sprite->m_editor_tags, ";");

    // If the master tag is not in the tag list, do not add this graphic to the
    // editor.
    if (std::find(available_tags.begin(), available_tags.end(), m_editor_item_tag) == available_tags.end())
        return false;

    // Find the menu entries that contain the tags this graphic has set.
    std::vector<EditorMenuEntry*> target_menu_entries = find_target_menu_entries_for(available_tags);
    std::vector<EditorMenuEntry*>::iterator iter;

    // Some objects (like pathes) have no image at all. Others are
    // marked as "special", which means they intentionally have no
    // image. The rest is an error and needs to have the dummy image.
    boost::filesystem::path image_path;
    auto* image = p_sprite->m_start_image ? p_sprite->m_start_image : p_sprite->Get_Image(0);
    if (image)
        image_path = image->Get_Real_PNG_Path();
    else if (std::find(available_tags.begin(), available_tags.end(), "special") != available_tags.end())
        image_path = pResource_Manager->Get_Game_Pixmap("game/editor/special.png");
    else
        image_path = pResource_Manager->Get_Game_Pixmap("game/image_not_found.png");

    // Add the graphics to the respective menu entries' GUI panels.
    for(iter=target_menu_entries.begin(); iter != target_menu_entries.end(); iter++) {
        (*iter)->Add_Item(
            p_sprite,
            load_cegui_image(image_path),
            p_sprite->Create_Name(),
            Thumbnail_Rotation(*p_sprite)
            );
    }

    return true;
}

void Editor::parse_menu_file()
{
    std::string menu_file = path_to_utf8(m_menu_filename);

    // The menu XML file is so dead simple that a SAX parser would
    // simply be overkill. Leightweight XPath queries are enough.
    xmlpp::DomParser parser;
    parser.parse_file(menu_file);

#ifdef USE_LIBXMLPP3
    xmlpp::Element* p_root = parser.get_document()->get_root_node();
    xmlpp::Node::NodeSet items = p_root->find("item");

    xmlpp::Node::NodeSet::const_iterator iter;
#else
    xmlpp::Element* p_root = parser.get_document()->get_root_node();
    xmlpp::NodeSet items = p_root->find("item");

    xmlpp::NodeSet::const_iterator iter;
#endif
    for (iter=items.begin(); iter != items.end(); iter++) {
        xmlpp::Element* p_node = dynamic_cast<xmlpp::Element*>(*iter);

        std::string name   = dynamic_cast<xmlpp::Element*>(p_node->find("property[@name='name']")[0])->get_attribute("value")->get_value();
        std::string tagstr = dynamic_cast<xmlpp::Element*>(p_node->find("property[@name='tags']")[0])->get_attribute("value")->get_value();

        // Set color if available (---header--- elements have no color property)
#ifdef USE_LIBXMLPP3
        std::string colorstr = "FFFFFFFF";
        xmlpp::Node::NodeSet results = p_node->find("property[@name='color']");
#else
        std::string colorstr = "FFFFFFFF";
        xmlpp::NodeSet results = p_node->find("property[@name='color']");
#endif
        if (!results.empty())
            colorstr = dynamic_cast<xmlpp::Element*>(results[0])->get_attribute("value")->get_value();

        // Burst the tag list into its elements
        std::vector<std::string> tags = string_split(tagstr, ";");

        // Prepare informational menu object
        EditorMenuEntry* p_entry = new EditorMenuEntry(name);
        p_entry->Set_Color(Color(colorstr));
        p_entry->Set_Required_Tags(tags);

        // Mark as header element if the tag "header" is encountered.
        std::vector<std::string>::iterator iter;
        iter = std::find(tags.begin(), tags.end(), std::string("header"));
        p_entry->Set_Header((iter != tags.end()));

        // Mark as a function element (= does something special if clicked)
        // if the tag "function" is encountered.
        iter = std::find(tags.begin(), tags.end(), std::string("function"));
        p_entry->Set_Function((iter != tags.end()));

        // Store
        m_menu_entries.push_back(p_entry);
    }
}

void Editor::populate_menu()
{
    std::vector<EditorMenuEntry*>::iterator iter;

    for(iter = m_menu_entries.begin(); iter != m_menu_entries.end(); iter++) {
        CEGUI::ListboxTextItem* p_item = new CEGUI::ListboxTextItem((*iter)->Get_CEGUI_Name());
        p_item->setTextColours(CEGUI::ColourRect((*iter)->Get_Color().Get_cegui_Color()));
        p_item->setUserData(*iter);
        mp_menu_listbox->addItem(p_item);
    }
}

void Editor::Load_Item_Catalog()
{
    if (m_item_catalog_loaded)
        return;

    /* Fill in the creatable objects for each menu entry; first the
     * image items (= static sprites with a .settings file), then the
     * special items (= everything else, such as enemies).  The
     * function menu entries are handled in the
     * on_menu_selection_changed() event handler function. */
    load_image_items();
    load_special_items();
    m_item_catalog_loaded = true;
}

/// Load the static .settings-file based objects into the editor menu.
void Editor::load_image_items()
{
    const auto image_files = Get_Directory_Files(pResource_Manager->Get_Game_Pixmaps_Directory());
    std::vector<std::pair<fs::path, ImageSettingsData*>> items;

    // Parse all the settings files
    for (const fs::path& settings_path: image_files) {
        if (Lowercase_File_Extension(settings_path) != ".settings")
            continue;
        ImageSettingsParser parser;
        ImageSettingsData* p_settings = parser.Get(settings_path);
        items.push_back(std::make_pair(settings_path, p_settings));
    }

    // Sort them by the name from the settings file's contents
    std::sort(
        items.begin(),
        items.end(), [](std::pair<fs::path, ImageSettingsData*> a,
                        std::pair<fs::path, ImageSettingsData*> b) {
                         return std::get<1>(a)->m_name < std::get<1>(b)->m_name;
                     });

    // Add them all to the editor's menu
    for (std::pair<fs::path, ImageSettingsData*> pair: items) {
        fs::path settings_path = std::get<0>(pair);
        ImageSettingsData* p_settings = std::get<1>(pair);
        Try_Add_Image_Item(settings_path, p_settings);
        delete p_settings;
    }
}

/// Load the special objects into the editor menu (e.g. enemies).
void Editor::load_special_items()
{
    std::vector<Sprite*> tagged_sprites = Parse_Items_File();
    std::vector<Sprite*>::iterator iter;

    for(iter=tagged_sprites.begin(); iter != tagged_sprites.end(); iter++) {
        Try_Add_Special_Item(*iter);
    }
}

/**
 * Iterates the list of menu entries and returns a list of those whose
 * requirements match the given taglist. That is, a menu entry declares
 * a set of required tags, and if the passed graphic has all of these
 * tags set, the menu entry is included in the return list. If more
 * than the required tags are set, the entry is returned nevertheless.
 *
 * \param[in] available_tags
 * A list of tags the target graphics has set. This is what you
 * find in a .settings file of a graphic or for special items
 * in the editor/level_items.xml resp. editor/world_items.xml file.
 */
std::vector<EditorMenuEntry*> Editor::find_target_menu_entries_for(const std::vector<std::string>& available_tags)
{
    std::vector<EditorMenuEntry*> results;

    /* To show up in the editor, a graphic needs to have all tags set
     * on it that are required by a menu entry (except for the master
     * editor tag, which is checked elsewhere). */
    std::vector<EditorMenuEntry*>::iterator iter;
    for(iter=m_menu_entries.begin(); iter != m_menu_entries.end(); iter++) {
        EditorMenuEntry* p_menu_entry = *iter;
        std::vector<std::string>::iterator tag_iterator;

        // Check if all of this menu's tags are on the graphic.
        bool all_tags_available = true;
        for(tag_iterator=p_menu_entry->Get_Required_Tags().begin(); tag_iterator != p_menu_entry->Get_Required_Tags().end(); tag_iterator++) {
            if (std::find(available_tags.begin(), available_tags.end(), *tag_iterator) == available_tags.end()) {
                // Tag is missing.
                all_tags_available = false;
                break;
            }
        }

        if (all_tags_available) {
            results.push_back(p_menu_entry);
        }
    }

    return results;
}

bool Editor::on_mouse_enter(const CEGUI::EventArgs& event)
{
    m_mouse_inside = true;
    m_visibility_timer = 0.0f;
    m_rested = false;

    mp_editor_tabpane->setAlpha(1.0f);
    mp_editor_tabpane->setXPosition(m_tabpane_target_x_position);
    return true;
}

bool Editor::on_mouse_leave(const CEGUI::EventArgs& event)
{
    m_mouse_inside = false;
    return true;
}

bool Editor::on_menu_selection_changed(const CEGUI::EventArgs& event)
{
    CEGUI::ListboxItem* p_current_item = mp_menu_listbox->getFirstSelectedItem();

    // Ignore if no selection
    if (!p_current_item)
        return false;

    EditorMenuEntry* p_menu_entry = static_cast<EditorMenuEntry*>(p_current_item->getUserData());

    // Ignore clicks on headings
    if (p_menu_entry->Is_Header())
        return false;

    // Treat clicks on function elements specifically
    if (p_menu_entry->Is_Function()) {
        Activate_Function_Entry(p_menu_entry);
        return true;
    }

    // Ordinary menu item (i.e. submenu with game objects).
    p_menu_entry->Activate(mp_editor_tabpane);

    return true;
}

/**
 * Takes a function menu entry and executes the Function_*() function it
 * belongs to. These functions are intended to be overridden in subclasses.
 */
void Editor::Activate_Function_Entry(EditorMenuEntry* p_function_entry)
{
    std::vector<std::string>& tags = p_function_entry->Get_Required_Tags();
    std::vector<std::string>::const_iterator iter;

    if (std::find(tags.begin(), tags.end(), std::string("new")) != tags.end())
        Function_New();
    else if (std::find(tags.begin(), tags.end(), std::string("load")) != tags.end())
        Function_Load();
    else if (std::find(tags.begin(), tags.end(), std::string("save")) != tags.end())
        Function_Save(); // TODO: optional argument?
    else if (std::find(tags.begin(), tags.end(), std::string("save_as")) != tags.end())
        Function_Save_as();
    else if (std::find(tags.begin(), tags.end(), std::string("delete")) != tags.end())
        Function_Delete();
    else if (std::find(tags.begin(), tags.end(), std::string("settings")) != tags.end())
        Function_Settings();
    else
        throw(std::runtime_error("Invalid function menu item!"));
}

EditorMenuEntry::EditorMenuEntry(std::string name)
{
    m_name = name;
    m_element_y = 0;

    // Prepare the CEGUI items window. This will be shown whenever
    // this menu entry is clicked.
    mp_tab_pane = static_cast<CEGUI::ScrollablePane*>(CEGUI::WindowManager::getSingleton().createWindow("TSCLook256/ScrollablePane", std::string("editor_items_") + name));
    mp_tab_pane->setPosition(CEGUI::UVector2(CEGUI::UDim(0, 0), CEGUI::UDim(0.01, 0)));
    mp_tab_pane->setSize(CEGUI::USize(CEGUI::UDim(0.99, 0), CEGUI::UDim(0.95, 0)));
    mp_tab_pane->setContentPaneAutoSized(true);
}

EditorMenuEntry::~EditorMenuEntry()
{
    // TODO: Detach if still attached and destroy
    // Nonattached windows will not get destroyed, obviously
    // CEGUI::Window* p_editor_tabpane = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->getChild("tabcontrol_editor/editor_tab_items")
}

/**
 * Looks up if the given file is available in the CEGUI image manager, and
 * if so, returns the CEGUI image reference string to add (you can pass
 * this into EditorMenuEntry::Add_Item()). If not, loads the file into
 * the image manager and returns the same; further calls will return the
 * reference to the stored image. I.e., the image gets cached.
 *
 * \param path
 * Absolute path to the PNG file to load.
 *
 * \returns CEGUI image identifier that can be used everywhere CEGUI
 * expects an image.
 */
std::string Editor::load_cegui_image(boost::filesystem::path path)
{
    std::string escaped_path(path_to_utf8(path));
    // Escape the separator without colliding with characters in real filenames.
    string_replace_all(escaped_path, "%", "%25");
    string_replace_all(escaped_path, "/", "%2F");
    string_replace_all(escaped_path, "\\", "%5C");

    auto& images = CEGUI::ImageManager::getSingleton();
    if (images.isDefined(escaped_path))
        return escaped_path;

    const auto placeholder = pResource_Manager->Get_Game_Pixmap("game/image_not_found.png");
    // Match the native-path decoder used by game sprites, including Unicode
    // paths on Windows and PNG variants that CEGUI's file codec cannot read.
    sf::Image source;
    if (!source.loadFromFile(std::filesystem::path(path.native())))
        return path == placeholder ? std::string() : load_cegui_image(placeholder);

    auto& renderer = *CEGUI::System::getSingleton().getRenderer();
    CEGUI::Texture* texture = nullptr;
    try {
        texture = &renderer.createTexture(escaped_path);
        const auto size = source.getSize();
        const CEGUI::Sizef dimensions(static_cast<float>(size.x), static_cast<float>(size.y));
        texture->loadFromMemory(source.getPixelsPtr(), dimensions, CEGUI::Texture::PF_RGBA);

        auto& image = static_cast<CEGUI::BasicImage&>(images.create("BasicImage", escaped_path));
        image.setTexture(texture);
        image.setArea(CEGUI::Rectf(CEGUI::Vector2f(0.0f, 0.0f), dimensions));
    }
    catch (const CEGUI::Exception& error) {
        if (texture)
            renderer.destroyTexture(*texture);
        std::cerr << "Could not load editor thumbnail " << path_to_utf8(path)
                  << ": " << error.what() << std::endl;
        return path == placeholder ? std::string() : load_cegui_image(placeholder);
    }

    return escaped_path;
}

void EditorMenuEntry::Add_Item(Sprite* p_template_sprite, std::string cegui_img_ident, std::string name, CEGUI::Quaternion rotation)
{
    static const int labelheight = 24;
    static const int imageheight = 48; /* Also image width (square) */
    static const int yskip = 24;

    CEGUI::Window* p_label = CEGUI::WindowManager::getSingleton().createWindow("TSCLook256/StaticText"/* , std::string("label-of-") + name */);
    p_label->setText(reinterpret_cast<const CEGUI::utf8*>(name.c_str()));
    p_label->setSize(CEGUI::USize(CEGUI::UDim(1, 0), CEGUI::UDim(0, labelheight)));
    p_label->setPosition(CEGUI::UVector2(CEGUI::UDim(0, 0), CEGUI::UDim(0, m_element_y)));
    p_label->setProperty("FrameEnabled", "False");

    CEGUI::Window* p_image = CEGUI::WindowManager::getSingleton().createWindow("TSCLook256/StaticImage"/* , std::string("image-of-") + name */);
    p_image->setProperty("Image", cegui_img_ident);
    p_image->setSize(CEGUI::USize(CEGUI::UDim(0, imageheight), CEGUI::UDim(0, imageheight)));
    p_image->setPosition(CEGUI::UVector2(CEGUI::UDim(0.5, -imageheight/2) /* center on X */, CEGUI::UDim(0, m_element_y + labelheight)));
    p_image->setProperty("FrameEnabled", "False");
    p_image->setUserData(p_template_sprite);
    p_image->subscribeEvent(CEGUI::Window::EventMouseButtonDown, CEGUI::Event::Subscriber(&EditorMenuEntry::on_image_mouse_down, this));

    // Apply rotation
    p_image->setRotation(rotation);

    mp_tab_pane->addChild(p_label);
    mp_tab_pane->addChild(p_image);

    // Remember where we stopped for the next call.
    m_element_y += labelheight + imageheight + yskip;
}

/// Activate this entry's panel in the handed tabbook.
void EditorMenuEntry::Activate(CEGUI::TabControl* p_tabcontrol)
{
    CEGUI::Window* p_container = p_tabcontrol->getTabContents("editor_tab_items");

    // Detach the current scrollable pane.
    CEGUI::ScrollablePane* p_current_pane = static_cast<CEGUI::ScrollablePane*>(p_container->getChildElementAtIdx(0));
    p_container->removeChild(p_current_pane);

    // Attach our content instead.
    p_container->addChild(mp_tab_pane);

    // Switch to the items page
    p_tabcontrol->setSelectedTab("editor_tab_items");
}

bool EditorMenuEntry::on_image_mouse_down(const CEGUI::EventArgs& ev)
{
    // EventMouseButtonDown event handler receives a CEGUI::MouseEventArgs in reality,
    // see http://static.cegui.org.uk/docs/0.8.7/classCEGUI_1_1Window.html#a073c0f8e07cad39c21dce04cc2e49b3c.
    const CEGUI::MouseEventArgs& event = static_cast<const CEGUI::MouseEventArgs&>(ev);

    auto* sprites = pMouseCursor->Get_Editor_Sprite_Manager();
    if (!sprites)
        return false;

    const Sprite* p_template_sprite = static_cast<const Sprite*>(event.window->getUserData());

    // Create the new sprite
    Sprite* p_new_sprite = p_template_sprite->Copy();
    p_new_sprite->Set_Pos(pMouseCursor->m_pos_x, pMouseCursor->m_pos_y, true);

    // Move the editor tabpane to the left
    mp_tab_pane->getParent()->getParent()->getParent()->setXPosition(CEGUI::UDim(TABPANE_OUT_OF_SIGHT_X, 0));

    // Add the new sprite to the level / world and attach it to the mouse cursor,
    // ensuring the cursor is centered on the object.
    p_new_sprite->Set_Sprite_Manager(sprites);
    sprites->Add(p_new_sprite);

    pMouseCursor->Record_Added_Objects({p_new_sprite}, p_new_sprite);
    pMouseCursor->Set_Hovered_Object(p_new_sprite);
    pMouseCursor->m_left = true;
    pMouseCursor->m_hovering_object->m_mouse_offset_y = static_cast<int>(p_new_sprite->m_col_rect.m_h / 2);
    pMouseCursor->m_hovering_object->m_mouse_offset_x = static_cast<int>(p_new_sprite->m_col_rect.m_w / 2);

    return true;
}

void Editor::Select_Same_Object_Types(const Sprite* obj)
{
    if (!obj) {
        return;
    }

    const bool is_basic_sprite = obj->Is_Basic_Sprite();
    if (is_basic_sprite && !obj->m_start_image)
        return;

    const auto* furball = dynamic_cast<const Furball*>(obj);
    const auto* berry = dynamic_cast<const Berry*>(obj);
    const auto* reserve = dynamic_cast<const RescueItem*>(obj);

    for (auto* candidate : mp_edited_sprite_manager->objects) {
        if (furball) {
            // Keep the ordinary Furball variants together and bosses separate.
            const auto* other = dynamic_cast<const Furball*>(candidate);
            if (!other || other->Is_Boss() != furball->Is_Boss())
                continue;
        }
        else if (typeid(*candidate) != typeid(*obj)) {
            continue;
        }

        if (is_basic_sprite && candidate->m_start_image != obj->m_start_image)
            continue;
        if (berry && static_cast<const Berry*>(candidate)->Variant_Type() != berry->Variant_Type())
            continue;
        if (reserve && static_cast<const RescueItem*>(candidate)->Get_Item_Type() != reserve->Get_Item_Type())
            continue;

        pMouseCursor->Add_Selected_Object(candidate, true);
    }
}

void Editor::Process_Input(void)
{
    if (!m_enabled) {
        return;
    }

    // Drag Delete
    if (pKeyboard->Is_Ctrl_Down() && pMouseCursor->m_right) {
        if (auto* sprite = pMouseCursor->Get_Editor_Sprite_Under_Cursor())
            pMouseCursor->Delete(sprite);
    }

    // Camera Movement
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Right) || pJoystick->Right()) {
        if (pKeyboard->Is_Shift_Down()) {
            pActive_Camera->Move(CAMERA_SPEED * pFramerate->m_speed_factor * 3 * pPreferences->m_scroll_speed, 0.0f);
        }
        else {
            pActive_Camera->Move(CAMERA_SPEED * pFramerate->m_speed_factor * pPreferences->m_scroll_speed, 0.0f);
        }
    }
    else if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Left) || pJoystick->Left()) {
        if (pKeyboard->Is_Shift_Down()) {
            pActive_Camera->Move(-(CAMERA_SPEED * pFramerate->m_speed_factor * 3 * pPreferences->m_scroll_speed), 0.0f);
        }
        else {
            pActive_Camera->Move(-(CAMERA_SPEED * pFramerate->m_speed_factor * pPreferences->m_scroll_speed), 0.0f);
        }
    }
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Up) || pJoystick->Up()) {
        if (pKeyboard->Is_Shift_Down()) {
            pActive_Camera->Move(0.0f, -(CAMERA_SPEED * pFramerate->m_speed_factor * 3 * pPreferences->m_scroll_speed));
        }
        else {
            pActive_Camera->Move(0.0f, -(CAMERA_SPEED * pFramerate->m_speed_factor * pPreferences->m_scroll_speed));
        }
    }
    else if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::Down) || pJoystick->Down()) {
        if (pKeyboard->Is_Shift_Down()) {
            pActive_Camera->Move(0.0f, CAMERA_SPEED * pFramerate->m_speed_factor * 3 * pPreferences->m_scroll_speed);
        }
        else {
            pActive_Camera->Move(0.0f, CAMERA_SPEED * pFramerate->m_speed_factor * pPreferences->m_scroll_speed);
        }
    }
}

void Editor::Function_Exit(void)
{
    sf::Event newevt(sf::Event::KeyPressed{sf::Keyboard::Key::F8, sf::Keyboard::Scancode::F8, false, false, false, false});
    pKeyboard->Key_Down(newevt);
}

SpriteList Editor::copy_direction(const SpriteList& objects, const ObjectDirection dir) const
{
    // additional direction objects offset
    unsigned int offset = 0;

    // get the objects difference offset
    if (dir == DIR_LEFT || dir == DIR_RIGHT) {
        // first object
        const Sprite* first = objects[0];

        for (unsigned int i = 1; i < objects.size(); i++) {
            if (objects[i]->m_start_pos_x < first->m_start_pos_x) {
                first = objects[i];
            }
        }

        // last object
        const Sprite* last = objects[0];

        for (unsigned int i = 1; i < objects.size(); i++) {
            if (objects[i]->m_start_pos_x + objects[i]->m_start_rect.m_w > last->m_start_pos_x + last->m_start_rect.m_w) {
                last = objects[i];
            }
        }

        // Set X offset
        offset = static_cast<int>(last->m_start_pos_x - first->m_start_pos_x + last->m_start_rect.m_w);
    }
    else if (dir == DIR_UP || dir == DIR_DOWN) {
        // first object
        const Sprite* first = objects[0];

        for (unsigned int i = 1; i < objects.size(); i++) {
            if (objects[i]->m_start_pos_y < first->m_start_pos_y) {
                first = objects[i];
            }
        }

        // last object
        const Sprite* last = objects[0];

        for (unsigned int i = 1; i < objects.size(); i++) {
            if (objects[i]->m_start_pos_y + objects[i]->m_start_rect.m_h > last->m_start_pos_y + last->m_start_rect.m_h) {
                last = objects[i];
            }
        }

        // Set Y offset
        offset = static_cast<int>(last->m_start_pos_y - first->m_start_pos_y + last->m_start_rect.m_h);
    }

    // new copied objects
    SpriteList new_objects;

    for (SpriteList::const_iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        const Sprite* obj = (*itr);

        new_objects.push_back(copy_direction(obj, dir, offset));
    }

    // return only new objects
    return new_objects;
}

Sprite* Editor::copy_direction(const Sprite* obj, const ObjectDirection dir, int offset /* = 0 */) const
{
    float w = 0.0f;
    float h = 0.0f;

    if (dir == DIR_LEFT) {
        if (offset) {
            w = -static_cast<float>(offset);
        }
        else {
            w = -obj->m_start_rect.m_w;
        }
    }
    else if (dir == DIR_RIGHT) {
        if (offset) {
            w = static_cast<float>(offset);
        }
        else {
            w = obj->m_start_rect.m_w;
        }
    }
    else if (dir == DIR_UP) {
        if (offset) {
            h = -static_cast<float>(offset);
        }
        else {
            h = -obj->m_start_rect.m_h;
        }
    }
    else if (dir == DIR_DOWN) {
        if (offset) {
            h = static_cast<float>(offset);
        }
        else {
            h = obj->m_start_rect.m_h;
        }
    }

    // only move camera if obj is the mouse object
    if (pMouseCursor->m_hovering_object->m_obj == obj) {
        pActive_Camera->Move(w, h);
    }

    return pMouseCursor->Copy(obj, obj->m_start_pos_x + w, obj->m_start_pos_y + h);
}

fs::path Editor::Choose_Artwork(const fs::path& current, const std::string& title)
{
    ArtworkDialog dialog([this](const fs::path& path) {
        const auto extension = Lowercase_File_Extension(path);
        fs::path resolved = path;
        if (!resolved.is_absolute())
            resolved = pResource_Manager->Get_Game_Pixmaps_Directory() / resolved;
        boost::system::error_code error;
        if (!fs::is_regular_file(resolved, error))
            return std::string();

        const GLSurface* image = nullptr;
        if (extension == ".imgset")
            image = ImageSet::Fetch_Single_Image(path);
        else if (extension == ".png" || extension == ".settings")
            image = pVideo->Get_Surface(path, false);

        return image ? load_cegui_image(image->m_real_png_path) : std::string();
    });
    return utf8_to_path(dialog.Enter(path_to_utf8(current), title, false));
}

void Editor::replace_sprites(void)
{
    if (pMouseCursor->Get_Selected_Object_Size() == 0) {
        return;
    }

    if (!pMouseCursor->m_selected_objects[0]->m_obj->m_start_image) {
        return;
    }

    const auto selection_size = pMouseCursor->Get_Selected_Object_Size();
    const auto i18nstr = string_format(PL_("Change selected sprite's image", "Change selected %d sprites' images", selection_size),
                                      static_cast<int>(selection_size));

    const auto artwork = Choose_Artwork(pMouseCursor->m_selected_objects[0]->m_obj->Get_Artwork_Path(), i18nstr);
    if (!pMouseCursor->Replace_Artwork(pMouseCursor->Get_Selected_Objects(), artwork))
        Show_Status_Message(_("Could not load sprite artwork"));
}

void Editor::Show_Status_Message(const std::string& message)
{
    mp_status_bar->setTextParsingEnabled(false);
    mp_status_bar->setText(reinterpret_cast<const CEGUI::utf8*>(message.c_str()));
    m_status_message_until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
}

void Editor::update_status_bar()
{
    if (std::chrono::steady_clock::now() < m_status_message_until)
        return;

    if (m_status_message_until != std::chrono::steady_clock::time_point{}) {
        m_status_message_until = {};
        mp_status_bar->setTextParsingEnabled(true);
    }

    char status_text[512] = {'\0'};
    char mousepos[32] = {'\0'};
    char startpos[32] = {'\0'};

    std::string display_name;
    std::string target_level;
    std::string levele;
    std::string massivity;
    int uid = -1;
    Color ltarget_color = white;
    Color mass_color = white;

    // Current mouse coordinates
    snprintf(mousepos, 32, "(%d,%d)", static_cast<int>(pMouseCursor->m_pos_x), static_cast<int>(pMouseCursor->m_pos_y));

    if (pMouseCursor->m_hovering_object->m_obj) { // If the cursor is hovering about something
        // Display name
        display_name = pMouseCursor->m_hovering_object->m_obj->Create_Name();

        // UID
        uid = pMouseCursor->m_hovering_object->m_obj->m_uid;

        // Object Start position
        snprintf(startpos, 32, "(%d,%d)",
                 static_cast<int>(pMouseCursor->m_hovering_object->m_obj->m_start_pos_x),
                 static_cast<int>(pMouseCursor->m_hovering_object->m_obj->m_start_pos_y));

        // Special info about level exits/entries
        if (auto* p_exit = dynamic_cast<LevelExit*>(pMouseCursor->m_hovering_object->m_obj)) {
            ltarget_color       = p_exit->m_editor_color;
            ltarget_color.alpha = 255;

            if (p_exit->m_dest_level.empty() && p_exit->m_dest_entry.empty()) { // Level finish
                // TRANS: Displayed when hovering over the level finish object in the editor.
                target_level = _("FINISH");
            }
            else if (!p_exit->m_dest_level.empty() && !p_exit->m_dest_entry.empty()) { // entry in sublevel
                target_level = p_exit->m_dest_level;
                levele = std::string("→ ") + p_exit->m_dest_entry;
            }
            else if (p_exit->m_dest_level.empty()) { // entry in the active level
                // TRANS: Displayed when hovering over a level exit without a target level name.
                // TRANS: Do not translate the "<" and ">".
                target_level = _("<This level>");
                levele = std::string("→ ") + p_exit->m_dest_entry;
            }
            else { // sublevel without entry specification
                target_level = p_exit->m_dest_level;
            }
        }
        else if (auto* p_entry = dynamic_cast<LevelEntry*>(pMouseCursor->m_hovering_object->m_obj)) {
            ltarget_color         = p_entry->m_editor_color;
            ltarget_color.alpha   = 255;
            levele                = p_entry->m_entry_name;
        }

        // Collision type shown in the editor
        mass_color = Get_Massive_Type_Color(pMouseCursor->m_hovering_object->m_obj->m_massive_type);
        switch (pMouseCursor->m_hovering_object->m_obj->m_massive_type) {
        case MASS_PASSIVE:
            massivity = _("Background");
            break;
        case MASS_MASSIVE:
            massivity = _("Solid");
            break;
        case MASS_HALFMASSIVE:
            massivity = _("Solid from above");
            break;
        case MASS_CLIMBABLE:
            massivity = _("Climbable");
            break;
        case MASS_FRONT_PASSIVE:
            massivity = _("Foreground");
            break;
        } // No default clause -- let compiler warn about missing values
    }

    CEGUI::String ltarget_cegui_color = CEGUI::PropertyHelper<CEGUI::Colour>::toString(ltarget_color.Get_cegui_Color());
    CEGUI::String mass_cegui_color = CEGUI::PropertyHelper<CEGUI::Colour>::toString(mass_color.Get_cegui_Color());

    if (game_debug) { // Provide additional info in status bar if debug mode
        char currpos[32] = {'\0'};
        std::string zpos;

        if (pMouseCursor->m_hovering_object->m_obj) {
            snprintf(currpos, 32, "(%d,%d)",
                     static_cast<int>(pMouseCursor->m_hovering_object->m_obj->m_pos_x),
                     static_cast<int>(pMouseCursor->m_hovering_object->m_obj->m_pos_y));

            zpos = std::string("Z: ") + float_to_string(pMouseCursor->m_hovering_object->m_obj->m_pos_z, 6);
            // if also got editor z position
            if (!Is_Float_Equal(pMouseCursor->m_hovering_object->m_obj->m_editor_pos_z, 0.0f)) {
                zpos += ", Ed.Z: " + float_to_string(pMouseCursor->m_hovering_object->m_obj->m_editor_pos_z, 6);
            }

        }

        snprintf(status_text, 512, "%-13s │ %-30s │ %-13s │ [colour='%s']%-20s[colour='FFFFFFFF'] │ %s\n"
                                   "[colour='FF00FFFF']%-13s[colour='FFFFFFFF'] │ [colour='%s']%-30s[colour='FFFFFFFF'] │ UID: %-8d │ [colour='%s']%-20s[colour='FFFFFFFF'] │ %s\n",
                 mousepos, string_shorten(display_name, 30).c_str(),
                 startpos, ltarget_cegui_color.c_str(),
                 string_shorten(target_level, 20).c_str(), currpos,
                 string_shorten(Status_Bar_Ident(), 13).c_str(),
                 mass_cegui_color.c_str(), massivity.c_str(), uid,
                 ltarget_cegui_color.c_str(), string_shorten(levele, 20).c_str(),
                 zpos.c_str());
    }
    else {
        snprintf(status_text, 512, "%-13s │ %-30s │ %-13s │ [colour='%s']%s[colour='FFFFFFFF']\n"
                                   "[colour='FF00FFFF']%-13s[colour='FFFFFFFF'] │ [colour='%s']%-30s[colour='FFFFFFFF'] │ UID: %-8d │ [colour='%s']%s[colour='FFFFFFFF']\n",
                 mousepos, string_shorten(display_name, 30).c_str(),
                 startpos, ltarget_cegui_color.c_str(), target_level.c_str(),
                 string_shorten(Status_Bar_Ident(), 13).c_str(),
                 mass_cegui_color.c_str(), massivity.c_str(), uid,
                 ltarget_cegui_color.c_str(), levele.c_str());
    }

    mp_status_bar->setText(reinterpret_cast<CEGUI::utf8*>(status_text));
}

bool Editor::on_help_window_exit_clicked(const CEGUI::EventArgs& args)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();
    CEGUI::FrameWindow* p_helpframe = static_cast<CEGUI::FrameWindow*>(p_root->getChild("editor_help"));

    p_root->removeChild(p_helpframe);
    CEGUI::WindowManager::getSingleton().destroyWindow(p_helpframe);
    m_help_window_visible = false;

    return true;
}

bool Editor::on_selector_radio_changed(const CEGUI::EventArgs& args)
{
    CEGUI::RadioButton* p_selected_radio = mp_selector_radio_selection->getSelectedButtonInGroup();

    if (Game_Mode == MODE_LEVEL) {
        // The names compared to must match the widget names in the
        // layout XML file.
        if (p_selected_radio->getName() == "selection")
            pMouseCursor->Set_Drag_Mode(DRAGMODE_SELECTION);
        else if (p_selected_radio->getName() == "secretarea")
            pMouseCursor->Set_Drag_Mode(DRAGMODE_SECRETAREA);
        else {
            std::cerr << "Warning: Invalid selector radio selected" << std::endl;
        }
    }
    else if (Game_Mode == MODE_OVERWORLD) {
        // Nothing for now (no secret areas in overworlds).
        mp_selector_radio_selection->setSelected(true);
        pMouseCursor->Set_Drag_Mode(DRAGMODE_SELECTION);
    }

    return true;
}
