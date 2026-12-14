#ifndef TSC_BAT_HPP
#define TSC_BAT_HPP

#include "enemy.hpp"

namespace TSC {

class Bat : public Enemy {
public:
    SpriteType Get_Save_Type() const override { return TYPE_BAT; }

    Bat(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void Collide_Move() override;
    void Set_Flashlight_Exposure(bool illuminated);
    void DownGrade(bool force = false) override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;
    void Load_From_Savegame(SaveLevelObject* save_object) override;

protected:
    Bat* Create_Copy() const override;
    std::string Get_XML_Type_Name() override;
    void Handle_Collision_Player(ObjectCollision* collision) override;

private:
    enum class Flight { Hanging, Swooping, Patrolling };

    Flight m_flight = Flight::Hanging;
    float m_wake_range = 200.0f;
    float m_swoop_left = 0.0f;
    float m_light_stun = 0.0f;
    bool m_in_flashlight = false;
};

} // namespace TSC

#endif
