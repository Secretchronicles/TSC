#ifndef TSC_LIGHT_SOURCE_HPP
#define TSC_LIGHT_SOURCE_HPP

#include "sprite.hpp"

namespace TSC {

struct LevelLight;

class LightSource final : public Sprite {
public:
    SpriteType Get_Save_Type() const override { return TYPE_LIGHT_SOURCE; }

    LightSource(XmlAttributes& attributes, SpriteManager* manager);
    LightSource* Create_Copy() const override;
    LevelLight Get_Light() const;
    void Draw(SurfaceRequest* request = nullptr) override;
    void Editor_Activate() override;
    void Load_From_Savegame(SaveLevelObject* saved) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* node) const override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

private:
    std::string Get_XML_Type_Name() override { return {}; }

    float m_radius;
    float m_strength;
    bool m_starts_on;
    int m_target_uid;
};

} // namespace TSC

#endif
