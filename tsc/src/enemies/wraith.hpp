#ifndef TSC_WRAITH_HPP
#define TSC_WRAITH_HPP

#include "enemy.hpp"

namespace TSC {

class LevelPlayer;

class Wraith : public Enemy {
public:
    SpriteType Get_Save_Type() const override { return TYPE_WRAITH; }

    Wraith(XmlAttributes& attributes, SpriteManager* manager);
    bool Can_Interact(const LevelPlayer& player) const;
    void Update() override;
    void Draw(SurfaceRequest* request = nullptr) override;
    void DownGrade(bool force = false) override;
    CollisionValidType Validate_Collision(Sprite* target) override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;
    void Load_From_Savegame(SaveLevelObject* save) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;

protected:
    Wraith* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return "wraith"; }
    void Handle_Collision_Player(ObjectCollision* collision) override;

private:
    void Update_Flight_Color();
    bool m_ghost_only;
    float m_phase = 0.0f;
};

} // namespace TSC

#endif
