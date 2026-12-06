#ifndef TSC_SCUBA_SUPPLY_HPP
#define TSC_SCUBA_SUPPLY_HPP

#include "powerup.hpp"

namespace TSC {

class cScuba_Supply : public cPowerUp {
public:
    cScuba_Supply(XmlAttributes& attributes, cSprite_Manager* manager);
    void Activate() override;

protected:
    cScuba_Supply* Create_Copy() const override;
    std::string Get_XML_Type_Name() override;

private:
    bool m_bottle;
};

} // namespace TSC

#endif
