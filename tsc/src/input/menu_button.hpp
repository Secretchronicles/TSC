#ifndef TSC_MENU_BUTTON_HPP
#define TSC_MENU_BUTTON_HPP

#include <optional>

namespace TSC {

// Keep the event stream authoritative. Polling only fills gaps between events.
class MenuButton {
public:
    void Reset() { m_down.reset(); }
    void Received(bool down) { m_down = down; }

    bool Missed_Transition(bool down)
    {
        const bool changed = m_down && *m_down != down;
        m_down = down;
        return changed;
    }

private:
    std::optional<bool> m_down;
};

} // namespace TSC
#endif
