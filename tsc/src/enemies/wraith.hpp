#ifndef TSC_WRAITH_HPP
#define TSC_WRAITH_HPP

#include "enemy.hpp"

namespace TSC {

class cLevel_Player;

class cWraith : public cEnemy {
public:
    cWraith(XmlAttributes& attributes, cSprite_Manager* manager);
    bool Can_Interact(const cLevel_Player& player) const;
    void Update() override;
    void Draw(cSurface_Request* request = nullptr) override;
    void DownGrade(bool force = false) override;
    Col_Valid_Type Validate_Collision(cSprite* target) override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    cWraith* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return "wraith"; }
    void Handle_Collision_Player(cObjectCollision* collision) override;

private:
    bool m_ghost_only;
    float m_phase = 0.0f;
};

} // namespace TSC

#endif
