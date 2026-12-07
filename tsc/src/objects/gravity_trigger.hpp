#ifndef TSC_GRAVITY_TRIGGER_HPP
#define TSC_GRAVITY_TRIGGER_HPP

#include "sprite.hpp"

namespace TSC {

class GravityTrigger final : public Sprite {
public:
    GravityTrigger(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void Draw(SurfaceRequest* request = nullptr) override;
    void Editor_Activate() override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    GravityTrigger* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return {}; }

private:
    ObjectDirection m_direction;
    int m_target_uid;
    bool m_player_inside = false;
};

} // namespace TSC

#endif
