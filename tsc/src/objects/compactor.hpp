#ifndef TSC_COMPACTOR_HPP
#define TSC_COMPACTOR_HPP

#include "sprite.hpp"

namespace TSC {

class Compactor : public Sprite {
public:
    Compactor(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void Draw(SurfaceRequest* request = nullptr) override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    Compactor* Create_Copy() const override;

private:
    float m_stroke;
    bool m_extending = true;
};

} // namespace TSC

#endif
