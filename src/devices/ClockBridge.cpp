#include "ClockBridge.h"
#include <algorithm>
#include <bit>
#include <cmath>

namespace spritz::devices
{
void ClockBridge::prepare (double w, int wBlock, double r, int rBlock)
{
    table = &Table::shared();
    writeRate = w;
    readRate = r;
    writeBlock = wBlock;
    cutoff = table->cutoffFor (w / r);

    // A block of each side, the kernel, and some time in case either thread is late.
    const double readAhead = rBlock * w / r;
    target = wBlock + readAhead + numTaps + 0.004 * w;

    const auto size = std::bit_ceil ((std::size_t) (2.0 * target + 2.0 * wBlock + 0.1 * w));
    for (auto& channel : ring) channel.assign (size + 2 * numTaps, 0.0f);
    mask = (std::int64_t) size - 1;

    changes = 0;
    framesWritten = 0;
    writtenAt = 0;
    position = integral = error = 0;
    startsAt = target + wBlock;
    gain = 0;
    isFlowing = false;
    measuredDrift = 0;
    numInterruptions = 0;
}

void ClockBridge::write (const float* left, const float* right, int frames, std::uint64_t now) noexcept
{
    const auto start = framesWritten.load (std::memory_order_relaxed);
    const std::array<const float*, 2> source { left, right };

    for (std::size_t c = 0; c < 2; ++c)
        for (int i = 0; i < frames; ++i)
        {
            const auto index = (std::size_t) ((start + i) & mask);
            ring[c][index] = source[c][i];
            if (index < 2 * numTaps) ring[c][(std::size_t) mask + 1 + index] = source[c][i];
        }

    const auto change = changes.load (std::memory_order_relaxed);
    changes.store (change + 1, std::memory_order_relaxed);
    std::atomic_thread_fence (std::memory_order_release);
    framesWritten.store (start + frames, std::memory_order_relaxed);
    writtenAt.store (now, std::memory_order_relaxed);
    changes.store (change + 2, std::memory_order_release);
}

/** Fails if the writer was in the middle of it, which the next block makes good. */
bool ClockBridge::arrived (Arrived& result) const noexcept
{
    const auto before = changes.load (std::memory_order_acquire);
    result = { framesWritten.load (std::memory_order_relaxed), writtenAt.load (std::memory_order_relaxed) };
    std::atomic_thread_fence (std::memory_order_acquire);
    return (before & 1u) == 0 && changes.load (std::memory_order_relaxed) == before;
}

void ClockBridge::read (float* left, float* right, int frames, std::uint64_t now) noexcept
{
    Arrived latest {};
    const bool isKnown = arrived (latest);
    const double speed = writeRate / readRate;

    const auto silence = [&]
    {
        std::fill_n (left, frames, 0.0f);
        std::fill_n (right, frames, 0.0f);
    };

    if (! isFlowing)
    {
        if (! isKnown || (double) latest.frames < startsAt) return silence();
        position = (double) latest.frames - target;
        gain = 0;
        error = 0;
        isFlowing = true;
    }

    int playable = frames;
    if (isKnown)
    {
        const double needed = frames * speed * (1.0 + mostCorrection) + numTaps;
        const double here = (double) latest.frames - position;

        // Too little is there, or so much that it is being overwritten. It goes on with sound that hasn't been
        // heard, or what was left over would be repeated for as long as nothing comes.
        const bool isOverrun = here > (double) (mask + 1 - 2 * writeBlock);
        if (here < needed || isOverrun)
        {
            isFlowing = false;
            startsAt = (double) latest.frames + target;
            numInterruptions.fetch_add (1, std::memory_order_relaxed);
            if (isOverrun) return silence();
            playable = std::clamp ((int) ((here - numTaps) / (speed * (1.0 + mostCorrection))), 0, frames);
        }

        // Between two blocks the writer's clock goes on, by no more than a block.
        const double since = now > latest.at ? (double) (now - latest.at) * 1.0e-9 * writeRate : 0.0;
        const double wanted = target - writeBlock * 0.5;
        const double measured = here + std::min (since, (double) writeBlock) - writeBlock - wanted;

        // Settles in about 10 seconds. Slow, because threads don't wake at exact times.
        const double seconds = frames / readRate;
        error += (measured - error) * std::min (1.0, seconds * 2.0);
        integral = std::clamp (integral + error * seconds * 0.04 / writeRate, -mostCorrection, mostCorrection);
        measuredDrift.store (integral * 1.0e6, std::memory_order_relaxed);
    }

    const double correction = std::clamp (integral + error * 0.4 / writeRate, -mostCorrection, mostCorrection);
    const double step = speed * (1.0 + correction);
    // The last sound before an interruption fades out over all that is left of it.
    const float change = isFlowing ? (float) (1.0 / (0.02 * readRate)) : -gain / (float) std::max (1, playable);
    std::fill (left + playable, left + frames, 0.0f);
    std::fill (right + playable, right + frames, 0.0f);

    for (int i = 0; i < playable; ++i)
    {
        const auto whole = (std::int64_t) std::floor (position);
        const auto start = (std::size_t) ((whole - numTaps / 2 + 1) & mask);
        const auto sample = table->read (ring[0].data() + start + numTaps / 2 - 1, ring[1].data() + start + numTaps / 2 - 1,
                                         position - (double) whole, cutoff);
        gain = std::clamp (gain + change, 0.0f, 1.0f);
        left[i] = sample[0] * gain;
        right[i] = sample[1] * gain;
        position += step;
    }
}
}
