#ifndef TSC_BOOK_HPP
#define TSC_BOOK_HPP

#include "enemy.hpp"

namespace TSC {

class Book final : public Enemy {
public:
    SpriteType Get_Save_Type() const override { return TYPE_BOOK; }

    Book(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void Load_From_Savegame(SaveLevelObject* save_object) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;
    void DownGrade(bool force = false) override;

protected:
    Book* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return "book"; }
    void Handle_Collision_Player(ObjectCollision* collision) override;

private:
    enum class Phase { Resting, Opening, Lunging };

    Phase m_phase = Phase::Resting;
    float m_wait = 0.0f;
};

} // namespace TSC

#endif
