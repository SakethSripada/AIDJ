#include "engine/deck/StretchVoice.h"
#include <algorithm>
#include <cmath>

namespace aidj::engine
{
Frame StretchVoice::warmUp (const Stretcher& s)
{
    return ((Frame) s.outputLatency() + quantum - 1) / quantum * quantum;
}

bool StretchVoice::start (int channels, Frame clock, Frame audibleAt) noexcept
{
    stop();
    stretcher = pool->borrow (channels);
    if (stretcher == nullptr) return false;

    for (std::size_t c = 0; c < pointers.size(); ++c)
        pointers[c] = storage.data() + c * (std::size_t) quantum;

    startTime = std::max (clock, audibleAt / quantum * quantum) - warmUp (*stretcher);
    time = startTime;
    hasBegun = hasSound = false;
    return true;
}

void StretchVoice::stop() noexcept
{
    pool->giveBack (stretcher);
    stretcher = nullptr;
}

void StretchVoice::render (const Course& course, const PcmAsset& asset, TapeReader& reader, const Workspace& work, Frame clock,
                           float semitones, int& spareSteps) noexcept
{
    hasSound = false;
    if (! isRunning() || time > clock) return;

    stretcher->setSemitones (semitones);

    while (time < clock && spareSteps > 0)
    {
        step (course, asset, reader, work, (double) (time - clock));
        --spareSteps;
    }

    if (time == clock)
    {
        step (course, asset, reader, work, 0);
        hasSound = true;
    }
}

void StretchVoice::step (const Course& course, const PcmAsset& asset, TapeReader& reader, const Workspace& work, double ahead) noexcept
{
    const int inputLatency = stretcher->inputLatency(), outputLatency = stretcher->outputLatency();
    const auto wanted = [&] (double when) { return (Frame) std::llround (course.tapeAt (when + outputLatency)) + inputLatency; };

    if (! hasBegun)
    {
        const int history = std::min (stretcher->historyLength(), work.frames());
        fed = wanted (ahead);
        reader.read (course, asset, fed - history, history, work.channels());
        stretcher->begin (work.channels().data(), history, std::max (0.01, (double) (wanted (ahead + quantum) - fed) / quantum));
        hasBegun = true;
    }

    // Always counted from the position itself, so rounding never adds up.
    const auto count = (int) std::clamp<Frame> (wanted (ahead + quantum) - fed, 0, work.frames());
    reader.read (course, asset, fed, count, work.channels());
    stretcher->process (work.channels().data(), count, pointers.data(), quantum);
    fed += count;
    time += quantum;
}
}
