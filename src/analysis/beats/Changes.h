#pragma once

#include "analysis/beats/MelSpectrogram.h"
#include <span>
#include <vector>

namespace spritz::analysis
{
/** How much more the sound changes at each beat than at the beats around it, if one or two bars before it are
    compared with as many after it. Chords, basses and sections begin on downbeats, in almost all music that
    is danced to, so this tells where bars start without knowing any style. `beats` are in seconds. */
std::vector<double> changesAt (const MelSpectrogram&, std::span<const double> beats);
}
