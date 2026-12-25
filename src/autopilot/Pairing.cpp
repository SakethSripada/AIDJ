#include "autopilot/Pairing.h"
#include <algorithm>
#include <cmath>

namespace spritz::autopilot
{
namespace
{
constexpr double shortest = 16;                     // bars
}

double barsOf (const TrackAnalysis& a)
{
    if (a.bars > 0) return a.bars;
    return std::max (0.0, std::floor (a.grid.beatAt (a.audibleEnd > 0 ? a.audibleEnd : a.seconds) / 4));
}

bool isPlayable (const Track& t)
{
    return ! t.isMissing && t.analysis != nullptr && t.analysis->grid.isValid() && barsOf (*t.analysis) >= shortest;
}

library::Side sideAs (const Track& t, double tempoRatio, int semitones)
{
    library::Side side { t, t.title, t.artist, t.genre, 0, {} };
    if (t.analysis == nullptr) return side;
    if (t.analysis->grid.isValid()) side.bpm = t.analysis->grid.bpm() * tempoRatio;
    if (t.analysis->key) side.key = t.analysis->key->transposed (semitones);
    return side;
}

library::FitParts weighInSet (const library::Side& current, const library::Side& next)
{
    auto parts = library::weigh (current, next);
    if (parts.tempoIsKnown && parts.octave != 1 && std::abs (parts.stretch) > farthestStretch)
    {
        parts.octave = 1;
        parts.stretch = next.bpm / current.bpm - 1;
    }
    return parts;
}

double harmonyOf (const library::FitParts& p)
{
    return p.tempo * p.key * p.vocals * p.character;
}

double distanceOf (const library::FitParts& p)
{
    const double tempo = p.tempoIsKnown ? std::abs (std::log1p (p.stretch)) / std::log1p (farthestStretch) : 1.0;
    const double key = (1 - p.key) / 0.3;
    return std::hypot (tempo, key);
}
}
