#include "controller_rumble.hpp"

#ifdef TSC_ENABLE_CONTROLLER_RUMBLE
#include <SDL3/SDL.h>
#endif

namespace TSC {

ControllerRumble::~ControllerRumble()
{
    Close();
#ifdef TSC_ENABLE_CONTROLLER_RUMBLE
    if (m_initialized)
        SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
#endif
}

bool ControllerRumble::Is_Available()
{
#ifdef TSC_ENABLE_CONTROLLER_RUMBLE
    return true;
#else
    return false;
#endif
}

void ControllerRumble::Update()
{
#ifdef TSC_ENABLE_CONTROLLER_RUMBLE
    if (m_initialized)
        SDL_UpdateJoysticks();
#endif
}

void ControllerRumble::Close()
{
#ifdef TSC_ENABLE_CONTROLLER_RUMBLE
    if (m_joystick) {
        SDL_RumbleJoystick(m_joystick, 0, 0, 0);
        SDL_CloseJoystick(m_joystick);
        m_joystick = nullptr;
    }
#endif
}

bool ControllerRumble::Pulse(unsigned int vendor, unsigned int product, std::uint16_t low,
                             std::uint16_t high, unsigned int milliseconds)
{
#ifdef TSC_ENABLE_CONTROLLER_RUMBLE
    // SFML and SDL number devices independently. An unknown or ambiguous
    // hardware identity must not send feedback to a different controller.
    if (vendor == 0 || product == 0)
        return false;
    if (!m_initialized) {
        if (!SDL_InitSubSystem(SDL_INIT_JOYSTICK))
            return false;
        m_initialized = true;
        SDL_SetJoystickEventsEnabled(false);
    }
    SDL_UpdateJoysticks();

    int count = 0;
    SDL_JoystickID* devices = SDL_GetJoysticks(&count);
    SDL_JoystickID match = 0;
    for (int i = 0; i < count; ++i) {
        if (SDL_GetJoystickVendorForID(devices[i]) != vendor ||
            SDL_GetJoystickProductForID(devices[i]) != product)
            continue;
        if (match != 0) {
            match = 0;
            break;
        }
        match = devices[i];
    }
    SDL_free(devices);

    if (m_joystick && (!SDL_JoystickConnected(m_joystick) || SDL_GetJoystickID(m_joystick) != match))
        Close();
    if (match == 0)
        return false;
    if (!m_joystick)
        m_joystick = SDL_OpenJoystick(match);
    return m_joystick && SDL_RumbleJoystick(m_joystick, low, high, milliseconds);
#else
    static_cast<void>(vendor);
    static_cast<void>(product);
    static_cast<void>(low);
    static_cast<void>(high);
    static_cast<void>(milliseconds);
    return false;
#endif
}

} // namespace TSC
