#pragma once

#include "dsp/delay/Diffuser.h"
#include "dsp/devices/reverb/ReverbParameters.h"

namespace spritz::dsp::reverb
{
inline constexpr std::size_t earlyTapsPerSide = 12;
inline constexpr double largestSize = 2.0;

/** The proportions of a mode at 100% size. */
struct Space
{
    double loopScale;                                           // of the feedback lines, times 30 to 83 ms
    std::array<double, Diffuser::numSteps> diffuserSeconds;     // longest delay per step
    double firstReflection, lastReflection;                     // seconds
    double earlyLevel, tailLevel;                               // at the default settings
    double modulationSeconds;                                   // at full depth
};

const Space& spaceFor (Mode);

/** Delay lengths in samples for one mode, size and sample rate. */
struct TailLengths
{
    LaneLengths loop {};
    Diffuser::Lengths diffuser {};
    bool operator== (const TailLengths&) const = default;
};

struct EarlyLengths
{
    std::array<std::array<int, earlyTapsPerSide>, 2> taps {};
    bool operator== (const EarlyLengths&) const = default;
};

TailLengths tailLengths (Mode, double size, double decaySeconds, double sampleRate);
EarlyLengths earlyLengths (Mode, double size, double sampleRate);

/** The smallest prime that isn't below n. Delays with no common factor keep their echoes
    from falling on top of each other. */
int primeFrom (int n);
}
