#ifndef TSC_SNAPPY_HPP
#define TSC_SNAPPY_HPP

#include "enemy.hpp"

namespace TSC {

class cSnappy : public cEnemy {
public:
    cSnappy(XmlAttributes& attributes, cSprite_Manager* manager);
    void Update() override;
    void Draw(cSurface_Request* request = nullptr) override;
    void DownGrade(bool force = false) override;
    bool In_Water() const { return m_in_water; }
    mrb_value Create_MRuby_Object(mrb_state* state) override;
    Col_Valid_Type Validate_Collision(cSprite* target) override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    cSnappy* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return "snappy"; }
    void Handle_Collision_Massive(cObjectCollision* collision) override;
    void Handle_Collision_Player(cObjectCollision* collision) override;

private:
    bool m_in_water = false;
    float m_swim_phase = 0.0f;
};

} // namespace TSC

#endif
