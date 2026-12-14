#ifndef TSC_NPC_HPP
#define TSC_NPC_HPP

#include "sprite.hpp"

namespace TSC {

class NPC : public Sprite {
public:
    SpriteType Get_Save_Type() const override { return TYPE_NPC; }

    NPC(XmlAttributes& attributes, SpriteManager* manager);
    virtual void Speak();
    bool Has_Text() const { return !m_text.empty(); }
    void Editor_Activate() override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    bool Saves_Position_And_Active_State() const override { return true; }
    NPC* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return {}; }

private:
    bool m_is_dr_m;
    std::string m_text;
};

} // namespace TSC

#endif
