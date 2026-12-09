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
#elif defined(TSC_SPEECH_DISPATCHER)
#include <libspeechd.h>
#endif

namespace TSC {

TextSpeech::~TextSpeech()
{
    if (m_stop)
        m_stop();
}

bool TextSpeech::Is_Available()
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

void TextSpeech::Speak(const std::string& text, std::string language)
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
    if (FAILED(CoCreateInstance(__uuidof(SpVoice), nullptr, CLSCTX_INPROC_SERVER,
        __uuidof(ISpVoice), reinterpret_cast<void**>(&voice)))) {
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
    const auto locale = Utf16(language);
    if (!locale.empty()) {
        const auto id = LocaleNameToLCID(locale.c_str(), 0);
        if (id) {
            wchar_t filter[32];
            std::swprintf(filter, sizeof(filter) / sizeof(*filter), L"Language=%x",
                static_cast<unsigned>(LANGIDFROMLCID(id)));
            // MinGW ships the SAPI interfaces without all of the SDK helpers.
            ISpObjectTokenCategory* category = nullptr;
            if (SUCCEEDED(CoCreateInstance(__uuidof(SpObjectTokenCategory), nullptr,
                CLSCTX_INPROC_SERVER, __uuidof(ISpObjectTokenCategory),
                reinterpret_cast<void**>(&category)))) {
                IEnumSpObjectTokens* tokens = nullptr;
                if (SUCCEEDED(category->SetId(SPCAT_VOICES, FALSE)) &&
                    SUCCEEDED(category->EnumTokens(filter, nullptr, &tokens))) {
                    ISpObjectToken* token = nullptr;
                    if (tokens->Next(1, &token, nullptr) == S_OK) {
                        voice->SetVoice(token);
                        token->Release();
                    }
                    tokens->Release();
                }
                category->Release();
            }
        }
    }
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
