#ifndef TSC_FURBOT_HPP
#define TSC_FURBOT_HPP

#include "enemy.hpp"

namespace TSC {

class cFurbot : public cEnemy {
public:
    cFurbot(XmlAttributes& attributes, cSprite_Manager* manager);
    void Update() override;
    void DownGrade(bool force = false) override;
    void Handle_Ball_Hit(const cBall& ball, const cObjectCollision* collision) override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* node) const override;
    void Load_From_Savegame(cSave_Level_Object* saved) override;

protected:
    cFurbot* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return "furbot"; }
    Col_Valid_Type Validate_Collision(cSprite* target) override;
    void Handle_Collision_Massive(cObjectCollision* collision) override;
    void Handle_Collision_Player(cObjectCollision* collision) override;

private:
    int m_hits_left = 3;
    float m_hit_recovery = 0.0f;
};

} // namespace TSC

#endif
