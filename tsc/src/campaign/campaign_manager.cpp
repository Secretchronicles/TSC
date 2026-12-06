/***************************************************************************
 * campaign_manager.cpp  -  class for handling campaigns
 *
 * Copyright © 2010 - 2011 Florian Richter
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

#include "campaign_manager.hpp"
#include "campaign_loader.hpp"
#include <memory>
#include "../gui/hud.hpp"
#include "../core/game_core.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/i18n.hpp"
#include "../core/global_basic.hpp"

using namespace std;

namespace TSC {

/* *** *** *** *** *** *** *** cCampaign *** *** *** *** *** *** *** *** *** *** */

cCampaign::cCampaign(void)
{
    m_target_type = CMP_TARGET_WORLD;
    m_last_saved = 0;
    m_user = 0;
}

cCampaign::~cCampaign(void)
{

}

void cCampaign::Save_To_File(const fs::path& filename)
{
    xmlpp::Document doc;
    xmlpp::Element* p_root = doc.create_root_node("campaign");
    xmlpp::Element* p_node = NULL;

    // <information>
#ifdef USE_LIBXMLPP3
    p_node = p_root->add_child_element("information");
#else
    p_node = p_root->add_child("information");
#endif
    Add_Property(p_node, "name", m_name);
    Add_Property(p_node, "description", m_description);
    const time_t saved_at = time(nullptr);
    Add_Property(p_node, "save_time", static_cast<uint64_t>(saved_at));
    // </information>

    // <target>
#ifdef USE_LIBXMLPP3
    p_node = p_root->add_child_element("target");
#else
    p_node = p_root->add_child("target");
#endif
    Add_Property(p_node, "name", m_target);

    switch (m_target_type) {
    case CMP_TARGET_LEVEL:
        Add_Property(p_node, "type", std::string("level"));
        break;
    case CMP_TARGET_WORLD:
        Add_Property(p_node, "type", std::string("world"));
        break;
    case CMP_TARGET_SCENE:
        Add_Property(p_node, "type", std::string("scene"));
        break;
    default:
        throw(std::runtime_error("Invalid target type"));
    }
    // </target>

    doc.write_to_file_formatted(Glib::filename_from_utf8(path_to_utf8(filename)));
    m_last_saved = saved_at;
    TSC_DEBUG_LOG("Wrote campaign file '" << path_to_utf8(filename) << "'.\n");
}

/* *** *** *** *** *** *** *** cCampaign_Manager *** *** *** *** *** *** *** *** *** *** */

cCampaign_Manager::cCampaign_Manager(void)
{
    Load();
}

cCampaign_Manager::~cCampaign_Manager(void)
{
    Delete_All();
}

void cCampaign_Manager::Load(void)
{
    // if already loaded
    if (!objects.empty()) {
        Delete_All();
    }

    vector<fs::path> user_files = Get_Directory_Files(pResource_Manager->Get_User_Campaign_Directory(), ".tsccpn", false, false);
    vector<fs::path> game_files = Get_Directory_Files(pResource_Manager->Get_Game_Campaign_Directory(), ".tsccpn", false, false);

    for (vector<fs::path>::iterator itr = user_files.begin(); itr != user_files.end(); ++itr) {
        fs::path user_campaign_filename = (*itr);
        cCampaign* campaign = Load_Campaign(user_campaign_filename);

        // remove base directory
        user_campaign_filename = user_campaign_filename.filename();

        if (campaign) {
            Add(campaign);
            campaign->m_user = 1;

            // remove name from game files
            for (vector<fs::path>::iterator game_itr = game_files.begin(); game_itr != game_files.end(); ++game_itr) {
                fs::path game_campaign_filename = (*game_itr);

                // remove base directory
                game_campaign_filename = game_campaign_filename.filename();

                if (user_campaign_filename.compare(game_campaign_filename) == 0) {
                    campaign->m_user = 2;
                    game_files.erase(game_itr);
                    break;
                }
            }
        }
    }

    for (vector<fs::path>::iterator itr = game_files.begin(); itr != game_files.end(); ++itr) {
        fs::path campaign_filename = (*itr);
        cCampaign* campaign = Load_Campaign(campaign_filename);

        if (campaign) {
            Add(campaign);
        }
    }
}

cCampaign* cCampaign_Manager::Load_Campaign(const fs::path& filename)
{
    if (!File_Exists(filename)) {
        cerr << "Error : Campaign loading failed : " << path_to_utf8(filename) << endl;
        return NULL;
    }

    cCampaignLoader parser;
    parser.parse_file(filename);

    TSC_DEBUG_LOG("Loaded campaign file: " << path_to_utf8(filename) << "\n");
    auto* campaign = parser.Get_Campaign();
    campaign->m_filename = filename;
    return campaign;
}

cCampaign* cCampaign_Manager::Save_User_Campaign(cCampaign draft, cCampaign* original,
    const fs::path& directory)
{
    string_trim(draft.m_name, ' ');
    string_trim(draft.m_target, ' ');
    if (draft.m_name.empty() || draft.m_target.empty())
        throw std::invalid_argument("Campaign name and starting point are required.");
    for (const auto* existing : objects) {
        if (existing != original && existing->m_name == draft.m_name)
            throw std::invalid_argument("A campaign with this name already exists.");
    }

    fs::create_directories(directory);
    if (original && !original->m_filename.empty())
        draft.m_filename = directory / original->m_filename.filename();
    else
        draft.m_filename = directory / fs::unique_path("campaign-%%%%-%%%%-%%%%.tsccpn");
    draft.m_user = original && original->m_user != 1 ? 2 : 1;

    const auto pending = directory / fs::unique_path("%%%%-%%%%-%%%%.tmp");
    try {
        draft.Save_To_File(pending);
        fs::rename(pending, draft.m_filename);
    }
    catch (...) {
        boost::system::error_code ignored;
        fs::remove(pending, ignored);
        throw;
    }

    if (original) {
        *original = std::move(draft);
        return original;
    }

    auto campaign = std::make_unique<cCampaign>(std::move(draft));
    Add(campaign.get());
    return campaign.release();
}

cCampaign* cCampaign_Manager::Get_from_Name(const std::string& name)
{
    for (vector<cCampaign*>::iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        cCampaign* obj = (*itr);

        if (obj->m_name.compare(name) == 0) {
            return obj;
        }
    }

    return NULL;
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

cCampaign_Manager* pCampaign_Manager = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
