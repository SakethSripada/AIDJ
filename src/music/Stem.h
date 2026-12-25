#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace spritz
{
/** The parts a track is separated into, in the order they are stored and mixed. */
enum class Stem : std::uint8_t { drums, bass, melody, vocals };

inline constexpr int numStems = 4;
inline constexpr std::array<std::string_view, numStems> stemNames { "drums", "bass", "melody", "vocals" };

/** A set of stems, one bit each. */
using StemMask = std::uint8_t;
inline constexpr StemMask allStems = 0b1111;
constexpr StemMask maskOf (Stem s)      { return (StemMask) (1u << (unsigned) s); }
}
