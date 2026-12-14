#ifndef TSC_FLYING_BOOK_HPP
#define TSC_FLYING_BOOK_HPP

#include "enemy.hpp"

namespace TSC {

class FlyingBook final : public Enemy {
public:
    SpriteType Get_Save_Type() const override { return TYPE_FLYING_BOOK; }

    FlyingBook(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void Load_From_Savegame(SaveLevelObject* save_object) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;
    void Collide_Move() override;
    void DownGrade(bool force = false) override;
    void Handle_out_of_Level(ObjectDirection direction) override;

protected:
    FlyingBook* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return "flying_book"; }
    void Handle_Collision_Player(ObjectCollision* collision) override;
    void Handle_Collision_Massive(ObjectCollision* collision) override;

private:
    enum class Phase { Hovering, Warning, Diving, Returning };

    void Return_To_Perch();
    void Hover();

    Phase m_phase = Phase::Hovering;
    GLPoint m_perch;
    float m_wait = 0.0f;
};

} // namespace TSC

#endif
