#ifndef TSC_TEXT_SPEECH_HPP
#define TSC_TEXT_SPEECH_HPP

#include <functional>
#include <string>

namespace TSC {

/// A single, cancellable reading of a text box.
class Text_Speech {
public:
    Text_Speech() = default;
    ~Text_Speech();
    Text_Speech(const Text_Speech&) = delete;
    Text_Speech& operator=(const Text_Speech&) = delete;

    static bool Is_Available();
    void Speak(const std::string& text, std::string language);

private:
    std::function<void()> m_stop;
};

} // namespace TSC

#endif
