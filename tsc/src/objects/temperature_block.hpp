#ifndef TSC_TEMPERATURE_BLOCK_HPP
#define TSC_TEMPERATURE_BLOCK_HPP

#include "sprite.hpp"

namespace TSC {

class cTemperature_Block : public cSprite {
public:
    cTemperature_Block(XmlAttributes& attributes, cSprite_Manager* manager);
    bool React_To_Projectile(bool fire);
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* node) const override;
    void Load_From_Savegame(cSave_Level_Object* saved) override;

protected:
    cTemperature_Block* Create_Copy() const override;
    void Handle_Collision_Player(cObjectCollision* collision) override;

private:
    void Change_State();

    bool m_hot;
    bool m_changed = false;
};

} // namespace TSC

#endif
