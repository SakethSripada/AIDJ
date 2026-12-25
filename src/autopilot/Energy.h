#pragma once

#include <cstdint>
#include <span>
#include <vector>

/** The energy that a set should have, on the scale of TrackAnalysis::energy. */
namespace spritz::autopilot
{
/** For the next track, after these, if nobody asks for anything. The level stays where it has been, but it
    comes in waves: it climbs for a few tracks and then gives the floor a rest. */
double waveAfter (std::span<const float> heard, std::uint32_t seed);

/** For each place of a set of tracks with these energies: it starts below the middle, has its peak after
    three quarters and comes down a little at the end, with waves on the way. Uses each energy once, so there
    is an order that has exactly this shape. */
std::vector<double> arcOver (std::vector<float> energies);

/** A curve given by some values, for `count` places. */
std::vector<double> spread (std::span<const float> curve, std::size_t count);
}
