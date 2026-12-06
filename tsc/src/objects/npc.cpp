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

cNPC::cNPC(XmlAttributes& attributes, cSprite_Manager* manager)
    : cSprite(manager, "npc"), m_text(attributes.fetch<std::string>("text", ""))
{
    m_type = TYPE_NPC;
    m_sprite_array = ARRAY_PASSIVE;
    m_pos_z = m_pos_z_passive_start;
    m_name = _("Librarian");
    Set_Image(pVideo->Get_Surface("npc/librarian.png"), true);
    Set_Pos(attributes.fetch<float>("posx", 0), attributes.fetch<float>("posy", 0), true);
}

cNPC* cNPC::Create_Copy() const
{
    XmlAttributes attributes;
    attributes["posx"] = float_to_string(m_start_pos_x);
    attributes["posy"] = float_to_string(m_start_pos_y);
    attributes["text"] = m_text;
    return new cNPC(attributes, m_sprite_manager);
}

xmlpp::Element* cNPC::Save_To_XML_Node(xmlpp::Element* parent)
{
    auto* node = cSprite::Save_To_XML_Node(parent);
    Add_Property(node, "text", m_text);
    return node;
}

void cNPC::Speak()
{
    if (Has_Text())
        cText_Box::Show_Dialog(*this, m_text, I18N_Get_Locale(), 0.0);
}

void cNPC::Editor_Activate()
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
