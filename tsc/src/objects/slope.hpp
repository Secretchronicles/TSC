#ifndef TSC_SLOPE_HPP
#define TSC_SLOPE_HPP

#include "sprite.hpp"

#include <optional>

namespace TSC {

class Slope final : public Sprite {
public:
    SpriteType Get_Save_Type() const override { return TYPE_SLOPE; }

    Slope(XmlAttributes& attributes, SpriteManager* manager);
    std::optional<float> Height_At(float x) const;
    std::optional<float> Support_Height(float left, float right) const;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    bool Saves_Position_And_Active_State() const override { return true; }
    Slope* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return {}; }

private:
    bool m_ascending_right;
};

} // namespace TSC

#endif
