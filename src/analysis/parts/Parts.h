#pragma once

#include "analysis/Analyzer.h"

namespace spritz::analysis
{
/** The first and the last moment that can be heard, in seconds. Both 0 for silence. */
struct AudibleRange
{
    double start = 0, end = 0;
};

AudibleRange findAudible (const Audio&);

/** Fills in what a track is made of: its bars, sections, phrases, energies, vocals and what each stem does.
    The grid has to be there already.

    The voice is measured on its stem if there is one, and otherwise listened for with Spleeter's network
    for vocals. Without that either, no vocals are found. */
Status findParts (const Audio&, const Models&, const Stems*, const std::function<bool (double)>& keepGoing, TrackAnalysis&);
}
