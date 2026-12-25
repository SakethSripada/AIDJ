#pragma once

#include "analysis/Analyzer.h"

namespace spritz::analysis
{
/** The finest level and all the coarser ones made from it. */
std::vector<std::vector<Waveform::Column>> withLevels (std::vector<Waveform::Column> finest);
}
