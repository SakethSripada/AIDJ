#pragma once

#include "dsp/delay/LaneBlock.h"
#include "dsp/nonlinear/LoopSaturator.h"
#include "engine/mixer/fx/Insert.h"
#include "engine/mixer/fx/Tail.h"

namespace spritz::engine::mix
{
/** Repeats in time with the set. A change of the tempo is followed exactly; a change of the time fades
    from one to the other, without bending the pitch. */
class Echo
{
public:
    enum Setting { time, feedback, tone };

    explicit Echo (double sampleRate);

    bool isRinging() const                      { return isRunning; }

    /** Adds the repeats to `output`. The amount has been applied to the input already. */
    void process (const StereoBlock& input, StereoBlock& output, const FxInput&);

    /** While it isn't ringing: clears the memory bit by bit. */
    void rest()
    {
        if (! clearing.isDone())
            clearing.step ([this] (auto&& clear) { for (auto& l : lines) clear (l); });
    }

    void reset();

private:
    struct Tap
    {
        double beats = 0;
        double before = 0, frames = 0;          // the delay at the start and the end of the quantum

        double at (int n) const                 { return before + (frames - before) * (n + 1) / quantum; }
    };

    void start (const FxInput&);
    void aim (const FxInput&);

    /** One-pole filters in the loop: every repeat is a little further away than the last. */
    struct Filter
    {
        dsp::Double2 low {}, high {};
    };

    double sampleRate;
    std::array<dsp::SincDelayLine, 2> lines;
    std::array<dsp::LoopSaturator, 2> saturators;
    dsp::GradualClear clearing;
    Tap current, next;
    Fade change;
    Filter filter;
    TailWatch tail;
    bool isRunning = false, isChanging = false;
};
}
