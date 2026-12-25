#pragma once

#include "analysis/parts/BarFeatures.h"

namespace spritz::analysis
{
/** From 1, a pad on its own, to 10, a peak-time drop. The same scale for all tracks. */
struct Energy
{
    float track = 1;                            // of the loud sections
    std::vector<float> bars;                    // none is higher than the track's
    std::vector<float> distance;                // how far each bar is below the loud ones, about in dB; the energy comes from it
};

Energy measureEnergy (const std::vector<BarFeatures>&, double bpm);

/** The energy of a stretch that is so far below the loud parts of a track. */
float energyAt (float trackEnergy, float distance);
}
