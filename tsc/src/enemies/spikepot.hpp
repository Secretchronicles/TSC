#ifndef TSC_SPIKEPOT_HPP
#define TSC_SPIKEPOT_HPP

#include "enemy.hpp"

namespace TSC {

class Spikepot final : public Enemy {
public:
    Spikepot(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void DownGrade(bool force = false) override;

protected:
    Spikepot* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return "spikepot"; }
    void Handle_Collision_Player(ObjectCollision* collision) override;

private:
    enum class Phase { Resting, Warning, Raised };

    Phase m_phase = Phase::Resting;
    float m_wait = 0.0f;
};

} // namespace TSC

#endif
