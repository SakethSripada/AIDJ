#pragma once

#include "dsp/delay/FixedSincTable.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace spritz::devices
{
/** Carries stereo sound from one sound card to another. Each has a clock of its own, and even two that say
    48000 differ by some samples a second, so the reader stretches the sound by as much as they differ.

    How far the writer has come is estimated from the time as well as from what has arrived. Otherwise the
    steps of its blocks would look like a clock that runs fast and slow. */
class ClockBridge
{
public:
    /** Before either side starts. Allocates. */
    void prepare (double writeRate, int writeBlock, double readRate, int readBlock);

    /** The first card's thread. Times are of one clock, in nanoseconds. */
    void write (const float* left, const float* right, int frames, std::uint64_t now) noexcept;
    /** The second card's thread. Silent until enough has arrived, and again after an interruption. */
    void read (float* left, float* right, int frames, std::uint64_t now) noexcept;

    /** From write to read, in seconds. */
    double delay() const                        { return target / writeRate; }
    /** By how much the second clock was found to differ, in parts per million. Any thread. */
    double drift() const                        { return measuredDrift.load (std::memory_order_relaxed); }
    /** How often the sound had to start again. Any thread. */
    int interruptions() const                   { return numInterruptions.load (std::memory_order_relaxed); }

private:
    static constexpr int numTaps = 32;
    using Table = dsp::FixedSincTable<numTaps>;

    /** The most that the speed is changed, which is far more than clocks differ and too little to be heard. */
    static constexpr double mostCorrection = 0.002;

    struct Arrived { std::int64_t frames; std::uint64_t at; };
    bool arrived (Arrived&) const noexcept;

    const Table* table = nullptr;
    std::array<std::vector<float>, 2> ring;     // its beginning is repeated after its end, for the kernel
    std::int64_t mask = 0;
    double writeRate = 48000, readRate = 48000, target = 0;
    int cutoff = 0, writeBlock = 0;

    // Written by the writer. An odd count means that the two values are just changing.
    std::atomic<std::uint32_t> changes { 0 };
    std::atomic<std::int64_t> framesWritten { 0 };
    std::atomic<std::uint64_t> writtenAt { 0 };

    // The reader's.
    double position = 0, integral = 0, error = 0;
    double startsAt = 0;                        // so many frames must have arrived
    float gain = 0;
    bool isFlowing = false;
    std::atomic<double> measuredDrift { 0 };
    std::atomic<int> numInterruptions { 0 };
};
}
