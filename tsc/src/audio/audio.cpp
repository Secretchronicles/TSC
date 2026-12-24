/***************************************************************************
 * audio.cpp  -  Audio class
 *
 * Copyright © 2003 - 2011 Florian Richter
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

#include "../audio/audio.hpp"
#include "../core/game_core.hpp"
#include "../level/level.hpp"
#include "../overworld/overworld.hpp"
#include "../user/preferences.hpp"
#include "../gui/hud.hpp"
#include "../core/i18n.hpp"
#include "../core/filesystem/filesystem.hpp"
#include "../core/filesystem/resource_manager.hpp"
#include "../core/global_basic.hpp"

using namespace std;

namespace TSC {
/* *** *** *** *** *** *** *** *** Audio Sound *** *** *** *** *** *** *** *** *** */

AudioSound::AudioSound(void)
{
    m_data = NULL;
    m_resource_id = -1;
}

AudioSound::~AudioSound(void)
{
    Free();
}

void AudioSound::Load(Sound* data)
{
    if (m_data == data && mp_sound) {
        Stop();
        m_resource_id = -1;
        return;
    }

    Free();
    m_data = data;
}

void AudioSound::Free(void)
{
    Stop();

    mp_sound.reset();

    if (m_data) {
        m_data = NULL;
    }

    m_resource_id = -1;
}

bool AudioSound::Play(int use_res_id, bool loops, float volume)
{
    if (!m_data) {
        return false;
    }

    if (use_res_id >= 0) {
        for (AudioSoundList::iterator itr = pAudio->m_active_sounds.begin(); itr != pAudio->m_active_sounds.end(); ++itr) {
            // get object pointer
            AudioSound* obj = (*itr);

            // skip self
            if (obj == this) {
                continue;
            }

            // stop Sounds using the given resource id
            if (obj->m_resource_id == use_res_id) {
                obj->Stop();
            }
        }
    }

    m_resource_id = use_res_id;
    // A repeated sound can keep its existing SFML playback object.
    if (!mp_sound)
        mp_sound.emplace(m_data->m_buffer);
    mp_sound->setVolume(volume);
    mp_sound->setLooping(loops);
    mp_sound->play();

    return true;
}

void AudioSound::Stop(void)
{
    // if not loaded
    if (!m_data || !mp_sound) {
        return;
    }

    mp_sound->stop();
}

/* *** *** *** *** *** *** *** *** Audio *** *** *** *** *** *** *** *** *** */

Audio::Audio(void)
{
    m_initialised = false;
    m_sound_enabled = false;
    m_music_enabled = false;

    m_debug = false;

    m_sound_volume = Preferences::m_sound_volume_default;
    m_music_volume = Preferences::m_music_volume_default;
}

Audio::~Audio(void)
{
    Close();
}

bool Audio::Init(void)
{
    bool sound = pPreferences->m_audio_sound;
    bool music = pPreferences->m_audio_music;

    // if no change
    if (m_music_enabled == music && m_sound_enabled == sound) {
        return true;
    }

    Close(!sound, !music);

    // if no audio
    if (!music && !sound) {
        return true;
    }

    // Constructing sf::Music opens the shared SFML device, even before
    // playback. Keep it alive for sound-only sessions too.
    if (!m_music) {
        try {
            if (sf::PlaybackDevice::getDefaultDevice()) {
                m_music.emplace();
                if (!sf::PlaybackDevice::getDevice())
                    m_music.reset();
            }
        }
        catch (const std::exception& error) {
            cerr << "Audio initialization failed: " << error.what() << endl;
            m_music.reset();
        }

        if (!m_music) {
            TSC_DEBUG_LOG("No playback device available, continuing without audio.\n");
            return false;
        }
    }

    m_initialised = true;

    // music initialization
    if (music) {
        m_music_enabled = true;

        // set music volume
        Set_Music_Volume(m_music_volume);
    }
    // music de-initialization
    else {
        m_music_enabled = false;
    }

    // sound initialization
    if (sound) {
        m_sound_enabled = true;

        // set sound volume
        Set_Sound_Volume(m_sound_volume);
    }
    // sound de-initialization
    else {
        m_sound_enabled = false;
    }

    m_max_sounds = 100; // XXX: what???

    return true;
}

void Audio::Close(bool close_sound/*=true*/, bool close_music/*=true*/)
{
    Stop_Music_Preview();
    if (m_initialised) {
        if (m_debug) {
            cout << "Closing Audio System" << endl;
        }

        if (m_sound_enabled && close_sound) {
            Stop_Sounds();

            // clear sounds
            for (AudioSoundList::iterator itr = m_active_sounds.begin(); itr != m_active_sounds.end(); ++itr) {
                delete *itr;
            }

            m_active_sounds.clear();
            m_level_sounds_loaded = false;
            // The channels no longer reference these decoded samples. Reload
            // effects on demand if the player switches sound back on.
            if (pSound_Manager)
                pSound_Manager->Delete_All();

            m_max_sounds = 0;
            m_sound_enabled = false;
        }

        if (m_music_enabled && close_music) {
            Halt_Music();

            m_music_enabled = false;
        }

        m_initialised = m_sound_enabled || m_music_enabled;
        if (!m_initialised)
            m_music.reset();
    }

    m_fade_direction = FadeDirection::NONE;
}

static fs::path Resolve_Sound_Path(const fs::path& filename)
{
    // A caller can supply a file relative to the working directory.
    if (filename.is_absolute() || File_Exists(filename))
        return filename;
    return pResource_Manager->Get_Game_Sounds_Directory() / filename;
}

void Audio::Preload_Level_Sounds()
{
    if (!m_sound_enabled || m_level_sounds_loaded)
        return;

    // Warm up frequent effects before gameplay. Menu, map and save sounds
    // are cached on first use by Play_Sound.
    static constexpr const char* effects[] = {
        "wall_hit.wav",
        "player/dead.ogg",
        "itembox_get.ogg",
        "itembox_set.ogg",
        "player/pickup_item.wav",
        "player/jump_small.ogg",
        "player/jump_small_power.ogg",
        "player/jump_big.ogg",
        "player/jump_big_power.ogg",
        "player/jump_ghost.ogg",
        "player/powerdown.ogg",
        "player/ghost_end.ogg",
        "player/run_stop.ogg",
        "enter_pipe.ogg",
        "leave_pipe.ogg",
        "item/star_kill.ogg",
        "item/fireball.ogg",
        "item/iceball.wav",
        "item/ice_kill.wav",
        "item/fireball_explode.wav",
        "item/fireball_repelled.wav",
        "item/fireball_explosion.wav",
        "item/iceball_explosion.wav",
        "item/fireplant.ogg",
        "item/jewel_1.ogg",
        "item/jewel_2.ogg",
        "item/live_up.ogg",
        "item/live_up_2.ogg",
        "item/mushroom.ogg",
        "item/mushroom_ghost.ogg",
        "item/mushroom_blue.wav",
        "item/moon.ogg",
        "item/empty_box.wav",
        "enemy/eato/die.ogg",
        "enemy/gee/die.ogg",
        "enemy/furball/die.ogg",
        "enemy/boss/furball/hit.wav",
        "enemy/boss/furball/hit_failed.wav",
        "enemy/flyon/die.ogg",
        "enemy/krush/die.ogg",
        "ambient/thunder_1.ogg",
        "enemy/larry/red/die.ogg",
        "enemy/rokko/activate.wav",
        "enemy/rokko/hit.wav",
        "enemy/spika/move.ogg",
        "enemy/thromp/hit.ogg",
        "enemy/thromp/die.ogg",
        "enemy/army/hit.ogg",
        "enemy/army/shell/hit.ogg",
        "enemy/army/stand_up.wav",
        "enemy/boss/turtle/big_hit.ogg",
        "enemy/boss/turtle/shell_attack.ogg",
        "enemy/boss/turtle/power_up.ogg",
        "sprout_1.ogg",
        "stomp_1.ogg",
        "stomp_4.ogg",
    };
    for (const auto* effect : effects)
        Get_Sound_File(utf8_to_path(effect));
    m_level_sounds_loaded = true;
}

Sound* Audio::Get_Sound_File(fs::path filename) const
{
    if (!m_initialised || !m_sound_enabled)
        return nullptr;

    filename = Resolve_Sound_Path(filename);
    if (auto* sound = pSound_Manager->Get_Pointer(filename))
        return sound;
    return Load_Sound_File(filename);
}

Sound* Audio::Load_Sound_File(const fs::path& filename) const
{
    auto sound = std::make_unique<Sound>();
    if (!sound->Load(filename))
        return nullptr;

    if (m_debug)
        cout << "Loaded sound file : " << filename.c_str() << endl;

    pSound_Manager->Add(sound.get());
    return sound.release();
}

void Audio::Report_Audio_File_Error(const fs::path& filename, const char* message, bool show_warning)
{
    cerr << message << " " << path_to_utf8(filename) << endl;

    if (show_warning && gp_hud && m_reported_audio_failures.insert(filename).second) {
        gp_hud->Show_Warning(std::string(message) + "\n" + path_to_utf8(filename.filename()));
    }
}

bool Audio::Play_Sound(fs::path filename, int res_id /* = -1 */, int volume /* = -1 */, bool loops /* = false */)
{
    if (!m_initialised || !m_sound_enabled) {
        return false;
    }

    filename = Resolve_Sound_Path(filename);
    auto* sound_data = pSound_Manager->Get_Pointer(filename);
    if (!sound_data) {
        if (!File_Exists(filename)) {
            Report_Audio_File_Error(filename, _("Sound file could not be found."));
            return false;
        }

        sound_data = Load_Sound_File(filename);
        if (!sound_data) {
            Report_Audio_File_Error(filename, _("Sound file could not be loaded."));
            return false;
        }
    }

    // create channel
    AudioSound* sound = Create_Sound_Channel(sound_data, res_id);

    if (!sound) {
        // no free channel available
        return false;
    }

    if (volume > MAX_VOLUME) {
        cerr << "PlaySound Volume is out of range : " << volume << endl;
        volume = m_sound_volume;
    }
    else if (volume < 0) {
        volume = m_sound_volume;
    }

    sound->Load(sound_data);
    if (!sound->Play(res_id, loops, volume)) {
        Report_Audio_File_Error(filename, _("Sound file could not be played."));
        return false;
    }

    return true;
}

void Audio::Apply_Music_Cue_Points(const fs::path& filename, bool loops)
{
    m_music_end_offset = sf::Time::Zero;

    fs::path cue_file = filename;
    cue_file += ".loop";
    if (!File_Exists(cue_file)) {
        return;
    }

    fs::ifstream input(cue_file);
    std::int32_t start_ms, end_ms, loop_start_ms, loop_end_ms;
    std::string extra;
    if (!(input >> start_ms >> end_ms >> loop_start_ms >> loop_end_ms) || (input >> extra)
        || start_ms < 0 || start_ms > loop_start_ms || loop_start_ms >= loop_end_ms
        || loop_end_ms > end_ms || sf::milliseconds(end_ms) > m_music->getDuration()) {
        Report_Audio_File_Error(cue_file, _("Invalid music cue points. Playing the full track."));
        return;
    }

    const sf::Time start = sf::milliseconds(start_ms);
    const sf::Time end = sf::milliseconds(end_ms);
    if (loops) {
        const sf::Time loop_start = sf::milliseconds(loop_start_ms);
        const sf::Time loop_length = sf::milliseconds(loop_end_ms) - loop_start;
        m_music->setLoopPoints({loop_start, loop_length});
    }
    else {
        m_music_end_offset = end;
    }
    m_music->setPlayingOffset(start);
}

bool Audio::Play_Music(fs::path filename, bool loops /* = false */, bool force /* = true */, unsigned int fadein_ms /* = 0 */, int volume_percent /* = 100 */)
{
    volume_percent = std::clamp(volume_percent, 0, 100);
    if (!filename.is_absolute())
        filename = pResource_Manager->Get_Game_Music_Directory() / filename;

    // no valid file
    if (!File_Exists(filename)) {
        Report_Audio_File_Error(filename, _("Music file could not be found."), m_music_enabled && m_initialised);
        return false;
    }

    // save music filename
    m_music_filename = filename;
    m_music_requested_volume_percent = volume_percent;

    if (!m_music_enabled || !m_initialised) {
        return false;
    }

    // if music is stopped resume it
    Resume_Music();

    // if no music is playing or force to play the given music
    if (!Is_Music_Playing() || force) {
        // stop current music
        Halt_Music();

        // load the given music
        if (!m_music->openFromFile(path_to_utf8(filename).c_str())) {
            Report_Audio_File_Error(filename, _("Music file could not be loaded."));

            // failed to play
            return false;
        }

        m_music_track_volume_percent = volume_percent;
        Apply_Music_Cue_Points(filename, loops);
        m_music->setLooping(loops);
        // set up fade in
        if (fadein_ms) {
            m_music->setVolume(0);
            m_fade_direction = FadeDirection::IN;
            m_fade_time_start = std::chrono::high_resolution_clock::now();
            m_fade_time_total = fadein_ms;
        }
        else {
            m_music->setVolume(Effective_Music_Volume());
        }
        m_music->play();
    }
    // music is playing and is not forced
    else {
        // put it in the queue of music to play next
        m_next_music.emplace(filename, loops, fadein_ms, volume_percent);
    }

    return true;
}

AudioSound* Audio::Get_Playing_Sound(fs::path filename)
{
    if (!m_sound_enabled || !m_initialised) {
        return NULL;
    }

    // add sound directory
    if (!filename.is_absolute())
        filename = pResource_Manager->Get_Game_Sounds_Directory() / filename;

    // get all sounds
    for (AudioSoundList::const_iterator itr = m_active_sounds.begin(); itr != m_active_sounds.end(); ++itr) {
        // get object pointer
        AudioSound* obj = (*itr);

        // if not playing
        if (!obj->mp_sound || obj->mp_sound->getStatus() != sf::SoundSource::Status::Playing) {
            continue;
        }

        // found it
        if (obj->m_data && obj->m_data->m_filename.compare(filename) == 0) {
            // return first found
            return obj;
        }
    }

    // not found
    return NULL;
}

AudioSound* Audio::Create_Sound_Channel(const Sound* data, int resource_id)
{
    assert(m_max_sounds > 0);

    AudioSound* available = nullptr;
    AudioSound* replacement = nullptr;
    for (auto* channel : m_active_sounds) {
        if (channel->mp_sound && channel->mp_sound->getStatus() == sf::SoundSource::Status::Playing) {
            if (resource_id >= 0 && channel->m_resource_id == resource_id)
                replacement = channel;
            continue;
        }
        if (channel->m_data == data)
            return channel;
        if (!available)
            available = channel;
    }
    if (available)
        return available;
    if (replacement)
        return replacement;

    // if not maximum sounds
    if (m_active_sounds.size() < m_max_sounds) {
        AudioSound* sound = new AudioSound();
        m_active_sounds.push_back(sound);
        return sound;
    }

    // none found
    return NULL;
}

void Audio::Toggle_Music(void)
{
    pPreferences->m_audio_music = !pPreferences->m_audio_music;
    Init();

    // play music
    if (m_music_enabled && !m_music_filename.empty()) {
        Play_Music(m_music_filename, true, true, 2000, m_music_requested_volume_percent);
    }
}

void Audio::Toggle_Sounds(void)
{
    pPreferences->m_audio_sound = !pPreferences->m_audio_sound;
    Init();

    // play test sound
    if (m_sound_enabled) {
        Play_Sound("audio_on.ogg");
    }
}

void Audio::Pause_Music(void)
{
    if (!m_music_enabled || !m_initialised) {
        return;
    }

    // if music is playing
    m_music->pause();
}

void Audio::Resume_Music(void)
{
    if (!m_music_enabled || !m_initialised) {
        return;
    }

    if (Is_Music_Paused()) {
        m_music->play();
    }
}

void Audio::Fadeout_Music(unsigned int ms /* = 500 */)
{
    if (!m_music_enabled || !m_initialised) {
        return;
    }

    // if music is currently not playing
    if (!Is_Music_Playing()) {
        return;
    }

    m_fade_direction = FadeDirection::OUT;
    m_fade_time_start = std::chrono::high_resolution_clock::now();
    m_fade_time_total = ms;
}

void Audio::Set_Music_Position(float position)
{
    if (!m_music_enabled || !m_initialised) {
        return;
    }

    m_music->setPlayingOffset(sf::seconds(position));
}

bool Audio::Is_Music_Paused(void) const
{
    if (!m_music_enabled || !m_initialised) {
        return false;
    }

    return m_music->getStatus() == sf::SoundSource::Status::Paused;
}

bool Audio::Is_Music_Playing(void) const
{
    if (!m_music_enabled || !m_initialised) {
        return false;
    }

    return m_music->getStatus() == sf::SoundSource::Status::Playing;
}

void Audio::Halt_Music(void)
{
    if (!m_initialised) {
        return;
    }

    m_music->stop();
    m_fade_direction = FadeDirection::NONE;
}

void Audio::Reset_Music()
{
    Stop_Music_Preview();
    Halt_Music();
    m_next_music = {};
    m_music_filename.clear();
}

void Audio::Stop_Sounds(int resource_id) const
{
    if (!m_initialised) {
        return;
    }

    for (auto* sound : m_active_sounds) {
        if (resource_id == -1 || sound->m_resource_id == resource_id)
            sound->Stop();
    }
}

void Audio::Set_Sound_Volume(uint8_t volume)
{
    // not active
    if (!m_initialised) {
        return;
    }

    // out of range
    if (volume > MAX_VOLUME) {
        volume = MAX_VOLUME;
    }

    for (AudioSoundList::iterator itr = pAudio->m_active_sounds.begin(); itr != pAudio->m_active_sounds.end(); ++itr) {
        // get object pointer
        AudioSound* obj = (*itr);

        // set volume
        if (obj->mp_sound)
            obj->mp_sound->setVolume(volume);
    }
}

void Audio::Set_Music_Volume(uint8_t volume)
{
    // not active
    if (!m_initialised || !m_music_enabled) {
        return;
    }

    // out of range
    if (volume > MAX_VOLUME) {
        volume = MAX_VOLUME;
    }

    m_music_volume = volume;
}

float Audio::Effective_Music_Volume() const
{
    return m_music_volume * (m_music_track_volume_percent / 100.0f);
}

bool Audio::Start_Music_Preview(const fs::path& filename, int volume_percent)
{
    if (!m_music_enabled || !m_initialised || filename.empty())
        return false;

    const auto path = filename.is_absolute() ? filename : pResource_Manager->Get_Game_Music_Directory() / filename;
    auto preview = std::make_unique<sf::Music>();
    if (!preview->openFromFile(path_to_utf8(path).c_str())) {
        Report_Audio_File_Error(path, _("Music file could not be loaded."));
        return false;
    }

    Stop_Music_Preview();
    m_resume_music_after_preview = Is_Music_Playing();
    if (m_resume_music_after_preview)
        Pause_Music();

    m_music_preview_started = std::chrono::high_resolution_clock::now();
    preview->setVolume(m_music_volume * std::clamp(volume_percent, 0, 100) / 100.0f);
    preview->play();
    m_music_preview = std::move(preview);
    return true;
}

void Audio::Stop_Music_Preview()
{
    if (!m_music_preview)
        return;

    m_music_preview.reset();
    // Resume an in-progress fade at the point where auditioning began.
    if (m_fade_direction != FadeDirection::NONE)
        m_fade_time_start += std::chrono::high_resolution_clock::now() - m_music_preview_started;

    if (m_resume_music_after_preview)
        Resume_Music();
    m_resume_music_after_preview = false;
}

void Audio::Update(void)
{
    if (!m_initialised || !m_music_enabled) {
        return;
    }

    if (m_music_preview) {
        if (m_music_preview->getStatus() == sf::SoundSource::Status::Playing)
            return;
        Stop_Music_Preview();
    }

    if (m_music_end_offset != sf::Time::Zero && Is_Music_Playing()
        && m_music->getPlayingOffset() >= m_music_end_offset) {
        Halt_Music();
    }

    // if music is enabled but nothing is playing
    if (!Is_Music_Playing() && !m_next_music.empty()) {
        // play the next song in the queue
        NextMusicInfo next = m_next_music.top();
        m_next_music.pop();
        Play_Music(next.filename, next.loops, true, next.fadein_ms, next.volume_percent);
    }
    // if we are currently fading music
    else if (m_fade_direction != FadeDirection::NONE) {
        auto passed = std::chrono::high_resolution_clock::now() - m_fade_time_start;
        unsigned int passed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(passed).count();
        if (passed_ms >= m_fade_time_total) {
            // done fading; reset volume
            if (m_fade_direction == FadeDirection::OUT) {
                Halt_Music();
            }
            m_music->setVolume(Effective_Music_Volume());
            m_fade_direction = FadeDirection::NONE;
        } else {
            // update volume
            const float progress = static_cast<float>(passed_ms) / m_fade_time_total;
            const float gain = m_fade_direction == FadeDirection::OUT ? 1.0f - progress : progress;
            m_music->setVolume(Effective_Music_Volume() * gain);
        }
    } else {
        // make sure current volume is up-to-date
        m_music->setVolume(Effective_Music_Volume());
    }
}

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

Audio* pAudio = NULL;

/* *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** *** */

} // namespace TSC
