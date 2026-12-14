#ifndef TSC_QUICKSAND_HPP
#define TSC_QUICKSAND_HPP

#include "sprite.hpp"

namespace TSC {

class Quicksand : public Sprite {
public:
    SpriteType Get_Save_Type() const override { return TYPE_QUICKSAND; }

    Quicksand(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void Editor_Activate() override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

    float Sink_Speed() const { return m_sink_speed; }
    bool Is_Deadly() const { return m_deadly; }

protected:
    bool Saves_Position_And_Active_State() const override { return true; }
    Quicksand* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return {}; }

private:
    bool Editor_Sink_Speed_Changed(const CEGUI::EventArgs& event);

    float m_sink_speed;
    bool m_deadly;
    float m_ripple_phase = 0.0f;
};

} // namespace TSC

#endif
