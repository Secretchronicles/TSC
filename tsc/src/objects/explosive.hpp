#ifndef TSC_EXPLOSIVE_HPP
#define TSC_EXPLOSIVE_HPP

#include "sprite.hpp"

namespace TSC {

class Explosive final : public Sprite {
public:
    SpriteType Get_Save_Type() const override { return TYPE_EXPLOSIVE; }

    Explosive(XmlAttributes& attributes, SpriteManager* manager);
    Explosive* Create_Copy() const override;
    void Update() override;
    void Ignite();
    void Load_From_Savegame(SaveLevelObject* saved) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* node) const override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

    static void Apply_Blast(Sprite& source, float radius, bool fatal_to_player = false);

private:
    void Consume();
    bool m_contact_trigger;
    bool m_ignited = false;
    bool m_spent = false;
};

} // namespace TSC

#endif
