#pragma once

#include "dsp/delay/SincDelayLine.h"
#include "dsp/filter/DcBlocker.h"
#include "engine/mixer/fx/Insert.h"
#include "engine/mixer/fx/LowKeeper.h"

namespace spritz::engine::mix
{
/** The sound and a copy of it that comes 0.4 to 8 ms later, moving in time with the set. Both sides move
    together, so that nothing is lost where a club plays in mono. */
class Flanger final : public Insert
{
public:
    enum Setting { period, depth, feedback };

    explicit Flanger (double sampleRate);
    void reset() override;
    void process (StereoBlock&, const FxInput&) override;

private:
    double delayAt (double beat, double periodBeats, double depth) const;

    double sampleRate, delay = 0;
    bool isFresh = true;
    std::array<dsp::SincDelayLine, 2> lines;
    std::array<dsp::DcBlocker<double>, 2> blockers;
    LowKeeper lows;
};
}
