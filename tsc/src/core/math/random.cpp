#include "random.hpp"

#include <cmath>
#include <random>

namespace TSC {
namespace {

// mt19937 specifies the engine's output sequence. Keep the range mappings
// here as well, since standard-library distributions may differ by platform.
std::mt19937 gameplay;
std::mt19937 presentation;

std::uint32_t Sample_Below(std::mt19937& engine, std::uint32_t bound)
{
    if (bound <= 1)
        return 0;

    // Reject the short prefix so each residue has the same number of inputs.
    const std::uint32_t threshold = (std::uint32_t{0} - bound) % bound;
    std::uint32_t sample;
    do {
        sample = static_cast<std::uint32_t>(engine());
    } while (sample < threshold);
    return sample % bound;
}

float Sample_Float(std::mt19937& engine, float min, float max)
{
    constexpr float max_sample = 16777215.0f;
    const auto sample = static_cast<std::uint32_t>(engine()) >> 8;
    return std::fma(max - min, static_cast<float>(sample) / max_sample, min);
}

} // namespace

void Seed_Random(std::uint32_t seed)
{
    gameplay.seed(seed);
    presentation.seed(seed ^ 0x9e3779b9u);
}

std::uint32_t Gameplay_Random(std::uint32_t bound)
{
    return Sample_Below(gameplay, bound);
}

std::uint32_t Presentation_Random(std::uint32_t bound)
{
    return Sample_Below(presentation, bound);
}

float Gameplay_Random_Float(float min, float max)
{
    return Sample_Float(gameplay, min, max);
}

float Presentation_Random_Float(float min, float max)
{
    return Sample_Float(presentation, min, max);
}

} // namespace TSC
