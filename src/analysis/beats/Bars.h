#pragma once

#include <span>
#include <vector>

namespace spritz::analysis
{
/** Which beats start a bar: those whose number leaves `first` when divided by beatsPerBar. */
struct Bars
{
    int beatsPerBar = 4, first = 0;
    float confidence = 0;                       // 0 to 1
};

/** The highest odds near each of some times in seconds, within what makes a difference. */
std::vector<double> evidenceAt (std::span<const float> odds, double framesPerSecond, std::span<const double> seconds);

/** From how much each beat sounds like the first of a bar, in any unit. Bars are of four beats, unless they
    may be of three and that explains the evidence much better. */
Bars findBars (std::span<const double> evidence, bool canBeWaltz);
}
