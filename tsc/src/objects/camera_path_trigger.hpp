#ifndef TSC_CAMERA_PATH_TRIGGER_HPP
#define TSC_CAMERA_PATH_TRIGGER_HPP

#include "sprite.hpp"

namespace TSC {

class CameraPathTrigger final : public Sprite {
public:
    CameraPathTrigger(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void Draw(SurfaceRequest* request = nullptr) override;
    void Editor_Activate() override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

protected:
    CameraPathTrigger* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return {}; }

private:
    std::string m_path;
    float m_speed;
    bool m_played = false;
};

} // namespace TSC

#endif
