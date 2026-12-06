#ifndef TSC_BAT_HPP
#define TSC_BAT_HPP

#include "enemy.hpp"

namespace TSC {

class cBat : public cEnemy {
public:
    cBat(XmlAttributes& attributes, cSprite_Manager* manager);
    void Update() override;
    void DownGrade(bool force = false) override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    cBat* Create_Copy() const override;
    std::string Get_XML_Type_Name() override;
    void Handle_Collision_Player(cObjectCollision* collision) override;

private:
    enum class Flight { Hanging, Swooping, Patrolling };

    Flight m_flight = Flight::Hanging;
    float m_wake_range = 200.0f;
    float m_swoop_left = 0.0f;
};

} // namespace TSC

#endif
