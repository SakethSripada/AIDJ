#pragma once

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <span>
#include <vector>

namespace spritz::dsp
{
/** Carries stereo audio from the audio thread to one display thread without locks.

    While nobody is watching, writing costs one atomic load. If the reader falls behind,
    new frames are dropped rather than overwriting what it is reading. */
class AudioTap
{
public:
    struct Frame
    {
        float left, right;
    };

    /** Not real-time safe. */
    void prepare (std::size_t minimumFrames)
    {
        frames.assign (std::bit_ceil (minimumFrames), {});
        written = 0;
        read = 0;
    }

    /** Display thread. Turning the tap on discards anything left from last time. */
    void setActive (bool shouldBeActive)
    {
        if (shouldBeActive && ! active)
            read.store (written.load (std::memory_order_acquire), std::memory_order_release);

        active = shouldBeActive;
    }

    /** Audio thread. */
    bool isActive() const                       { return active.load (std::memory_order_relaxed); }

    /** Audio thread. Returns false if there was no room, in which case nothing is written. */
    bool write (std::span<const Frame> source)
    {
        const auto start = written.load (std::memory_order_relaxed);

        if (start - read.load (std::memory_order_acquire) + source.size() > frames.size())
            return false;

        for (std::size_t i = 0; i < source.size(); ++i)
            frames[(start + i) & (frames.size() - 1)] = source[i];

        written.store (start + source.size(), std::memory_order_release);
        return true;
    }

    /** Display thread. Returns the number of frames copied. */
    std::size_t take (std::span<Frame> destination)
    {
        const auto start = read.load (std::memory_order_relaxed);
        const auto available = written.load (std::memory_order_acquire) - start;
        const auto count = std::min (available, destination.size());

        for (std::size_t i = 0; i < count; ++i)
            destination[i] = frames[(start + i) & (frames.size() - 1)];

        read.store (start + count, std::memory_order_release);
        return count;
    }

private:
    std::vector<Frame> frames;
    std::atomic<bool> active { false };
    alignas (64) std::atomic<std::size_t> written { 0 };
    alignas (64) std::atomic<std::size_t> read { 0 };
};
}
