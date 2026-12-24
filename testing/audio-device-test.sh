#!/usr/bin/env bash
# Run the production initialization and shutdown paths without a window or speakers.
set -euo pipefail
cd "$(dirname "$0")/.."
scratch="$(mktemp -d "${TMPDIR:-.}/tsc-audio.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
{
cat <<'CPP'
#include <cassert>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <vector>
#ifdef REAL_SFML
#include <SFML/Audio.hpp>
#else
namespace sf {
    enum class Device { absent, busy, error, ready };
    Device device = Device::absent;
    int attempts = 0;
    namespace PlaybackDevice {
        bool getDefaultDevice() { return device != Device::absent; }
        bool getDevice() { return device == Device::ready; }
    }
    struct Music {
        Music() {
            ++attempts;
            if (device == Device::error)
                throw std::runtime_error("simulated device error");
        }
        void stop() {}
    };
}
#endif
using namespace std;
#define TSC_DEBUG_LOG(message) ((void)0)
struct Preferences {
    bool m_audio_sound = true, m_audio_music = true;
    static constexpr int m_music_volume_default = 50, m_sound_volume_default = 50;
} preferences, *pPreferences = &preferences;
struct Audio {
    using AudioSoundList = vector<int*>;
    AudioSoundList m_active_sounds;
    enum class FadeDirection { NONE };
    FadeDirection m_fade_direction;
    bool m_initialised, m_music_enabled, m_sound_enabled, m_debug;
    int m_music_volume, m_sound_volume, m_max_sounds;
CPP
sed -n '/ m_music;$/p' tsc/src/audio/audio.hpp
cat <<'CPP'
    Audio();
    ~Audio();
    bool Init();
    void Close(bool = true, bool = true);
    void Halt_Music();
    void Stop_Music_Preview() {}
    void Stop_Sounds() {}
    void Set_Music_Volume(int) { assert(m_music); }
    void Set_Sound_Volume(int) { assert(m_music); }
};
CPP
sed -n '/^Audio::Audio(void)/,/^}/p; /^Audio::~Audio(void)/,/^}/p;
        /^bool Audio::Init(/,/^}/p; /^void Audio::Close(/,/^}/p;
        /^void Audio::Halt_Music(/,/^}/p' tsc/src/audio/audio.cpp
cat <<'CPP'
int main() {
    Audio audio;
#ifndef REAL_SFML
    for (auto device : {sf::Device::absent, sf::Device::busy, sf::Device::error}) {
        sf::device = device;
        assert(!audio.Init());
        assert(!audio.m_initialised && !audio.m_music && !audio.m_sound_enabled && !audio.m_music_enabled);
        assert(preferences.m_audio_music && preferences.m_audio_sound);
        audio.Halt_Music();
        audio.Close();
    }
    assert(sf::attempts == 2);
    sf::device = sf::Device::ready;
#endif
    preferences.m_audio_sound = preferences.m_audio_music = false;
    assert(audio.Init() && !audio.m_music);
#ifndef REAL_SFML
    assert(sf::attempts == 2);
#endif
    preferences.m_audio_sound = true;
    if (!audio.Init()) {
#ifdef REAL_SFML
        assert(!audio.m_initialised && !audio.m_music);
        return 0;
#else
        return 1;
#endif
    }
    assert(audio.m_sound_enabled && !audio.m_music_enabled);
    preferences.m_audio_music = true;
    assert(audio.Init() && audio.m_music_enabled && audio.m_sound_enabled);
    preferences.m_audio_sound = false;
    assert(audio.Init() && audio.m_music_enabled && !audio.m_sound_enabled);
    audio.Close();
    assert(!audio.m_music && !audio.m_initialised);
}
CPP
} > "$scratch/test.cpp"
# Saving unrelated preferences must not persist a temporary device failure.
if grep -Eq 'm_audio_(sound|music) *= *pAudio->m_(sound|music)_enabled' tsc/src/user/preferences.cpp; then
    echo "Runtime audio availability overwrites the player preferences" >&2
    exit 1
fi
if [[ ${1:-} == --sfml ]]; then
    set -- -DREAL_SFML $(pkg-config --cflags --libs sfml-audio)
fi
"${CXX:-c++}" -std=c++17 "$scratch/test.cpp" "$@" -o "$scratch/test"
"$scratch/test"
