#pragma once

#include <cstdint>

namespace spritz::dsp
{
/** A small seeded generator (splitmix64), so renders repeat exactly. */
class Random
{
public:
    explicit Random (std::uint64_t seed = 1) : state (seed) {}

    std::uint32_t bits()        { return (std::uint32_t) (mix (state += increment) >> 32); }

    /** 0 up to but not including 1. */
    float unipolar()            { return (float) (bits() >> 8) * 0x1p-24f; }

    /** -1 up to but not including 1. */
    float bipolar()             { return unipolar() * 2.0f - 1.0f; }

    /** A repeatable value from -1 to 1 for each pair of numbers. */
    static float hash (std::uint64_t seed, std::uint64_t index)
    {
        return (float) (mix (mix (seed + increment) + index * increment) >> 40) * 0x1p-23f - 1.0f;
    }

private:
    static constexpr std::uint64_t increment = 0x9e3779b97f4a7c15ull;

    static std::uint64_t mix (std::uint64_t z)
    {
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }

    std::uint64_t state;
};
}
