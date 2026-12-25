#pragma once

#include "analysis/key/KeyModel.h"

namespace spritz::analysis
{
/** The notes of a track compared with what belongs to each key. */
struct ScaleMatch
{
    std::array<double, 24> scores {};           // as in KeyOdds; about 1.4 for music that is clearly in the key
    double clarity = 0;                         // how much notes stand out from the quarter tones: 0 for drums, over 0.02 for most music
    double tuningCents = 0;                     // from that of the spectrum, to about 7 cents

    static ScaleMatch of (const NoteSpectrum&);
};
}
