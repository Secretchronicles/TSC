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
    for (SoundList::const_iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        Sound* obj = (*itr);

        if (obj->m_filename.compare(path) == 0) {
            // return first found
            return obj;
        }
    }

    // not found
    return NULL;
}

void SoundManager::Add(Sound* sound)
{
    m_load_count++;
    ObjectManager<Sound>::Add(sound);
}

void SoundManager::Delete_Sounds(void)
{
    for (SoundList::iterator itr = objects.begin(); itr != objects.end(); ++itr) {
        Sound* obj = (*itr);

        delete obj;
        obj = NULL;
    }
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

SoundManager* pSound_Manager = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
