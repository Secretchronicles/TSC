#ifndef TSC_FAN_HPP
#define TSC_FAN_HPP

#include "sprite.hpp"

namespace TSC {

class cFan : public cSprite {
public:
    cFan(XmlAttributes& attributes, cSprite_Manager* manager);
    void Update() override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    cFan* Create_Copy() const override;

private:
    ObjectDirection m_direction = DIR_RIGHT;
};

} // namespace TSC

#endif
