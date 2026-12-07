#include "../level/object_factory.hpp"
#include "npc.hpp"

#include "text_box.hpp"
#include "../core/game_core.hpp"
#include "../core/i18n.hpp"
#include "../core/sprite_manager.hpp"
#include "../core/xml_attributes.hpp"
#include "../level/level_settings.hpp"
#include "../level/level_editor.hpp"

#include <CEGUI/widgets/MultiLineEditbox.h>

namespace TSC {

NPC::NPC(XmlAttributes& attributes, SpriteManager* manager)
    : Sprite(manager, "npc"),
      m_is_dr_m(attributes.fetch<std::string>("character", "") == "dr_m"),
      m_text(attributes.fetch<std::string>("text", ""))
{
    m_type = TYPE_NPC;
    m_sprite_array = ARRAY_PASSIVE;
    m_pos_z = m_pos_z_passive_start;
    m_name = m_is_dr_m ? _("Dr. M.") : _("Librarian");
    Set_Image(pVideo->Get_Surface(m_is_dr_m ? "npc/dr_m.png" : "npc/librarian.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

NPC* NPC::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["text"] = m_text;
    if (m_is_dr_m)
        attributes["character"] = "dr_m";
    return new NPC(attributes, m_sprite_manager);
}

xmlpp::Element* NPC::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = Sprite::Save_To_XML_Node(parent);
    Add_Property(node, "text", m_text);
    if (m_is_dr_m)
        Add_Property(node, "character", Glib::ustring("dr_m"));
    return node;
}

void NPC::Speak()
{
    if (Has_Text())
        TextBox::Show_Dialog(*this, m_text, I18N_Get_Locale(), 0.0);
}

void NPC::Editor_Activate()
{
    auto& manager = CEGUI::WindowManager::getSingleton();
    auto* text = static_cast<CEGUI::MultiLineEditbox*>(manager.createWindow("TSCLook256/MultiLineEditbox", "npc_text"));
    text->setText(reinterpret_cast<const CEGUI::utf8*>(m_text.c_str()));
    text->subscribeEvent(CEGUI::MultiLineEditbox::EventTextChanged,
        [this, text](const CEGUI::EventArgs&) {
            m_text = text->getText().c_str();
            return true;
        });
    pLevel_Editor->Add_Config_Widget(UTF8_("Dialogue"), UTF8_("Text to say when Alex uses the action button nearby."), text, 200.0f);
    Editor_Init();
}

} // namespace TSC

namespace TSC {
namespace {

const bool registered_npc = Register_Level_Object<NPC>("npc");

} // namespace
} // namespace TSC
