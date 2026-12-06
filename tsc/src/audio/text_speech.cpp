#include "text_speech.hpp"

#include <algorithm>
#if defined(TSC_SPEECH_MAC)
#import <AVFoundation/AVFoundation.h>
#elif defined(TSC_SPEECH_WINDOWS)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sapi.h>
#include <cwchar>
#if __has_include(<sphelper.h>)
#include <sphelper.h>
#define TSC_SPEECH_VOICE_SELECTION
#endif
#elif defined(TSC_SPEECH_DISPATCHER)
#include <libspeechd.h>
#endif

namespace TSC {

Text_Speech::~Text_Speech()
{
    if (m_stop)
        m_stop();
}

bool Text_Speech::Is_Available()
{
#if defined(TSC_SPEECH_MAC) || defined(TSC_SPEECH_WINDOWS) || defined(TSC_SPEECH_DISPATCHER)
    return true;
#else
    return false;
#endif
}

#if defined(TSC_SPEECH_WINDOWS)
static std::wstring Utf16(const std::string& text)
{
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
    if (size <= 0)
        return {};
    std::wstring result(size, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, result.data(), size))
        return {};
    result.pop_back();
    return result;
}
#endif

void Text_Speech::Speak(const std::string& text, std::string language)
{
    if (m_stop) {
        m_stop();
        m_stop = {};
    }
    if (text.empty())
        return;

    std::replace(language.begin(), language.end(), '_', '-');
#if defined(TSC_SPEECH_MAC)
    @autoreleasepool {
        NSString* message = [[NSString alloc] initWithBytes:text.data() length:text.size()
            encoding:NSUTF8StringEncoding];
        if (!message)
            return;
        auto* voice = [[AVSpeechSynthesizer alloc] init];
        auto* utterance = [[AVSpeechUtterance alloc] initWithString:message];
        if (!language.empty()) {
            NSString* locale = [NSString stringWithUTF8String:language.c_str()];
            if (locale)
                utterance.voice = [AVSpeechSynthesisVoice voiceWithLanguage:locale];
        }
        [voice speakUtterance:utterance];
        m_stop = [voice] {
            [voice stopSpeakingAtBoundary:AVSpeechBoundaryImmediate];
        };
    }
#elif defined(TSC_SPEECH_WINDOWS)
    const auto message = Utf16(text);
    if (message.empty())
        return;

    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(init) && init != RPC_E_CHANGED_MODE)
        return;
    const bool uninitialize = SUCCEEDED(init);
    ISpVoice* voice = nullptr;
    if (FAILED(CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_INPROC_SERVER,
        IID_ISpVoice, reinterpret_cast<void**>(&voice)))) {
        if (uninitialize)
            CoUninitialize();
        return;
    }
    m_stop = [voice, uninitialize] {
        voice->Speak(nullptr, SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr);
        voice->Release();
        if (uninitialize)
            CoUninitialize();
    };
#ifdef TSC_SPEECH_VOICE_SELECTION
    const auto locale = Utf16(language);
    if (!locale.empty()) {
        const auto id = LocaleNameToLCID(locale.c_str(), 0);
        if (id) {
            wchar_t filter[32];
            std::swprintf(filter, sizeof(filter) / sizeof(*filter), L"Language=%x",
                static_cast<unsigned>(LANGIDFROMLCID(id)));
            ISpObjectToken* token = nullptr;
            if (SUCCEEDED(SpFindBestToken(SPCAT_VOICES, filter, nullptr, &token))) {
                voice->SetVoice(token);
                token->Release();
            }
        }
    }
#endif
    voice->Speak(message.c_str(), SPF_ASYNC | SPF_IS_NOT_XML, nullptr);
#elif defined(TSC_SPEECH_DISPATCHER)
    auto* connection = spd_open("tsc", "text-box", nullptr, SPD_MODE_SINGLE);
    if (!connection)
        return;
    if (!language.empty())
        spd_set_language(connection, language.c_str());
    if (spd_set_data_mode(connection, SPD_DATA_TEXT) < 0 ||
        spd_say(connection, SPD_MESSAGE, text.c_str()) < 0) {
        spd_close(connection);
        return;
    }
    m_stop = [connection] {
        spd_cancel(connection);
        spd_close(connection);
    };
#endif
}

} // namespace TSC
