#pragma once

#include <span>

namespace spritz::dsp
{
/** Estimates the tempo of a rhythm from its onset strength over time. Returns 0 when nothing
    repeats. A recording that lasts a whole number of beats at a nearby tempo is taken to be
    a loop, which gives its tempo exactly. */
double estimateTempo (std::span<const float> onsetStrength, double framesPerSecond, double durationSeconds);
}
