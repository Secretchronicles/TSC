#ifndef TSC_QUICKSAND_HPP
#define TSC_QUICKSAND_HPP

#include "sprite.hpp"

namespace TSC {

class cQuicksand : public cSprite {
public:
    cQuicksand(XmlAttributes& attributes, cSprite_Manager* manager);
    void Update() override;
    void Editor_Activate() override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;

    float Sink_Speed() const { return m_sink_speed; }
    bool Is_Deadly() const { return m_deadly; }

protected:
    cQuicksand* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return {}; }

private:
    bool Editor_Sink_Speed_Changed(const CEGUI::EventArgs& event);

    float m_sink_speed;
    bool m_deadly;
    float m_ripple_phase = 0.0f;
};

} // namespace TSC

#endif
