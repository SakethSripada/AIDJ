#include "dsp/devices/reverb/ReverbSpaces.h"

namespace spritz::dsp::reverb
{
namespace
{
constexpr std::array<Space, 4> spaces
{{
    { 1.00, { 0.003, 0.006, 0.012, 0.018 }, 0.0020, 0.028, 0.8, 1.0, 0.0014 },
    { 1.60, { 0.006, 0.012, 0.024, 0.048 }, 0.0070, 0.080, 0.5, 1.4, 0.0018 },
    { 1.00, {},                             0.0012, 0.022, 0.3, 0.6, 0.0004 },
    { 2.20, { 0.012, 0.025, 0.050, 0.090 }, 0.0200, 0.140, 0.5, 1.8, 0.0028 },
}};

/** A repeatable stand-in for random placement, 0 to 1. */
double scatter (unsigned n)
{
    n = (n ^ (n >> 16)) * 0x45d9f3bu;
    n = (n ^ (n >> 16)) * 0x45d9f3bu;
    return (double) ((n ^ (n >> 16)) & 0xffffffu) / 16777216.0;
}
}

const Space& spaceFor (Mode mode)       { return spaces[(std::size_t) mode]; }

int primeFrom (int n)
{
    const auto isPrime = [] (int x)
    {
        for (int d = 3; d * d <= x; d += 2)
            if (x % d == 0)
                return false;
        return true;
    };

    n |= 1;
    while (! isPrime (n))
        n += 2;
    return n;
}

TailLengths tailLengths (Mode mode, double size, double decaySeconds, double sampleRate)
{
    const auto& space = spaceFor (mode);
    TailLengths lengths;

    // A tail that is gone within a few trips round the longest line fades in audible steps,
    // so short decays get shorter lines. Moving in steps saves constant small changes.
    const double shortening = std::ceil (std::clamp (decaySeconds / 1.2, 0.3, 1.0) * 20.0) / 20.0;

    for (std::size_t i = 0; i < numLanes; ++i)
    {
        const double seconds = 0.030 * std::pow (0.083 / 0.030, (double) i / (numLanes - 1));
        lengths.loop[i] = primeFrom ((int) std::lround (seconds * space.loopScale * shortening * size * sampleRate));
    }

    // Each step divides its range into 16 equal slots and puts one lane somewhere in each,
    // so the echoes are irregular but never bunch up.
    for (std::size_t s = 0; s < Diffuser::numSteps; ++s)
        for (std::size_t i = 0; i < numLanes; ++i)
        {
            const double slot = ((double) i + scatter ((unsigned) (s * numLanes + i + 1))) / numLanes;
            lengths.diffuser[s][i] = (int) (slot * space.diffuserSeconds[s] * size * sampleRate);
        }

    return lengths;
}

EarlyLengths earlyLengths (Mode mode, double size, double sampleRate)
{
    const auto& space = spaceFor (mode);
    EarlyLengths lengths;

    for (std::size_t side = 0; side < 2; ++side)
        for (std::size_t i = 0; i < earlyTapsPerSide; ++i)
        {
            const double position = ((double) i + 0.8 * scatter ((unsigned) (1000 + side * 100 + i))) / earlyTapsPerSide;
            const double seconds = space.firstReflection * std::pow (space.lastReflection / space.firstReflection, position);
            lengths.taps[side][i] = (int) (seconds * size * sampleRate);
        }

    return lengths;
}
}
