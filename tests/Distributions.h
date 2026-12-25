#pragma once

#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>

/** Random numbers that are the same everywhere. The standard fixes what std::mt19937 gives but not what
    its distributions make of it, so with those a test would check something else on each system. */
namespace spritz::test
{
/** From `low` up to but not including `high`. */
inline float between (std::mt19937& random, float low, float high)
{
    return low + (high - low) * ((float) (random() >> 8) * 0x1p-24f);
}

/** From `low` to `high`, both included. */
inline int between (std::mt19937& random, int low, int high)
{
    return low + (int) (((std::uint64_t) random() * (std::uint64_t) (high - low + 1)) >> 32);
}

/** Spread around 0 like noise in nature, with a deviation of 1. */
inline double normal (std::mt19937& random)
{
    const double size = ((double) random() + 1.0) * 0x1p-32, angle = (double) random() * 0x1p-32;
    return std::sqrt (-2.0 * std::log (size)) * std::cos (2.0 * std::numbers::pi * angle);
}
}
