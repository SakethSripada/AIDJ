#include "engine/deck/StretchVoice.h"
#include <algorithm>

namespace spritz::engine
{
bool StretchVoice::start (int channels, Frame clock, Frame audibleAt) noexcept
{
    stop();
    stretcher = pool->borrow (channels);
    if (stretcher == nullptr) return false;

    for (std::size_t c = 0; c < pointers.size(); ++c)
        pointers[c] = storage.data() + c * (std::size_t) quantum;

    time = std::max (clock, audibleAt / quantum * quantum) - stretcher->warmUp();
    stretcher->begin (time, stagger);
    hasSound = false;
    return true;
}

void StretchVoice::stop() noexcept
{
    pool->giveBack (stretcher);
    stretcher = nullptr;
}

void StretchVoice::render (const Course& course, const PcmAsset& asset, TapeReader& reader, const Workspace& work, Frame clock,
                           float semitones, int& spareGrains) noexcept
{
    hasSound = false;
    if (! isRunning() || time > clock) return;

    const auto step = [&]
    {
        const int made = stretcher->process (course, (double) (time - clock), semitones, asset, reader, work, pointers);
        time += quantum;
        return made;
    };

    while (time < clock && spareGrains > 0) spareGrains -= step();

    if (time == clock)
    {
        step();
        hasSound = true;
    }
}
}
