#ifndef TSC_TEXT_SPEECH_HPP
#define TSC_TEXT_SPEECH_HPP

#include <functional>
#include <string>

namespace TSC {

/// A single, cancellable reading of a text box.
class TextSpeech {
public:
    TextSpeech() = default;
    ~TextSpeech();
    TextSpeech(const TextSpeech&) = delete;
    TextSpeech& operator=(const TextSpeech&) = delete;

    static bool Is_Available();
    void Speak(const std::string& text, std::string language);

private:
    std::function<void()> m_stop;
};

} // namespace TSC

#endif
