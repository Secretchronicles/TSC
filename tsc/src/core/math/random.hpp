#ifndef TSC_RANDOM_HPP
#define TSC_RANDOM_HPP

#include <cstdint>

namespace TSC {

// Seed the native game and presentation streams for a new session.
void Seed_Random(std::uint32_t seed);

// Return an integer in [0, bound), or zero when bound is zero.
std::uint32_t Gameplay_Random(std::uint32_t bound);
std::uint32_t Presentation_Random(std::uint32_t bound);

// Both endpoints are included. Reversed intervals are supported.
float Gameplay_Random_Float(float min, float max);
float Presentation_Random_Float(float min, float max);

} // namespace TSC

#endif
