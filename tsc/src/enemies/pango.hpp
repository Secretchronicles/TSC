#ifndef TSC_PANGO_HPP
#define TSC_PANGO_HPP

#include "enemy.hpp"

namespace TSC {

class Pango final : public Enemy {
public:
    SpriteType Get_Save_Type() const override { return TYPE_PANGO; }

    Pango(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void DownGrade(bool force = false) override;
    void Handle_Ball_Hit(const Ball& ball, const ObjectCollision* collision) override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;
    void Load_From_Savegame(SaveLevelObject* save_object) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;

protected:
    Pango* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return "pango"; }
    CollisionValidType Validate_Collision(Sprite* target) override;
    void Handle_Collision_Massive(ObjectCollision* collision) override;
    void Handle_Collision_Player(ObjectCollision* collision) override;

private:
    enum class Phase { Patrol, Windup, Roll, Recover };
    void Enter_Phase(Phase phase);
    bool Sees_Player() const;
    bool Is_Curled() const;

    Phase m_phase = Phase::Patrol;
    float m_phase_ticks = 0.0f;
};

} // namespace TSC

#endif
