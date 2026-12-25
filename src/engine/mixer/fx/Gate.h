#pragma once

#include "engine/mixer/fx/Insert.h"

namespace spritz::engine::mix
{
/** Opens and shuts in a pattern of sixteen steps that hangs on the beat of the set, not on when it was
    switched on. It is fully open where a step begins, so that a kick there keeps its attack. */
class Gate final : public Insert
{
public:
    enum Setting { stepBeats, pattern, length };
    static constexpr int numPatterns = 6, numSteps = 16;

    explicit Gate (double sampleRate);
    void reset() override                       { opening = -1; }
    void process (StereoBlock&, const FxInput&) override;

private:
    double wanted (double beat, const FxInput&) const;

    double rise, fall;                          // the most that the gate opens or shuts in a frame
    double attackFrames;
    double opening = -1;                        // 0 shut, 1 open, less than 0 not known yet
};
}
