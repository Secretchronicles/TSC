#ifndef TSC_NPC_HPP
#define TSC_NPC_HPP

#include "sprite.hpp"

namespace TSC {

class cNPC : public cSprite {
public:
    cNPC(XmlAttributes& attributes, cSprite_Manager* manager);
    virtual void Speak();
    bool Has_Text() const { return !m_text.empty(); }
    void Editor_Activate() override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    cNPC* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return {}; }

private:
    std::string m_text;
};

} // namespace TSC

#endif
