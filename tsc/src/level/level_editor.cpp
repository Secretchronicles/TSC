#include "../core/global_basic.hpp"
#include "../core/game_core.hpp"
#include "../gui/generic.hpp"
#include "../core/framerate.hpp"
#include "../audio/audio.hpp"
#include "../video/animation.hpp"
#include "../input/keyboard.hpp"
#include "../input/mouse.hpp"
#include "../input/joystick.hpp"
#include "../user/preferences.hpp"
#include "../level/level.hpp"
#include "../level/level_player.hpp"
#include "../level/level_loader.hpp"
#include "../overworld/world_manager.hpp"
#include "../video/renderer.hpp"
#include "../core/sprite_manager.hpp"
#include "../overworld/overworld.hpp"
#include <cassert>
#include <boost/filesystem/fstream.hpp>
#include "../core/i18n.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/editor/editor_items_loader.hpp"
#include "../core/xml_attributes.hpp"
#include "../core/errors.hpp"
#include "../gui/hud.hpp"
#include "../objects/level_exit.hpp"
#include "level_player.hpp"
#include "level_settings.hpp"
#include "level_editor.hpp"

using namespace TSC;

// extern
cEditor_Level* TSC::pLevel_Editor = NULL;

cEditor_Level::cEditor_Level()
    : cEditor()
{
    mp_level = NULL;
    m_editor_item_tag = "level";
    m_menu_filename = pResource_Manager->Get_Game_Editor("level_menu.xml");
    load_background_images_into_cegui();
    m_focused_exit = 0;
}

cEditor_Level::~cEditor_Level()
{
}

/* This function adds the files in pixmaps/game/background into
 * CEGUI's image manager, as one-image imagesets (cf. cEditor.load_cegui_images()
 * and cHud.load_images_into_cegui()). These images use the specifically
 * assigned resource group "backgrounds" (see cVideo.Init_CEGUI()).
 * They are used in the background preview in the editor's level background
 * tab. */
void cEditor_Level::load_background_images_into_cegui()
{
    CEGUI::ImageManager& imgmanager   = CEGUI::ImageManager::getSingleton();
    std::vector<fs::path> backgrounds = Get_Directory_Files(pResource_Manager->Get_Game_Pixmaps_Directory() / utf8_to_path("game") / utf8_to_path("background"), ".png");

    for(fs::path bgfile: backgrounds) {
        // Strip leading directory components (CEGUI wants relative path to resource group)
        // Subdirectories are not supported.
        bgfile = bgfile.filename();

        // Strip trailing .png for background name (looks nicer on referencing)
        std::string bgname = path_to_utf8(bgfile);
        size_t pos = bgname.find(".png");
        bgname.replace(pos, 4, "");

        // Add image into CEGUI
        imgmanager.addFromImageFile(bgname, path_to_utf8(bgfile), "backgrounds");
    }
}

void cEditor_Level::Enable(cSprite_Manager* p_sprite_manager)
{
    if (m_enabled)
        return;

    cEditor::Enable(p_sprite_manager);
    // The player is separate from the sprite manager's object list.
    pLevel_Player->Update_Position_Rect();
    mp_level->Pause_All_Timers();
    m_focused_exit = 0;
    editor_level_enabled = true;
    m_last_backup = std::chrono::steady_clock::now();
}

void cEditor_Level::Disable(void)
{
    if (!m_enabled)
        return;

    cEditor::Disable();
    pLevel_Player->Update_Position_Rect();
    mp_level->Continue_All_Timers();
    editor_level_enabled = false;
}

bool cEditor_Level::Key_Down(const sf::Event& evt)
{
    const sf::Event::KeyPressed* keyPressed = evt.getIf<sf::Event::KeyPressed>();
    assert(keyPressed); // Caller in Handle_Input_Global() ensures this is a KeyPressed event

    if (!m_enabled)
        return false;

    // Ignore key presses if the editor config pane is open
    if (m_object_config_pane_shown)
        return false;

    // Handle general commands
    if (cEditor::Key_Down(evt)) {
        return true;
    }
    // cycle levelexits
    else if (keyPressed->code == sf::Keyboard::Key::End) {
        std::vector<cLevel_Exit*> level_exits;
        for (cSprite_List::iterator itr = mp_edited_sprite_manager->objects.begin(); itr != mp_edited_sprite_manager->objects.end(); ++itr) {
            cSprite* obj = (*itr);
            if (obj->m_sprite_array == ARRAY_ACTIVE && obj->m_type == TYPE_LEVEL_EXIT) {
                level_exits.push_back(static_cast<cLevel_Exit*>(obj));
            }
        }

        if (level_exits.size() > 0) { // If there are any level exits (e.g., if level finish is scripting-only, there will be no exits)
            // The user might have deleted exits, then m_focused_exit is wrong.
            // Start back at zero.
            if (m_focused_exit >= level_exits.size())
                m_focused_exit = 0;

            pActive_Camera->Set_Pos(
                level_exits[m_focused_exit]->m_pos_x - (game_res_w * 0.5f),
                level_exits[m_focused_exit]->m_pos_y - (game_res_h * 0.5f));

            m_focused_exit++;
        }
    }
    // Move camera to level top edge
    else if (keyPressed->code == sf::Keyboard::Key::PageUp && keyPressed->shift) {
        pActive_Camera->Set_Pos(pActive_Camera->m_x, pActive_Level->m_camera_limits.m_h);
    }
    // Move camera to level bottom edge
    else if (keyPressed->code == sf::Keyboard::Key::PageDown && keyPressed->shift) {
        pActive_Camera->Set_Pos(pActive_Camera->m_x, -static_cast<float>(game_res_h));
    }
    // Move camera to level left edge
    else if (keyPressed->code == sf::Keyboard::Key::PageUp) {
        pActive_Camera->Set_Pos(0, pActive_Camera->m_y);
    }
    // Move camera to level right edge
    else if (keyPressed->code == sf::Keyboard::Key::PageDown) {
        pActive_Camera->Set_Pos(pActive_Level->m_camera_limits.m_w - static_cast<float>(game_res_w), pActive_Camera->m_y);
    }
    // Handle level-editor-specific commands
    else if (keyPressed->code == sf::Keyboard::Key::M) {
        if (!pMouseCursor->m_selected_objects.empty()) {
            cSprite* mouse_obj = pMouseCursor->m_selected_objects[0]->m_obj;

            // change state of the base object
            if (cycle_object_massive_type(mouse_obj)) {
                // change selected objects state to the base object state
                for (SelectedObjectList::iterator itr = pMouseCursor->m_selected_objects.begin(); itr != pMouseCursor->m_selected_objects.end(); ++itr) {
                    cSprite* obj = (*itr)->m_obj;

                    // skip base object
                    if (obj == mouse_obj) {
                        continue;
                    }

                    // set state
                    obj->Set_Massive_Type(mouse_obj->m_massive_type);
                }
            }
        }
    }
    else {
        // not processed
        return false;
    }

    // key got processed
    return true;
}

void cEditor_Level::Set_Level(cLevel* p_level)
{
    if (mp_level != p_level) {
        m_backup_checkpoint.reset();
        m_offer_backup = true;
        m_defer_backup = false;
        m_last_backup = std::chrono::steady_clock::now();
    }
    mp_level = p_level;
    m_settings_screen.Set_Level(p_level);
}

fs::path cEditor_Level::Get_Backup_Path(const fs::path& filename) const
{
    const bool user_level = filename.parent_path() == pResource_Manager->Get_User_Level_Directory();
    return pResource_Manager->Get_User_Data_Directory() / "level-backups"
        / (user_level ? "user" : "shipped") / filename.filename();
}

void cEditor_Level::Remove_Backup(const fs::path& filename)
{
    boost::system::error_code error;
    fs::remove(Get_Backup_Path(filename), error);
    if (error) {
        std::cerr << "Could not remove level backup: " << error.message() << std::endl;
    }
}

bool cEditor_Level::Offer_Backup_Recovery()
{
    const auto source = Get_Backup_Path(mp_level->m_level_filename);
    if (!File_Exists(source)) {
        return false;
    }

    const int choice = Box_Question(_("Open the automatic backup as a new level?"), true);
    if (choice < 0) {
        m_defer_backup = true;
        return false;
    }
    if (choice == 0) {
        Remove_Backup(mp_level->m_level_filename);
        return false;
    }

    fs::path pending;
    try {
        const auto directory = pResource_Manager->Get_User_Level_Directory();
        const auto copy = directory
            / utf8_to_path(mp_level->Get_Level_Name() + "-recovered-" + fs::unique_path("%%%%-%%%%-%%%%").string() + ".tsclvl");

        pending = directory / fs::unique_path("%%%%-%%%%-%%%%.tmp");
        fs::copy_file(source, pending);
        fs::rename(pending, copy);
        Remove_Backup(mp_level->m_level_filename);

        Game_Action = GA_ENTER_LEVEL;
        Game_Mode_Type = MODE_TYPE_LEVEL_CUSTOM;
        Game_Action_Data_Middle.add("load_level", path_to_utf8(copy).c_str());
        Game_Action_Data_End.add("activate_editor", "1");
        return true;
    }
    catch (const fs::filesystem_error& error) {
        if (!pending.empty()) {
            boost::system::error_code ignored;
            fs::remove(pending, ignored);
        }
        m_defer_backup = true;
        std::cerr << "Could not recover level backup: " << error.what() << std::endl;
        Show_Status_Message(_("Couldn't recover the level backup."));
        return false;
    }
}

void cEditor_Level::Update_Backup()
{
    const auto path = Get_Backup_Path(mp_level->m_level_filename);
    fs::path pending;
    try {
        auto checkpoint = mp_level->Serialize_For_Backup();
        if (m_backup_checkpoint && checkpoint != *m_backup_checkpoint) {
            fs::create_directories(path.parent_path());
            pending = path.parent_path() / fs::unique_path("%%%%-%%%%-%%%%.tmp");
            {
                fs::ofstream out(pending, std::ios::binary);
                out.exceptions(std::ios::badbit | std::ios::failbit);
                out << checkpoint;
                out.close();
            }
            fs::rename(pending, path);
        }
        m_backup_checkpoint = std::move(checkpoint);
    }
    catch (const std::exception& error) {
        if (!pending.empty()) {
            boost::system::error_code ignored;
            fs::remove(pending, ignored);
        }
        std::cerr << "Could not back up level: " << error.what() << std::endl;
        Show_Status_Message(_("Couldn't back up the level."));
    }
}

void cEditor_Level::Update()
{
    if (m_enabled && mp_level && mp_level->Is_Loaded() && Game_Action == GA_NONE) {
        if (m_offer_backup) {
            m_offer_backup = false;
            if (Offer_Backup_Recovery()) {
                return;
            }
        }

        const auto interval = std::chrono::minutes(pPreferences->m_editor_backup_minutes);
        const auto now = std::chrono::steady_clock::now();
        if (!m_defer_backup && interval.count() > 0 &&
            (!m_backup_checkpoint || now - m_last_backup >= interval)) {
            m_last_backup = now;
            Update_Backup();
        }
    }

    cEditor::Update();
}

bool cEditor_Level::Function_New(void)
{
    std::string level_name = Box_Text_Input(_("Create a new Level"), C_("level", "Name"));

    // aborted
    if (level_name.empty()) {
        return false;
    }

    // if it already exists
    if (!pLevel_Manager->Get_Path(level_name, true).empty()) {
        gp_hud->Set_Text(_("Level ") + level_name + _(" already exists"));
        return false;
    }

    Game_Action = GA_ENTER_LEVEL;
    Game_Action_Data_Start.add("music_fadeout", "1000");
    Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_BLACK));
    Game_Action_Data_Start.add("screen_fadeout_speed", "3");
    Game_Action_Data_Middle.add("new_level", level_name.c_str());
    Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_RANDOM));
    Game_Action_Data_End.add("screen_fadein_speed", "3");

    gp_hud->Set_Text(_("Created ") + level_name);
    return true;
}

void cEditor_Level::Function_Load(void)
{
    std::string level_name = C_("level", "Name");

    // valid level
    while (level_name.length()) {
        level_name = Box_Text_Input(level_name, _("Load a Level"), level_name.compare(C_("level", "Name")) == 0);

        // aborted
        if (level_name.empty()) {
            break;
        }

        // if available
        boost::filesystem::path level_path = pLevel_Manager->Get_Path(level_name);
        if (!level_path.empty()) {
            Game_Action = GA_ENTER_LEVEL;
            Game_Mode_Type = MODE_TYPE_LEVEL_CUSTOM;
            Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_BLACK_TILED_RECTS));
            Game_Action_Data_Start.add("screen_fadeout_speed", "3");
            Game_Action_Data_Middle.add("load_level", level_name.c_str());
            Game_Action_Data_Middle.add("reset_save", "1");
            Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_BLACK));
            Game_Action_Data_End.add("screen_fadein_speed", "3");

            gp_hud->Set_Text(_("Loaded ") + path_to_utf8(Trim_Filename(level_path, false, false)));

            break;
        }
        // not found
        else {
            pAudio->Play_Sound("error.ogg");
        }
    }
}

void cEditor_Level::Function_Save(bool with_dialog /* = false */)
{
    // not loaded
    if (!pActive_Level->Is_Loaded()) {
        return;
    }

    // if denied
    if (with_dialog && !Box_Question(_("Save ") + pActive_Level->Get_Level_Name() + " ?")) {
        return;
    }

    const auto original = pActive_Level->m_level_filename;
    if (pActive_Level->Save()) {
        Remove_Backup(original);
        m_backup_checkpoint.reset();
        m_defer_backup = false;
    }
}

void cEditor_Level::Function_Save_as(void)
{
    std::string levelname = Box_Text_Input(_("Save Level as"), _("New name"), true);

    // aborted
    if (levelname.empty()) {
        return;
    }

    const auto original = pActive_Level->m_level_filename;
    pActive_Level->Set_Filename(levelname, false);
    if (pActive_Level->Save()) {
        Remove_Backup(original);
        m_backup_checkpoint.reset();
        m_defer_backup = false;
    }
    else {
        pActive_Level->m_level_filename = original;
    }
}

void cEditor_Level::Function_Delete(void)
{
    std::string levelname = pActive_Level->Get_Level_Name();
    const fs::path filename = pActive_Level->m_level_filename;
    if (filename.parent_path() != pResource_Manager->Get_User_Level_Directory()) {
        gp_hud->Show_Warning(_("Shipped levels cannot be deleted from the editor."));
        return;
    }
    if (!File_Exists(filename)) {
        gp_hud->Set_Text(_("Level was not yet saved"));
        return;
    }

    // if denied
    if (!Box_Question(_("Delete and Unload ") + levelname + " ?")) {
        return;
    }

    pActive_Level->Delete();
    Remove_Backup(filename);
    Disable();

    Game_Action = GA_ENTER_MENU;
    Game_Action_Data_Start.add("music_fadeout", "1000");
    Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_BLACK));
    Game_Action_Data_Start.add("screen_fadeout_speed", "3");
    Game_Action_Data_Middle.add("load_menu", int_to_string(MENU_MAIN));
    if (Game_Mode_Type != MODE_TYPE_LEVEL_CUSTOM) {
        Game_Action_Data_Middle.add("menu_exit_back_to", int_to_string(MODE_OVERWORLD));
    }
    Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_BLACK));
    Game_Action_Data_End.add("screen_fadein_speed", "3");
}

void cEditor_Level::Function_Settings(void)
{
    Game_Action = GA_ENTER_LEVEL_SETTINGS;
    Game_Action_Data_Start.add("screen_fadeout", int_to_string(EFFECT_OUT_BLACK));
    Game_Action_Data_Start.add("screen_fadeout_speed", "3");
    Game_Action_Data_End.add("screen_fadein", int_to_string(EFFECT_IN_BLACK));
    Game_Action_Data_End.add("screen_fadein_speed", "3");
}

std::vector<cSprite*> cEditor_Level::items_loader_callback(const std::string& name, XmlAttributes& attributes, int engine_version, cSprite_Manager* p_sprite_manager, void* p_data)
{
    return cLevelLoader::Create_Level_Objects_From_XML_Tag(name, attributes, engine_version, p_sprite_manager);
}

std::vector<cSprite*> cEditor_Level::Parse_Items_File()
{
    cEditorItemsLoader parser;
    parser.parse_file(pResource_Manager->Get_Game_Editor("level_items.xml"), &m_sprite_manager, NULL, items_loader_callback);
    return parser.get_tagged_sprites();
}

bool cEditor_Level::cycle_object_massive_type(cSprite* obj) const
{
    // empty object or lava
    if (!obj || obj->m_sprite_array == ARRAY_LAVA) {
        return false;
    }

    if (obj->m_massive_type == MASS_FRONT_PASSIVE) {
        obj->Set_Massive_Type(MASS_MASSIVE);
    }
    else if (obj->m_massive_type == MASS_MASSIVE) {
        obj->Set_Massive_Type(MASS_HALFMASSIVE);
    }
    else if (obj->m_massive_type == MASS_HALFMASSIVE) {
        obj->Set_Massive_Type(MASS_CLIMBABLE);
    }
    else if (obj->m_massive_type == MASS_CLIMBABLE) {
        obj->Set_Massive_Type(MASS_PASSIVE);
    }
    else if (obj->m_massive_type == MASS_PASSIVE) {
        obj->Set_Massive_Type(MASS_FRONT_PASSIVE);
    }
    // invalid object type
    else {
        return false;
    }

    return true;
}

std::string cEditor_Level::Status_Bar_Ident() const
{
    if (mp_level)
        return mp_level->Get_Level_Name();
    else
        return "--";
}

/* Translations for the level editor's menu entries. This has to match
 * the content in data/editor/level_menu.xml. An always-false if is
 * used, because the strings are sourced from the XML. This only
 * exists here to make xgettext(1) find them. */
#if 0
// TRANS: Level editor left menu's entries follow
static std::string values[] = {_("---Sprites---"),
                               _("Green Ground"),
                               _("Desert Ground"),
                               _("Sand Ground"),
                               _("Castle Ground"),
                               _("Cave Ground"),
                               _("Underground"),
                               _("Plastic Ground"),
                               _("Jungle Ground"),
                               _("Snow Ground"),
                               _("Blocks"),
                               _("Clouds"),
                               _("Hedges"),
                               _("Trees"),
                               _("Plants"),
                               _("Cactus"),
                               _("Platforms"),
                               _("Pipes"),
                               _("Small Pipes"),
                               _("Pipe Connectors"),
                               _("Library"),
                               _("Hills"),
                               _("Signs"),
                               _("Ropes"),
                               _("Doors"),
                               _("Bones"),
                               _("Windows"),
                               _("Candy"),
                               _("Stuff"),
                               _("---Objects---"),
                               _("Boxes"),
                               _("Enemies"),
                               _("Special"),
                               _("---Functions---"),
                               _("New"),
                               _("Load"),
                               _("Save"),
                               _("Save as"),
                               _("Delete"),
                               _("Settings")};
#endif
