#ifndef TSC_WATER_HPP
#define TSC_WATER_HPP

#include "sprite.hpp"

namespace TSC {

class Water : public Sprite {
public:
    SpriteType Get_Save_Type() const override { return TYPE_WATER; }

    Water(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void Editor_Activate() override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

    float Current_X() const { return m_current_x; }
    float Current_Y() const { return m_current_y; }

protected:
    bool Saves_Position_And_Active_State() const override { return true; }
    Water* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return {}; }

private:
    void Set_Size(float width, float height);

    float m_width;
    float m_height;
    float m_current_x;
    float m_current_y;
};

} // namespace TSC

#endif
