#ifndef TSC_SHOOTERPLANT_HPP
#define TSC_SHOOTERPLANT_HPP

#include "enemy.hpp"

namespace TSC {

class Shooterplant final : public Enemy {
public:
    SpriteType Get_Save_Type() const override { return TYPE_SHOOTERPLANT; }

    Shooterplant(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void DownGrade(bool force = false) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;
    void Load_From_Savegame(SaveLevelObject* save_object) override;

protected:
    Shooterplant* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return "shooterplant"; }
    void Handle_Collision_Player(ObjectCollision* collision) override;

private:
    void Shoot();

    bool m_aiming = false;
    float m_wait = 0.0f;
};

} // namespace TSC

#endif
