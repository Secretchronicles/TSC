

/***************************************************************************
 * doom_larry.hpp - The walking bomb with super explosive power.
 *
 * Copyright © 2012-2020 The TSC Contributors
 ***************************************************************************/
/*
   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#ifndef TSC_DOOM_LARRY_HPP
#define TSC_DOOM_LARRY_HPP

#include "larry.hpp"

namespace TSC {
    class DoomLarry : public Larry {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_DOOM_LARRY; }

        DoomLarry(SpriteManager* p_sprite_manager);
        DoomLarry(XmlAttributes& attributes, SpriteManager* p_sprite_manager);
        ~DoomLarry();
        DoomLarry* Create_Copy() const override;

    protected:
        virtual std::string Get_XML_Type_Name();
        virtual void Kill_Objects_in_Explosion_Range();
    private:
        void Init();
    };

    class MegaLarry final : public DoomLarry {
    public:
        SpriteType Get_Save_Type() const override { return TYPE_MEGA_LARRY; }

        MegaLarry(SpriteManager* manager);
        MegaLarry(XmlAttributes& attributes, SpriteManager* manager);
        MegaLarry* Create_Copy() const override;
        void Update() override;
        void DownGrade(bool force = false) override;
        void Load_From_Savegame(SaveLevelObject* save) override;
        bool Save_To_Savegame_XML_Node(xmlpp::Element* element) const override;

    protected:
        std::string Get_XML_Type_Name() override;
        void On_Fuse_Expired() override;
        void Kill_Objects_in_Explosion_Range() override;

    private:
        void Init();
        void Update_Health_Meter() const;
        static constexpr int max_hits = 3;
        int m_hits = max_hits;
        float m_hit_cooldown = 0.0f;
    };

}
#endif

