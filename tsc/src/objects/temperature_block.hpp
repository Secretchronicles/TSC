#ifndef TSC_TEMPERATURE_BLOCK_HPP
#define TSC_TEMPERATURE_BLOCK_HPP

#include "sprite.hpp"

namespace TSC {

class TemperatureBlock : public Sprite {
public:
    SpriteType Get_Save_Type() const override { return TYPE_TEMPERATURE_BLOCK; }

    TemperatureBlock(XmlAttributes& attributes, SpriteManager* manager);
    bool React_To_Projectile(bool fire);
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* node) const override;
    void Load_From_Savegame(SaveLevelObject* saved) override;

protected:
    TemperatureBlock* Create_Copy() const override;
    void Handle_Collision_Player(ObjectCollision* collision) override;

private:
    void Change_State();

    bool m_hot;
    bool m_changed = false;
};

} // namespace TSC

#endif
