#pragma once

#include <span>

namespace aidj::analysis
{
/** Which beats start a bar: those whose number leaves `first` when divided by beatsPerBar. */
struct Bars
{
    int beatsPerBar = 4, first = 0;
    float confidence = 0;                       // 0 to 1
};

/** From the odds, frame by frame, that a bar starts, at the time of each beat. */
Bars findBars (std::span<const float> downbeatOdds, double framesPerSecond, std::span<const double> beats);

/** From how much each beat sounds like the first of a bar, in any unit. Takes bars of four for granted. */
Bars findBars (std::span<const double> evidence);
}
