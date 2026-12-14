#ifndef TSC_FURBOT_HPP
#define TSC_FURBOT_HPP

#include "enemy.hpp"

namespace TSC {

class Furbot : public Enemy {
public:
    SpriteType Get_Save_Type() const override { return TYPE_FURBOT; }

    Furbot(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void DownGrade(bool force = false) override;
    void Handle_Ball_Hit(const Ball& ball, const ObjectCollision* collision) override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* node) const override;
    void Load_From_Savegame(SaveLevelObject* saved) override;

protected:
    Furbot* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return "furbot"; }
    CollisionValidType Validate_Collision(Sprite* target) override;
    void Handle_Collision_Massive(ObjectCollision* collision) override;
    void Handle_Collision_Player(ObjectCollision* collision) override;

private:
    int m_hits_left = 3;
    float m_hit_recovery = 0.0f;
};

} // namespace TSC

#endif
