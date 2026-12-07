#ifndef TSC_CONTROLLER_RUMBLE_HPP
#define TSC_CONTROLLER_RUMBLE_HPP

#include <cstdint>

struct SDL_Joystick;

namespace TSC {

class ControllerRumble {
public:
    ControllerRumble() = default;
    ~ControllerRumble();
    ControllerRumble(const ControllerRumble&) = delete;
    ControllerRumble& operator=(const ControllerRumble&) = delete;

    static bool Is_Available();
    void Update();
    void Close();
    bool Pulse(unsigned int vendor, unsigned int product, std::uint16_t low,
               std::uint16_t high, unsigned int milliseconds);

private:
#ifdef TSC_ENABLE_CONTROLLER_RUMBLE
    bool m_initialized = false;
    SDL_Joystick* m_joystick = nullptr;
#endif
};

} // namespace TSC

#endif
