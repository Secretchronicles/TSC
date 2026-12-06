#ifndef TSC_COMPACTOR_HPP
#define TSC_COMPACTOR_HPP

#include "sprite.hpp"

namespace TSC {

class cCompactor : public cSprite {
public:
    cCompactor(XmlAttributes& attributes, cSprite_Manager* manager);
    void Update() override;
    void Draw(cSurface_Request* request = nullptr) override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    cCompactor* Create_Copy() const override;

private:
    float m_stroke;
    bool m_extending = true;
};

} // namespace TSC

#endif
