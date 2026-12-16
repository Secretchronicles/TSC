#include "../core/string_format.hpp"
#include "../core/global_basic.hpp"
#include "../core/global_game.hpp"
#include "../core/game_core.hpp"
#include "../video/color.hpp"
#include "../objects/sprite.hpp"
#include "../objects/movingsprite.hpp"
#include "../core/i18n.hpp"
#include "../audio/audio.hpp"
#include "../video/gl_surface.hpp"
#include "../level/collection_records.hpp"
#include "../level/level.hpp"
#include "../level/level_manager.hpp"
#include "../level/level_player.hpp"
#include "../objects/powerups/powerup.hpp"
#include "../scripting/events/jewel_100_event.hpp"
#include "../core/property_helper.hpp"
#include "../core/framerate.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/sprite_manager.hpp"
#include "hud.hpp"

// 35 is the number of pixels set in berry's .settings file.
#define BERRY_WIDTH  35 * global_upscalex
#define BERRY_HEIGHT 35 * global_upscaley

// 48px is just slightly bigger.
#define ITEMBOX_WIDTH 48 * global_upscalex
#define ITEMBOX_HEIGHT 48 * global_upscaley

// Sizing found by trial&error.
#define JEWEL_WIDTH 16 * global_upscalex
#define JEWEL_HEIGHT 16 * global_upscaley

// Sizing found by trial&error.
#define ALEX_HEAD_WIDTH 48 * global_upscalex
#define ALEX_HEAD_HEIGHT 24 * global_upscaley

// Number of seconds to display HUD messages, times the speedfactor
#define TEXT_DISPLAY_TIME 2.0f * speedfactor_fps

// Number of seconds to display the mini points (the points shown
// e.g. next to a killed enemy), times the speedfactor.
#define MINIPOINTS_DISPLAY_TIME 2.0f * speedfactor_fps

// Number of lives the player has at start.
#define PLAYER_DEFAULT_LIVES 3

// extern variables
TSC::Hud* TSC::gp_hud = NULL;

using namespace TSC;
Hud::Hud()
    : m_points(0), m_jewels(0), m_lives(PLAYER_DEFAULT_LIVES),
      mp_display_item(NULL), m_rescue_item_type(TYPE_UNDEFINED),
      m_elapsed_time(0), m_last_time(std::chrono::system_clock::now()),
      m_text_counter(0.0f), mp_hud_root(NULL), mp_points_label(NULL), mp_time_label(NULL),
      mp_jewels_label(NULL), mp_lives_label(NULL),
      mp_waypoint_label(NULL), mp_world_label(NULL), mp_message_text(NULL), mp_item_image(NULL)
{
    load_hud_images_into_cegui();

    mp_hud_root = static_cast<CEGUI::FrameWindow*>(
        Load_Translated_Layout("hud.layout"));

    mp_points_label   = mp_hud_root->getChild("points");
    mp_time_label     = mp_hud_root->getChild("time");
    mp_jewels_label   = mp_hud_root->getChild("jewels");
    mp_lives_label    = mp_hud_root->getChild("lives");
    mp_waypoint_label = mp_hud_root->getChild("world_waypoint");
    mp_world_label    = mp_hud_root->getChild("world_name");
    mp_message_text   = mp_hud_root->getChild("message");
    mp_item_image     = mp_hud_root->getChild("itembox_image/item_image");
    mp_key_inventory  = mp_hud_root->getChild("key_inventory");

    mp_hud_root->hide();
    CEGUI::System::getSingleton()
        .getDefaultGUIContext()
        .getRootWindow()
        ->addChild(mp_hud_root);

    mp_warning_text = Load_Translated_Layout("warning.layout");
    CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->addChild(mp_warning_text);

    mp_editor_caption = Load_Translated_Layout("editor_cinematic_caption.layout");
    CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow()->addChild(mp_editor_caption);

    // Hide by default
    mp_message_text->hide();
    mp_item_image->hide();

    Screen_Size_Changed();

    // Set initial values. Using methods rather than bare assignment
    // so translations can kick in for the HUD elements.
    Set_Points(0);
    Set_Jewels(0);
    Set_Elapsed_Time(0);
    Set_Lives(PLAYER_DEFAULT_LIVES);
}

Hud::~Hud()
{
    // Delete all instances of unfinished minipoints
    std::vector<MiniPoints*>::iterator iter;
    for(iter=m_active_mini_points.begin(); iter != m_active_mini_points.end(); iter++) {
        delete (*iter);
    }
    m_active_mini_points.clear();

    CEGUI::System::getSingleton()
        .getDefaultGUIContext()
        .getRootWindow()
        ->removeChild(mp_hud_root);

    CEGUI::WindowManager::getSingleton().destroyWindow(mp_hud_root);
    CEGUI::WindowManager::getSingleton().destroyWindow(mp_warning_text);
    CEGUI::WindowManager::getSingleton().destroyWindow(mp_editor_caption);
}

void Hud::Show()
{
    mp_hud_root->show();
    Set_Boss_Health(Game_Mode == MODE_LEVEL && pActive_Level
                    ? pActive_Level->Get_Boss_Health() : std::nullopt);

    // Show/Hide the mode-specific widgets.
    if (Game_Mode == MODE_LEVEL) {
        mp_time_label->show();
        mp_hud_root->getChild("itembox_image")->show();
        mp_waypoint_label->hide();
        mp_world_label->hide();
    }
    else if (Game_Mode == MODE_OVERWORLD) {
        mp_time_label->hide();
        mp_hud_root->getChild("itembox_image")->hide();
        mp_waypoint_label->show();
        mp_world_label->show();
    }
    Update_Key_Inventory();
}

void Hud::Set_Boss_Health(std::optional<float> fraction)
{
    auto* meter = static_cast<CEGUI::ProgressBar*>(mp_hud_root->getChild("boss_health"));
    if (fraction)
        meter->setProgress(*fraction);
    meter->setVisible(fraction.has_value());
}

void Hud::Hide()
{
    mp_hud_root->hide();
}

void Hud::Update_Key_Inventory()
{
    auto* partner = Game_Mode == MODE_LEVEL && !editor_enabled && pActive_Level
        ? pActive_Level->Get_Sprite_Manager()->Get_Local_Partner() : nullptr;
    auto* first = mp_hud_root->getChild("coop_inventory_left");
    auto* second = mp_hud_root->getChild("coop_inventory_right");
    first->setVisible(partner != nullptr);
    second->setVisible(partner != nullptr);
    mp_hud_root->getChild("itembox_image")->setVisible(Game_Mode == MODE_LEVEL && !partner);
    if (partner) {
        const auto item_name = [](SpriteType item) -> const char* {
            switch (item) {
            case TYPE_BERRY_GROWTH: return _("Growth berry");
            case TYPE_BERRY_ICE: return _("Ice berry");
            case TYPE_FIREPLANT: return _("Fire berry");
            case TYPE_BERRY_GHOST: return _("Ghost berry");
            default: return _("Empty");
            }
        };
        const auto first_text = string_format(_("P1 Keys: %s  Item: %s"),
            std::to_string(pLevel_Player->Get_Keys()).c_str(), item_name(Get_Item()));
        const auto second_text = string_format(_("P2 Keys: %s  Item: %s"),
            std::to_string(partner->Get_Keys()).c_str(), item_name(partner->Get_Local_Reserve()));
        first->setText(reinterpret_cast<const CEGUI::utf8*>(first_text.c_str()));
        second->setText(reinterpret_cast<const CEGUI::utf8*>(second_text.c_str()));
    }
    const auto count = Game_Mode == MODE_LEVEL && !editor_enabled && pLevel_Manager && !partner
        ? Collection::Read(pLevel_Manager->m_game_values.level, Collection::run_keys) : 0;
    mp_key_inventory->setVisible(count > 0);
    if (count > 0)
        mp_key_inventory->getChild("count")->setText(std::to_string(count));
}

void Hud::Update()
{
    Update_Key_Inventory();
    // Update elapsed time
    if (Game_Mode == MODE_LEVEL) {
        // Do not add to elapsed time while in editor. m_last_time
        // still needs updating, because the subtraction in `else'
        // below would otherwise add the in-editor time in one big step.
        if (editor_level_enabled) {
            m_last_time = std::chrono::system_clock::now();
        }
        else {
            // Increase elapsed time by taking the differentw to m_last_time.
            std::chrono::system_clock::time_point time_now = std::chrono::system_clock::now();
            std::chrono::milliseconds time_elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(time_now - m_last_time);

            m_elapsed_time += time_elapsed.count();
            m_last_time     = time_now;
            const int seconds = m_elapsed_time / 1000;

            mp_time_label->setText(string_format(_("Time %02d:%02d"), seconds / 60, seconds % 60));
        }
    }

    // Update all minipoints
    std::vector<MiniPoints*>::iterator iter;
    for(iter=m_active_mini_points.begin(); iter != m_active_mini_points.end();) {
        if ((*iter)->Update()) {
            // If they're done displaying, delete them and remove them from the vector.
            delete (*iter);
            iter = m_active_mini_points.erase(iter);
        }
        else {
            iter++;
        }
    }

    if (mp_warning_text->isVisible() && std::chrono::steady_clock::now() >= m_warning_until) {
        mp_warning_text->hide();
    }

    if (m_editor_caption_ticks > 0.0f) {
        m_editor_caption_ticks -= pFramerate->m_speed_factor;
        if (m_editor_caption_ticks <= 0.0f || !editor_enabled || Game_Mode != MODE_LEVEL)
            Clear_Editor_Cinematic_Caption();
    }

    // Update text counter if a message is displayed
    if (mp_message_text->isVisible()) {
        m_text_counter -= pFramerate->m_speed_factor;
        if (m_text_counter <= 0) {
            mp_message_text->hide();
            m_text_counter = 0;
        }
    }
}

void Hud::Set_Points(long points)
{
    m_points = points;

    mp_points_label->setText(string_format(_("Points %08ld"), m_points));
}

void Hud::Add_Points(long points, float x /* = 0.0f */, float y /* = 0.0f */, std::string strtext /* = "" */, const Color& color /* = 255 */, bool allow_multiplier /* = false */)
{
    if (allow_multiplier) {
        points = static_cast<unsigned int>(pLevel_Player->m_kill_multiplier * static_cast<float>(points));
    }

    Set_Points(m_points + points);

    if (Is_Float_Equal(x, 0.0f) || Is_Float_Equal(y, 0.0f) || m_active_mini_points.size() > 50) {
        return;
    }

    // if empty set the points as text
    if (strtext.empty()) {
        strtext = int_to_string(points);
    }

    m_active_mini_points.push_back(new MiniPoints(strtext, x, y, color));
}

void Hud::Add_Combo_Points(const LevelPlayer& player, long points, float x, float y, const Color& color)
{
    Add_Points(static_cast<unsigned int>(player.m_kill_multiplier * static_cast<float>(points)),
               x, y, "", color);
}

void Hud::Reset_Points()
{
    Set_Points(0);
}

long Hud::Get_Points()
{
    return m_points;
}

void Hud::Set_Jewels(int jewels)
{
    Set_Jewels(jewels, pLevel_Player);
}

void Hud::Set_Jewels(int jewels, LevelPlayer* player)
{
    m_jewels = jewels;

    while (m_jewels >= 100) {
        m_jewels -= 100;
        pAudio->Play_Sound("item/live_up_2.ogg", RID_1UP_MUSHROOM);
        Add_Lives(1);

        if (player && !player->m_auto_destroy) {
            Add_Points(0, player->m_pos_x + player->m_rect.m_w / 3, player->m_pos_y + 5, "1UP", lightred);
            Scripting::Jewel100Event evt;
            evt.Fire(*player);
        }
    }

    mp_jewels_label->setText(string_format("%02d", m_jewels));

    // Change text colour with more and more jewels collected
    // OLD Color color = Color(static_cast<uint8_t>(255), 255, 255 - (gold * 2));
}

void Hud::Add_Jewels(int jewels, LevelPlayer* player)
{
    Set_Jewels(m_jewels + jewels, player);
}

void Hud::Reset_Jewels()
{
    Set_Jewels(0);
}

int Hud::Get_Jewels()
{
    return m_jewels;
}

void Hud::Set_Lives(int lives)
{
    m_lives = lives;

    if (m_lives > 99)
        m_lives = 99;

    mp_lives_label->setText(string_format("[colour='FF00FF00']%02d x", m_lives));
}

void Hud::Add_Lives(int lives)
{
    Set_Lives(m_lives + lives);
}

void Hud::Reset_Lives()
{
    Set_Lives(PLAYER_DEFAULT_LIVES);
}

int Hud::Get_Lives()
{
    return m_lives;
}

void Hud::Set_Elapsed_Time(uint32_t milliseconds)
{
    m_elapsed_time = milliseconds;
}

void Hud::Reset_Elapsed_Time()
{
    m_elapsed_time = 0;
    m_last_time = std::chrono::system_clock::now();
}

uint32_t Hud::Get_Elapsed_Time()
{
    return m_elapsed_time;
}

void Hud::Set_Item(int item_type, bool sound /* = true */)
{
    // play sound (savegame load is not in MODE_LEVEL)
    if (Game_Mode == MODE_LEVEL && sound) {
        pAudio->Play_Sound("itembox_set.ogg");
    }

    const char* image;
    switch (item_type) {
    case TYPE_BERRY_GROWTH:
        image = "hud_berry_growth";
        break;
    case TYPE_BERRY_ICE:
        image = "hud_berry_ice";
        break;
    case TYPE_FIREPLANT:
        image = "hud_berry_fire";
        break;
    case TYPE_UNDEFINED: // Request to empty the item box
        image = "";
        break;
    default:
        std::cerr << "Warning: Unsupported item type stored in HUD item box, changing to normal berry" << std::endl;
        item_type = TYPE_BERRY_GROWTH;
        image = "hud_berry_growth";
        break;
    }

    m_rescue_item_type = static_cast<SpriteType>(item_type);
    mp_item_image->setProperty("Image", image);
    mp_item_image->show();
}

void Hud::Reset_Item(void)
{
    m_rescue_item_type = TYPE_UNDEFINED;
    mp_item_image->hide();
}

SpriteType Hud::Get_Item(void)
{
    return m_rescue_item_type;
}

void Hud::Reset()
{
    Reset_Points();
    Reset_Jewels();
    Reset_Lives();
    Reset_Elapsed_Time();
    Reset_Item();
}

void Hud::Set_Waypoint_Name(std::string name, Color color)
{
    // TODO: Apply color
    mp_waypoint_label->setText(name);
}

void Hud::Set_World_Name(std::string name)
{
    mp_world_label->setText(std::string("[colour='FFFFFF00']") + name);
}

void Hud::Set_Text(std::string message)
{
    mp_message_text->setText(reinterpret_cast<const CEGUI::utf8*>(message.c_str())); // Caller has to translate it
    mp_message_text->show();
    m_text_counter = TEXT_DISPLAY_TIME;
}

void Hud::Set_Editor_Cinematic_Caption(const std::string& message)
{
    mp_editor_caption->setText(reinterpret_cast<const CEGUI::utf8*>(message.c_str()));
    mp_editor_caption->show();
    m_editor_caption_ticks = TEXT_DISPLAY_TIME;
}

void Hud::Clear_Editor_Cinematic_Caption()
{
    mp_editor_caption->hide();
    m_editor_caption_ticks = 0.0f;
}

void Hud::Show_Warning(const std::string& message)
{
    mp_warning_text->setText(reinterpret_cast<const CEGUI::utf8*>(message.c_str()));
    m_warning_until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    mp_warning_text->show();
}

void Hud::load_hud_images_into_cegui()
{
    CEGUI::ImageManager& imgmanager = CEGUI::ImageManager::getSingleton();

    imgmanager.addFromImageFile("hud_key", "game/items/level_key.png", "ingame-images");
    imgmanager.addFromImageFile("hud_jewel",   "game/hud_jewel.png",   "ingame-images");
    imgmanager.addFromImageFile("hud_alex",    "game/hud_alex.png",    "ingame-images");
    imgmanager.addFromImageFile("hud_itembox", "game/hud_itembox.png", "ingame-images");

    // HUD item images are independent of editor thumbnails and the disk cache.
    imgmanager.addFromImageFile("hud_berry_growth", "game/items/berry_big.png", "ingame-images");
    imgmanager.addFromImageFile("hud_berry_fire", "game/items/fireberry_1.png", "ingame-images");
    imgmanager.addFromImageFile("hud_berry_ice", "game/items/berry_ice.png", "ingame-images");
}

/**
 * Call this whenever the screen's resolution changes. It adjusts the
 * sizing of the HUD images according to global_upscalex and global_upscaley,
 * which need to be set previously to calling this function.
 */
void Hud::Screen_Size_Changed()
{
    // Size of the jewel image
    mp_hud_root->getChild("jewel_image")->setSize(CEGUI::USize(CEGUI::UDim(0, JEWEL_WIDTH),
                                                               CEGUI::UDim(0, JEWEL_HEIGHT)));

    mp_key_inventory->getChild("icon")->setSize(CEGUI::USize(CEGUI::UDim(0, JEWEL_WIDTH),
                                                             CEGUI::UDim(0, JEWEL_HEIGHT)));
    mp_key_inventory->getChild("count")->setXPosition(CEGUI::UDim(0, JEWEL_WIDTH + 4 * global_upscalex));

    // Size of Alex head image
    mp_hud_root->getChild("alex_image")->setSize(CEGUI::USize(CEGUI::UDim(0, ALEX_HEAD_WIDTH),
                                                              CEGUI::UDim(0, ALEX_HEAD_HEIGHT)));


    // Size & position the item box and its contents
    mp_hud_root->getChild("itembox_image")->setSize(CEGUI::USize(CEGUI::UDim(0, ITEMBOX_WIDTH),
                                                                 CEGUI::UDim(0, ITEMBOX_HEIGHT)));

    mp_item_image->setArea(CEGUI::UDim(0.5, -(0.5*BERRY_WIDTH)),
                           CEGUI::UDim(0.5, -(0.5*BERRY_HEIGHT)),
                           CEGUI::UDim(0, BERRY_WIDTH),
                           CEGUI::UDim(0, BERRY_HEIGHT));
}

HudSprite::HudSprite(SpriteManager* sprite_manager)
    : Sprite(sprite_manager)
{
    m_camera_range = 0;
    m_pos_z = 0.13f;

    Set_Ignore_Camera(true);
}

HudSprite::~HudSprite(void)
{

}

HudSprite* HudSprite::Create_Copy() const
{
    HudSprite* hud_sprite = new HudSprite(m_sprite_manager);
    hud_sprite->Set_Image(m_start_image);
    hud_sprite->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    hud_sprite->m_sprite_array = m_sprite_array;
    hud_sprite->m_massive_type = m_massive_type;
    hud_sprite->Set_Ignore_Camera(m_no_camera);
    hud_sprite->Set_Shadow_Pos(m_shadow_pos);
    hud_sprite->Set_Shadow_Color(m_shadow_color);
    return hud_sprite;
}

MiniPoints::MiniPoints(std::string pointstext, float x, float y, Color color)
    : mp_label(NULL), m_counter(MINIPOINTS_DISPLAY_TIME),
      m_x(x), m_y(y)
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // TODO: Apply color

    mp_label = wmgr.createWindow("TSCLook256/Label");
    mp_label->setText(pointstext);
    p_root->addChild(mp_label);
}

MiniPoints::~MiniPoints()
{
    CEGUI::Window* p_root = CEGUI::System::getSingleton().getDefaultGUIContext().getRootWindow();
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    p_root->removeChild(mp_label);
    wmgr.destroyWindow(mp_label);
    mp_label = NULL;
}

/**
 * Decreases the internal show counter, updates the position of the text as
 * required to adjust to camera movements, and returns true if the text is
 * not displayed anymore and can thus be deleted. Otherwise returns false,
 * which means you need to keep the object around.
 *
 * Call this once per frame.
 */
bool MiniPoints::Update()
{
    if (m_counter <= 0)
        return true;
    else {
        // Have it move upwards a little with each frame
        m_y -= 0.4f;

        // Now resolve the position (CEGUI expects coordinates always
        // relative to the current screen, it does not now the level
        // coordinates that are stored in m_x, m_y).
        float x = m_x - pLevel_Manager->m_camera->m_x;
        float y = m_y - pLevel_Manager->m_camera->m_y;

        mp_label->setPosition(CEGUI::UVector2(CEGUI::UDim(0, x), CEGUI::UDim(0, y)));
        mp_label->setAlpha(static_cast<float>(m_counter) / static_cast<float>(MINIPOINTS_DISPLAY_TIME));

        // Decrease display counter
        m_counter -= pFramerate->m_speed_factor;
        return false;
    }
}
