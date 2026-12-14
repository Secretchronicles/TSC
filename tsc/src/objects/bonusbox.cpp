/***************************************************************************
 * bonusbox.cpp  -  class for bonusbox
 *
 * Copyright © 2003 - 2011 Florian Richter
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

#include "../core/math/random.hpp"
#include "../level/object_factory.hpp"
#include "../objects/bonusbox.hpp"
#include "../objects/powerups/berry.hpp"
#include "../objects/powerups/fireplant.hpp"
#include "../objects/powerups/lemon.hpp"
#include "../gui/hud.hpp"
#include "../level/level_player.hpp"
#include "../audio/audio.hpp"
#include "../core/framerate.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level_editor.hpp"
#include "../core/game_core.hpp"
#include "../objects/jewel.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/i18n.hpp"
#include "../core/global_basic.hpp"
#include "../video/gl_surface.hpp"
#include "../core/sprite_manager.hpp"
#include "../level/level.hpp"
#include "../level/level_settings.hpp"
#include "../core/editor/editor.hpp"
#include "../level/level_editor.hpp"

#include "../user/savegame/save_level.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>

using namespace std;

namespace TSC {

namespace {
constexpr const char* bonus_box_animations[] = {N_("Default"), N_("Bonus"), N_("Power")};
}

/* *** *** *** *** *** *** *** *** BonusBox *** *** *** *** *** *** *** *** *** */

BonusBox::BonusBox(SpriteManager* sprite_manager)
    : BaseBox(sprite_manager)
{
    BonusBox::Init();
}

BonusBox::BonusBox(XmlAttributes& attributes, SpriteManager* sprite_manager)
    : BaseBox(sprite_manager)
{
    BonusBox::Init();
    Load_Box_Properties(attributes);

    // Validate the serialized item code before converting it to the sprite enum.
    const int item = SaveLevelObject::Read_Int(attributes, "item").value_or(TYPE_UNDEFINED);
    switch (item) {
    case TYPE_UNDEFINED:
    case TYPE_POWERUP:
    case TYPE_BERRY_GROWTH:
    case TYPE_FIREPLANT:
    case TYPE_BERRY_ICE:
    case TYPE_BERRY_GHOST:
    case TYPE_BERRY_LIFE:
    case TYPE_LEMON:
    case TYPE_JEWEL:
    case TYPE_BERRY_POISON:
        Set_Bonus_Type(static_cast<SpriteType>(item));
        break;
    default:
        cerr << "Error : Unknown BonusBox Item type : " << item << endl;
        Set_Bonus_Type(TYPE_UNDEFINED);
        break;
    }
    // force best possible item
    Set_Force_Best_Item(string_to_int(attributes["force_best_item"]));
    // gold color
    if (box_type == TYPE_JEWEL)
        Set_Jewel_Color(Get_Color_Id(attributes.fetch("gold_color", "blue")));
}

BonusBox::~BonusBox(void)
{
    for (auto* item : m_active_items) {
        delete item;
    }

    m_active_items.clear();
}

void BonusBox::Init(void)
{
    m_type = TYPE_BONUS_BOX;
    m_force_best_item = false;
    m_camera_range = 5000;
    m_can_be_on_ground = false;

    Set_Animation_Type("Bonus");
    box_type = TYPE_UNDEFINED;
    m_jewel.reset();
    m_name = _("Bonusbox Empty");

    mp_force_best_item_box = NULL;
    mp_jewel_color_box      = NULL;
}

BonusBox* BonusBox::Create_Copy() const
{
    BonusBox* bonusbox = new BonusBox(m_sprite_manager);
    bonusbox->Set_Pos(m_start_pos_x, m_start_pos_y, true);
    bonusbox->Set_Animation_Type(m_anim_type);
    bonusbox->Set_Bonus_Type(box_type);
    bonusbox->Set_Invisible(m_box_invisible);
    bonusbox->Set_Force_Best_Item(m_force_best_item);
    if (m_jewel)
        bonusbox->Set_Jewel_Color(m_jewel->color);
    bonusbox->Set_Useable_Count(m_start_useable_count, true);
    return bonusbox;
}

xmlpp::Element* BonusBox::Save_To_XML_Node(xmlpp::Element* p_element)
{
    xmlpp::Element* p_node = BaseBox::Save_To_XML_Node(p_element);

    // force best possible item
    Add_Property(p_node, "force_best_item", m_force_best_item);
    // Keep the legacy XML property for jewel boxes.
    if (m_jewel)
        Add_Property(p_node, "gold_color", Get_Color_Name(m_jewel->color));

    return p_node;
}

void BonusBox::Load_From_Savegame(SaveLevelObject* save)
{
    BaseBox::Load_From_Savegame(save);

    for (auto* item : m_active_items)
        delete item;
    m_active_items.clear();

    // Emerging prizes belong to the box until they reach the level's sprite manager.
    for (std::size_t index = 0;; ++index) {
        const auto key = "prize_" + std::to_string(index);
        if (!save->exists(key + "_type"))
            break;

        const auto type = save->Read_Int(key + "_type");
        const auto x = save->Read_Float(key + "_x");
        const auto start_y = save->Read_Float(key + "_start_y");
        const auto y = save->Read_Float(key + "_y");
        if (!type || !x || !start_y || !y)
            continue;

        std::unique_ptr<PowerUp> item;
        switch (*type) {
        case TYPE_FIREPLANT:
            item = std::make_unique<FirePlant>(m_sprite_manager);
            break;
        case TYPE_BERRY_GROWTH:
        case TYPE_BERRY_LIFE:
        case TYPE_BERRY_POISON:
        case TYPE_BERRY_ICE:
        case TYPE_BERRY_GHOST: {
            auto berry = std::make_unique<Berry>(m_sprite_manager);
            berry->Set_Type(static_cast<SpriteType>(*type));
            item = std::move(berry);
            break;
        }
        default:
            continue;
        }

        item->Set_Pos(save->Read_Float(key + "_start_x").value_or(*x), *start_y, true);
        item->Set_Runtime_Pos(*x, *y);
        item->m_counter = std::max(0.0f, save->Read_Float(key + "_elapsed").value_or(0.0f));
        item->m_pos_z = m_pos_z - m_pos_z_delta;
        item->Set_Spawned(true);
        m_active_items.push_back(item.get());
        item.release();
    }

    Update_Valid_Update();
}

bool BonusBox::Save_To_Savegame_XML_Node(xmlpp::Element* element) const
{
    if (!BaseBox::Save_To_Savegame_XML_Node(element))
        return false;

    std::size_t index = 0;
    for (const auto* item : m_active_items) {
        if (!item->m_active)
            continue;
        const auto* berry = dynamic_cast<const Berry*>(item);
        if (!berry && !dynamic_cast<const FirePlant*>(item))
            continue;

        const auto key = "prize_" + std::to_string(index++);
        Add_Property(element, key + "_type", berry ? berry->Variant_Type() : TYPE_FIREPLANT);
        SaveLevelObject::Write_Float(element, (key + "_x").c_str(), item->m_pos_x);
        if (item->m_start_pos_x != item->m_pos_x)
            SaveLevelObject::Write_Float(element, (key + "_start_x").c_str(), item->m_start_pos_x);
        SaveLevelObject::Write_Float(element, (key + "_start_y").c_str(), item->m_start_pos_y);
        SaveLevelObject::Write_Float(element, (key + "_y").c_str(), item->m_pos_y);
        SaveLevelObject::Write_Float(element, (key + "_elapsed").c_str(), item->m_counter);
    }
    return true;
}

void BonusBox::Set_Useable_Count(int count, bool new_startcount /* = false */)
{
    BaseBox::Set_Useable_Count(count, new_startcount);

    // disable
    if (!m_useable_count) {
        Set_Image_Set("disabled");
    }
    // enable
    else {
        Set_Image_Set("main");
    }

    Update_Valid_Update();
}

void BonusBox::Set_Bonus_Type(SpriteType bonus_type)
{
    // already set
    if (box_type == bonus_type) {
        return;
    }

    box_type = bonus_type;
    m_jewel.reset();

    // set item image
    if (box_type == TYPE_UNDEFINED) {
        m_item_image = NULL;
        m_name = _("Bonusbox Empty");
    }
    else if (box_type == TYPE_POWERUP) {
        // force always best item
        m_force_best_item = true;
        m_item_image = pVideo->Get_Surface("game/editor/unknown.png");
    }
    else if (box_type == TYPE_BERRY_GROWTH) {
        m_item_image = ImageSet::Fetch_Single_Image("game/items/berry_big.imgset");
        m_name = _("Bonusbox Berry");
    }
    else if (box_type == TYPE_FIREPLANT) {
        m_item_image = ImageSet::Fetch_Single_Image("game/items/berry_fire.imgset");
        m_name = _("Bonusbox Fire berry");
    }
    else if (box_type == TYPE_BERRY_ICE) {
        m_item_image = ImageSet::Fetch_Single_Image("game/items/berry_ice.imgset");
        m_name = _("Bonusbox Ice berry");
    }
    else if (box_type == TYPE_BERRY_GHOST) {
        m_item_image = ImageSet::Fetch_Single_Image("game/items/berry_ghost.imgset");
        m_name = _("Bonusbox Ghost berry");
    }
    else if (box_type == TYPE_BERRY_LIFE) {
        m_item_image = ImageSet::Fetch_Single_Image("game/items/berry_life.imgset");
        m_name = _("Bonusbox 1-Up berry");
    }
    else if (box_type == TYPE_LEMON) {
        m_item_image = ImageSet::Fetch_Single_Image("game/items/lemon.imgset");
        m_name = _("Bonusbox Lemon");
    }
    else if (box_type == TYPE_JEWEL) {
        m_jewel.emplace();
        Set_Jewel_Color(m_jewel->color);
    }
    else if (box_type == TYPE_BERRY_POISON) {
        m_item_image = ImageSet::Fetch_Single_Image("game/items/berry_poison.imgset");
        m_name = _("Bonusbox Poisonous berry");
    }
    else {
        m_item_image = NULL;
        cerr << "Error : Unknown BonusBox Item type : " << box_type << endl;
    }
}

void BonusBox::Set_Force_Best_Item(bool enable)
{
    // can't be set if random
    if (box_type == TYPE_POWERUP) {
        return;
    }

    m_force_best_item = enable;
}

GLSurface* BonusBox::JewelContents::Image() const
{
    return ImageSet::Fetch_Single_Image(color == COL_RED ? "game/items/goldpiece/red/jewel.imgset"
                                                        : "game/items/goldpiece/yellow/jewel.imgset");
}

const char* BonusBox::JewelContents::Name() const
{
    return color == COL_RED ? _("Bonusbox Red Jewel") : _("Bonusbox Jewel");
}

void BonusBox::JewelContents::Spawn(const BonusBox& box, LevelPlayer* player) const
{
    pAudio->Play_Sound("item/jewel_1.ogg");
    auto* jewel = new JumpingJewel(box.m_sprite_manager, color, player);
    const float x = box.m_pos_x - ((box.m_item_image->m_w - box.m_rect.m_w) / 2);
    jewel->Set_Pos(x, box.m_pos_y, true);
    box.m_sprite_manager->Add(jewel);
}

void BonusBox::Set_Jewel_Color(DefaultColor new_color)
{
    if (!m_jewel)
        return;

    m_jewel->color = new_color == COL_RED ? COL_RED : COL_BLUE;
    m_item_image = m_jewel->Image();
    m_name = m_jewel->Name();
}

std::optional<DefaultColor> BonusBox::Get_Jewel_Color() const
{
    if (!m_jewel)
        return std::nullopt;
    return m_jewel->color;
}

void BonusBox::Activate(void)
{
    auto* scene_player = m_sprite_manager ? m_sprite_manager->Get_Scene_Player() : nullptr;
    Activate_With_Player(dynamic_cast<LevelPlayer*>(scene_player));
}

void BonusBox::Activate_For_Player(LevelPlayer& player)
{
    if (player.m_sprite_manager == m_sprite_manager)
        Activate_With_Player(&player);
}

void BonusBox::Activate_With_Player(LevelPlayer* player)
{
    auto* scene = m_sprite_manager;
    if (!scene || !m_active || m_auto_destroy || m_useable_count == 0)
        return;

    ObjectCollision credit;
    if (player)
        credit.Set_Target(*player, player == scene->Get_Scene_Player() ? -1 : scene->Get_Array_Num(player));

    const auto source_id = Get_Collision_Id();
    if (!Run_Activation() || Get_Collision_Id() != source_id || !m_active || m_auto_destroy)
        return;

    if (!credit.Resolve_Target(scene))
        player = nullptr;

    bool random = false;

    // random
    if (box_type == TYPE_POWERUP) {
        int r = Gameplay_Random(5);

        if (r == 0) {
            box_type = TYPE_BERRY_GROWTH;
        }
        else if (r == 1) {
            box_type = TYPE_FIREPLANT;
        }
        else if (r == 2) {
            box_type = TYPE_BERRY_ICE;
        }
        else if (r == 3) {
            box_type = TYPE_BERRY_GHOST;
        }
        else if (r == 4) {
            box_type = TYPE_LEMON;
        }

        random = true;
    }

    const auto current_alex_type = !player ? ALEX_BIG
        : player->m_alex_type == ALEX_GHOST ? player->m_alex_type_temp_power : player->m_alex_type;
    const bool has_reserve = player && player == pLevel_Player && gp_hud && gp_hud->Get_Item();

    // the item from this box
    PowerUp* box_item = nullptr;

    // no item
    if (box_type == TYPE_UNDEFINED) {
        pAudio->Play_Sound("item/empty_box.wav");
    }
    // check if lower item should be used if no force best item
    else if (player && !m_force_best_item && (box_type == TYPE_FIREPLANT || box_type == TYPE_BERRY_ICE) &&
             (current_alex_type == ALEX_SMALL || ((current_alex_type == ALEX_FIRE || current_alex_type == ALEX_ICE) && !has_reserve))) {
        pAudio->Play_Sound("sprout_1.ogg");

        Berry* mushroom = new Berry(m_sprite_manager);
        mushroom->Set_Pos(m_pos_x - ((m_item_image->m_w - m_rect.m_w) / 2), m_pos_y - ((m_item_image->m_h - m_rect.m_h) / 2), true);
        box_item = mushroom;
    }
    else if (box_type == TYPE_FIREPLANT) {
        pAudio->Play_Sound("sprout_1.ogg");
        box_item = new FirePlant(m_sprite_manager);
        box_item->Set_Pos(m_pos_x - ((m_item_image->m_w - m_rect.m_w) / 2), m_pos_y, true);
    }
    else if (box_type == TYPE_BERRY_GROWTH || box_type == TYPE_BERRY_LIFE || box_type == TYPE_BERRY_POISON || box_type == TYPE_BERRY_ICE || box_type == TYPE_BERRY_GHOST) {
        pAudio->Play_Sound("sprout_1.ogg");

        Berry* mushroom = new Berry(m_sprite_manager);
        mushroom->Set_Pos(m_pos_x - ((m_item_image->m_w - m_rect.m_w) / 2), m_pos_y - ((m_item_image->m_h - m_rect.m_h) / 2), true);
        mushroom->Set_Type(box_type);
        box_item = mushroom;
    }
    else if (box_type == TYPE_LEMON) {
        pAudio->Play_Sound("sprout_1.ogg");
        Lemon* lemon = new Lemon(m_sprite_manager);
        lemon->Set_Pos(m_pos_x - ((m_item_image->m_w - m_rect.m_w) / 2), m_pos_y, true);
        lemon->Set_On_Top(this);
        lemon->Set_Spawned(true);
        // add to global objects
        m_sprite_manager->Add(lemon);
    }
    else if (m_jewel) {
        m_jewel->Spawn(*this, player);
    }
    else {
        cerr << "Error : Unknown bonusbox item type " << box_type << endl;
        return;
    }

    // set back random state
    if (random) {
        box_type = TYPE_POWERUP;
    }

    if (box_item) {
        // set posz behind box
        box_item->m_pos_z = m_pos_z - m_pos_z_delta;
        // set spawned
        box_item->Set_Spawned(true);

        // add to item list
        m_active_items.push_back(box_item);
        Update_Valid_Update();
    }
}

void BonusBox::Update(void)
{
    if (!Can_Update_In_Range()) {
        return;
    }

    // update active items
    for (auto itr = m_active_items.begin(); itr != m_active_items.end();) {
        PowerUp* powerup = *itr;

        if (!powerup->m_active) {
            ++itr;
            continue;
        }

        float diff = powerup->m_pos_y - (m_pos_y - powerup->m_col_rect.m_h - powerup->m_col_pos.m_y);

        // position over the box reached
        if (diff < 0.0f) {
            // clear animation counter
            powerup->m_counter = 0.0f;

            // set powerup default posz
            powerup->m_pos_z = 0.05f;

            // set the item on top
            powerup->Set_On_Top(this, false);
            // add the item to the level objects
            m_sprite_manager->Add(powerup);

            // remove from array
            itr = m_active_items.erase(itr);
            Update_Valid_Update();
        }
        // move upwards
        else {
            powerup->m_counter += pFramerate->m_speed_factor;
            powerup->Move(0.0f, -1.0f - (diff * 0.1f));

            ++itr;
        }
    }

    BaseBox::Update();
}

void BonusBox::Draw(SurfaceRequest* request /* = NULL */)
{
    if (!m_valid_draw) {
        return;
    }

    for (auto* item : m_active_items) {
        if (item->m_active) {
            item->Draw();
        }
    }

    BaseBox::Draw(request);
}

bool BonusBox::Is_Update_Valid()
{
    // if item is in animation
    if (!m_active_items.empty()) {
        return true;
    }

    return BaseBox::Is_Update_Valid();
}

void BonusBox::Editor_Activate(void)
{
    // BaseBox Settings first
    BaseBox::Editor_Activate();

    // get window manager
    CEGUI::WindowManager& wmgr = CEGUI::WindowManager::getSingleton();

    // Animation
    CEGUI::Combobox* combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_bonusbox_animation"));

    for (size_t index = 0; index < std::size(bonus_box_animations); ++index)
        combobox->addItem(new CEGUI::ListboxTextItem(UTF8_(bonus_box_animations[index]), index));

    if (!m_anim_type.empty())
        combobox->setText(UTF8_(m_anim_type.c_str()));

    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&BonusBox::Editor_Animation_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Animation"), UTF8_("Use the Power animation if the box has a good or needed item for this level"), combobox);

    // Item
    combobox = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_bonusbox_item"));

    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Empty")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Random")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Berry")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Fire berry")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Ice berry")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Ghost berry")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("1-UP berry")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Lemon")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Jewel")));
    combobox->addItem(new CEGUI::ListboxTextItem(UTF8_("Poisonous berry")));

    if (box_type == TYPE_BERRY_GROWTH) {
        combobox->setText(UTF8_("Berry"));
    }
    else if (box_type == TYPE_FIREPLANT) {
        combobox->setText(UTF8_("Fire berry"));
    }
    else if (box_type == TYPE_BERRY_ICE) {
        combobox->setText(UTF8_("Ice berry"));
    }
    else if (box_type == TYPE_BERRY_GHOST) {
        combobox->setText(UTF8_("Ghost berry"));
    }
    else if (box_type == TYPE_BERRY_LIFE) {
        combobox->setText(UTF8_("1-UP berry"));
    }
    else if (box_type == TYPE_LEMON) {
        combobox->setText(UTF8_("Lemon"));
    }
    else if (box_type == TYPE_JEWEL) {
        combobox->setText(UTF8_("Jewel"));
    }
    else if (box_type == TYPE_BERRY_POISON) {
        combobox->setText(UTF8_("Poisonous berry"));
    }
    else if (box_type == TYPE_POWERUP) {
        combobox->setText(UTF8_("Random"));
    }
    else {
        combobox->setText(UTF8_("Empty"));
    }

    combobox->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&BonusBox::Editor_Item_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Item"), UTF8_("The item that gets spawned"), combobox);

    // Force best item
    mp_force_best_item_box = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_bonusbox_force_best_item"));

    mp_force_best_item_box->addItem(new CEGUI::ListboxTextItem(UTF8_("Enabled")));
    mp_force_best_item_box->addItem(new CEGUI::ListboxTextItem(UTF8_("Disabled")));

    if (m_force_best_item) {
        mp_force_best_item_box->setText(UTF8_("Enabled"));
    }
    else {
        mp_force_best_item_box->setText(UTF8_("Disabled"));
    }

    mp_force_best_item_box->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&BonusBox::Editor_Force_best_item_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Force item"), UTF8_("Force best available item when activated"), mp_force_best_item_box);

    // gold color
    mp_jewel_color_box = static_cast<CEGUI::Combobox*>(wmgr.createWindow("TSCLook256/Combobox", "editor_bonusbox_jewel_color"));

    mp_jewel_color_box->addItem(new CEGUI::ListboxTextItem(UTF8_("blue"), COL_BLUE));
    mp_jewel_color_box->addItem(new CEGUI::ListboxTextItem(UTF8_("red"), COL_RED));

    mp_jewel_color_box->subscribeEvent(CEGUI::Combobox::EventListSelectionAccepted, CEGUI::Event::Subscriber(&BonusBox::Editor_Jewel_Color_Select, this));
    pLevel_Editor->Add_Config_Widget(UTF8_("Jewel color"), UTF8_("Jewel color if the item is a jewel"), mp_jewel_color_box);

    // init
    Editor_Init();
}

void BonusBox::Editor_Deactivate(void)
{
    BaseBox::Editor_Deactivate();

    // Clear pointers for sane debugging
    mp_force_best_item_box = NULL;
    mp_jewel_color_box      = NULL;
}

void BonusBox::Editor_State_Update(void)
{
    // Force best item
    if (box_type == TYPE_UNDEFINED || box_type == TYPE_POWERUP || box_type == TYPE_BERRY_GROWTH || box_type == TYPE_BERRY_LIFE || box_type == TYPE_BERRY_POISON ||
            box_type == TYPE_BERRY_GHOST || box_type == TYPE_LEMON || box_type == TYPE_JEWEL) {
        mp_force_best_item_box->setEnabled(false);
    }
    else {
        mp_force_best_item_box->setEnabled(true);
    }

    // Only jewel contents have a color to edit.
    mp_jewel_color_box->setEnabled(m_jewel.has_value());
    if (m_jewel)
        mp_jewel_color_box->setText(UTF8_(Get_Color_Name(m_jewel->color).c_str()));
    else
        mp_jewel_color_box->setText("");

}

bool BonusBox::Editor_Animation_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    if (!item)
        return false;

    Set_Animation_Type(bonus_box_animations[item->getID()]);

    return true;
}

bool BonusBox::Editor_Item_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    if (item->getText().compare(UTF8_("Berry")) == 0) {
        Set_Bonus_Type(TYPE_BERRY_GROWTH);
    }
    else if (item->getText().compare(UTF8_("Fire berry")) == 0) {
        Set_Bonus_Type(TYPE_FIREPLANT);
    }
    else if (item->getText().compare(UTF8_("Ice berry")) == 0) {
        Set_Bonus_Type(TYPE_BERRY_ICE);
    }
    else if (item->getText().compare(UTF8_("Ghost berry")) == 0) {
        Set_Bonus_Type(TYPE_BERRY_GHOST);
    }
    else if (item->getText().compare(UTF8_("1-UP berry")) == 0) {
        Set_Bonus_Type(TYPE_BERRY_LIFE);
    }
    else if (item->getText().compare(UTF8_("Lemon")) == 0) {
        Set_Bonus_Type(TYPE_LEMON);
    }
    else if (item->getText().compare(UTF8_("Jewel")) == 0) {
        Set_Bonus_Type(TYPE_JEWEL);
    }
    else if (item->getText().compare(UTF8_("Poisonous berry")) == 0) {
        Set_Bonus_Type(TYPE_BERRY_POISON);
    }
    else if (item->getText().compare(UTF8_("Random")) == 0) {
        Set_Bonus_Type(TYPE_POWERUP);
    }
    else {
        Set_Bonus_Type(TYPE_UNDEFINED);
    }

    Editor_State_Update();

    return true;
}

bool BonusBox::Editor_Force_best_item_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    if (item->getText().compare(UTF8_("Enabled")) == 0) {
        Set_Force_Best_Item(true);
    }
    else {
        Set_Force_Best_Item(false);
    }

    return true;
}

bool BonusBox::Editor_Jewel_Color_Select(const CEGUI::EventArgs& event)
{
    const CEGUI::WindowEventArgs& windowEventArgs = static_cast<const CEGUI::WindowEventArgs&>(event);
    CEGUI::ListboxItem* item = static_cast<CEGUI::Combobox*>(windowEventArgs.window)->getSelectedItem();

    Set_Jewel_Color(static_cast<DefaultColor>(item->getID()));

    return true;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC

namespace TSC {
namespace {

const bool registered_bonus = Register_Level_Object<BonusBox>("box", "bonus");

} // namespace
} // namespace TSC
