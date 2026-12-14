#ifndef TSC_SNAPPY_HPP
#define TSC_SNAPPY_HPP

#include "enemy.hpp"

namespace TSC {

class Snappy : public Enemy {
public:
    SpriteType Get_Save_Type() const override { return TYPE_SNAPPY; }

    Snappy(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void Draw(SurfaceRequest* request = nullptr) override;
    void DownGrade(bool force = false) override;
    bool In_Water() const { return m_in_water; }
    mrb_value Create_MRuby_Object(mrb_state* state) override;
    CollisionValidType Validate_Collision(Sprite* target) override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    Snappy* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return "snappy"; }
    void Handle_Collision_Massive(ObjectCollision* collision) override;
    void Handle_Collision_Player(ObjectCollision* collision) override;

private:
    bool m_in_water = false;
    float m_swim_phase = 0.0f;
};

} // namespace TSC

#endif
