#ifndef TSC_SPIKEPOT_HPP
#define TSC_SPIKEPOT_HPP

#include "enemy.hpp"

namespace TSC {

class Spikepot final : public Enemy {
public:
    SpriteType Get_Save_Type() const override { return TYPE_SPIKEPOT; }

    Spikepot(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void DownGrade(bool force = false) override;
    void Load_From_Savegame(SaveLevelObject* save_object) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;

protected:
    Spikepot* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return "spikepot"; }
    void Handle_Collision_Player(ObjectCollision* collision) override;

private:
    enum class Phase { Resting, Warning, Raised };
    void Set_Phase(Phase phase, float wait);

    Phase m_phase = Phase::Resting;
    float m_wait = 0.0f;
};

} // namespace TSC

#endif
