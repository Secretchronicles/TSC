#ifndef TSC_GRAVITY_TRIGGER_HPP
#define TSC_GRAVITY_TRIGGER_HPP

#include "sprite.hpp"

#include <utility>
#include <vector>

namespace TSC {

class LevelPlayer;

class GravityTrigger final : public Sprite {
public:
    SpriteType Get_Save_Type() const override { return TYPE_GRAVITY_TRIGGER; }

    GravityTrigger(XmlAttributes& attributes, SpriteManager* manager);
    void Update() override;
    void Draw(SurfaceRequest* request = nullptr) override;
    void Editor_Activate() override;
    xmlpp::Element* Save_To_XML_Node(xmlpp::Element* parent) override;
    void Load_From_Savegame(SaveLevelObject* saved) override;
    bool Save_To_Savegame_XML_Node(xmlpp::Element* node) const override;

protected:
    GravityTrigger* Create_Copy() const override;
    std::string Get_XML_Type_Name() override { return {}; }

private:
    ObjectDirection m_direction;
    int m_target_uid;
    bool m_each_player;
    bool m_player_inside = false;
    std::vector<std::pair<int, const LevelPlayer*>> m_touching_players;
    std::vector<int> m_saved_touching_players;
    void Update_Touching_Players();
};

} // namespace TSC

#endif
