#ifndef TSC_WIND_CHARM_HPP
#define TSC_WIND_CHARM_HPP

#include "powerup.hpp"

namespace TSC {

class WindCharm : public PowerUp {
public:
    SpriteType Get_Save_Type() const override { return TYPE_WIND_CHARM; }

    WindCharm(XmlAttributes& attributes, SpriteManager* manager);
    void Apply_To_Player(LevelPlayer& player) override;

protected:
    WindCharm* Create_Copy() const override;
    std::string Get_XML_Type_Name() override;
};

} // namespace TSC

#endif
