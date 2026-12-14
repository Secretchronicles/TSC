#ifndef TSC_FAN_HPP
#define TSC_FAN_HPP

#include "sprite.hpp"

namespace TSC {

class Fan : public Sprite {
public:
    SpriteType Get_Save_Type() const override { return TYPE_ACTIVE_SPRITE; }

    Fan(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    bool Saves_Position_And_Active_State() const override { return true; }
    Fan* Create_Copy() const override;

private:
    ObjectDirection m_direction = DIR_RIGHT;
};

} // namespace TSC

#endif
