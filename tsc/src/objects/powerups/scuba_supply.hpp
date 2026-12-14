#ifndef TSC_SCUBA_SUPPLY_HPP
#define TSC_SCUBA_SUPPLY_HPP

#include "powerup.hpp"

namespace TSC {

class ScubaSupply : public PowerUp {
public:
    SpriteType Get_Save_Type() const override { return m_bottle ? TYPE_AIR_BOTTLE : TYPE_SCUBA_GEAR; }

    ScubaSupply(XmlAttributes& attributes, SpriteManager* manager);
    void Apply_To_Player(LevelPlayer& player) override;

protected:
    ScubaSupply* Create_Copy() const override;
    std::string Get_XML_Type_Name() override;

private:
    bool m_bottle;
};

} // namespace TSC

#endif
