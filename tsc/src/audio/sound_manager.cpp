/***************************************************************************
 * sound_manager.cpp  -  Sound Handler/Manager
 *
 * Copyright © 2006 - 2011 Florian Richter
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

#include "../core/property_helper.hpp"
#include "../audio/sound_manager.hpp"

namespace TSC {

/* *** *** *** *** *** *** *** *** Sound *** *** *** *** *** *** *** *** *** */

Sound::Sound(void) {}

Sound::~Sound(void)
{
    Free();
}

bool Sound::Load(const fs::path& filename)
{
    Free();

    if (m_buffer.loadFromFile(path_to_utf8(filename))) {
        m_filename = filename;
        return true;
    }

    return false;
}

void Sound::Free(void)
{
    m_filename.clear();
}


/* *** *** *** *** *** *** SoundManager *** *** *** *** *** *** *** *** *** *** *** */

SoundManager::SoundManager(void)
    : ObjectManager<Sound>()
{
    m_load_count = 0;
}

SoundManager::~SoundManager(void)
{
    SoundManager::Delete_All();
}

Sound* SoundManager::Get_Pointer(const fs::path& path)
{
    const auto sound = m_sounds_by_path.lower_bound(path);
    return sound != m_sounds_by_path.end() && sound->first == path ? sound->second : nullptr;
}

void SoundManager::Add(Sound* sound)
{
    const auto entry = m_sounds_by_path.emplace(sound->m_filename, sound);
    try {
        ObjectManager<Sound>::Add(sound);
    }
    catch (...) {
        m_sounds_by_path.erase(entry);
        throw;
    }
    ++m_load_count;
}

bool SoundManager::Delete(size_t index, bool delete_data)
{
    if (index >= objects.size())
        return false;

    auto* sound = objects[index];
    if (sound) {
        const auto [first, last] = m_sounds_by_path.equal_range(sound->m_filename);
        const auto entry = std::find_if(first, last, [sound](const auto& candidate) {
            return candidate.second == sound;
        });
        if (entry != last)
            m_sounds_by_path.erase(entry);
    }
    objects.erase(objects.begin() + index);
    if (delete_data)
        delete sound;
    return true;
}

bool SoundManager::Delete(Sound* sound, bool delete_data)
{
    if (!sound)
        return false;
    const auto entry = std::find(objects.begin(), objects.end(), sound);
    return entry != objects.end() && Delete(static_cast<size_t>(entry - objects.begin()), delete_data);
}

void SoundManager::Delete_All()
{
    m_sounds_by_path.clear();
    ObjectManager<Sound>::Delete_All();
}

void SoundManager::Delete_Sounds(void)
{
    m_sounds_by_path.clear();
    for (auto*& sound : objects) {
        delete sound;
        sound = nullptr;
    }
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

SoundManager* pSound_Manager = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
