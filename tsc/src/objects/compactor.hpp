#ifndef TSC_COMPACTOR_HPP
#define TSC_COMPACTOR_HPP

#include "sprite.hpp"

namespace TSC {

class Compactor : public Sprite {
public:
    SpriteType Get_Save_Type() const override { return TYPE_ACTIVE_SPRITE; }

    Compactor(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void Draw(SurfaceRequest* request = nullptr) override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;
    void Load_From_Savegame(SaveLevelObject* save) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;

protected:
    Compactor* Create_Copy() const override;

private:
    float m_stroke;
    bool m_extending = true;
};

} // namespace TSC

#endif
