#pragma once

#include "dsp/delay/FixedSincTable.h"
#include "dsp/sample/SampleReader.h"
#include <algorithm>
#include <bit>

/** Where grains get their sound from. Positions are frames counted from the start of the
    material. A source has

        Speed speedFor (double framesPerSample)         how to read at a speed
        StereoFrame read (double position, Speed)
        double limitStart (...), longestGrain (...), samplesLeft (...)      see LiveRecording */
namespace spritz::dsp
{
/** The last seconds of what was played into it. Positions count every frame ever written. */
class LiveRecording
{
public:
    /** Allocates. A block may be written before the grains that sound during it are read. */
    void prepare (int framesToKeep, int maxBlockSize)
    {
        narrow = &FixedSincTable<8>::shared();
        wide = &FixedSincTable<maxTaps>::shared();
        kept = framesToKeep;
        const auto size = std::bit_ceil ((std::size_t) (framesToKeep + maxBlockSize + 2 * reach + fade));
        mask = (std::int64_t) size - 1;

        for (auto& channel : data)
            channel.resize (size + maxTaps);

        reset();
    }

    void reset()
    {
        for (auto& channel : data)
            std::fill (channel.begin(), channel.end(), 0.0f);

        count = 0;
    }

    /** Leave this out to freeze the recording. */
    void write (float left, float right)
    {
        const auto index = (std::size_t) (count++ & mask);
        store (0, index, left);
        store (1, index, right);
    }

    void write (const float* left, const float* right, int numSamples)
    {
        for (int n = 0; n < numSamples; ++n)
            write (left[n], right[n]);
    }

    /** One past the newest frame. */
    std::int64_t written() const                        { return count; }

    /** One that is still kept, as it was written. */
    StereoFrame frame (std::int64_t position) const
    {
        const auto index = (std::size_t) (position & mask);
        return { data[0][index], data[1][index] };
    }

    using Speed = int;
    Speed speedFor (double framesPerSample) const       { return wide->cutoffFor (framesPerSample); }

    /** The position must be within limitStart(). Between two frames this dulls the top octave a
        little, unless the grain runs faster than the recording and needs the longer kernels. */
    StereoFrame read (double position, Speed cutoff) const
    {
        return cutoff == 0 ? readWith (*narrow, position, cutoff) : readWith (*wide, position, cutoff);
    }

    /** The same with the longer kernels at any speed, for sound that goes round a loop. */
    StereoFrame readFinely (double position, Speed cutoff) const    { return readWith (*wide, position, cutoff); }

    /** Moves the start of a grain as little as needed, so that it never reads what hasn't been
        played yet or what has been overwritten. The grain begins `samplesAgo` before the end of
        what is written, moves by `speed` for `length` samples, and meanwhile the recording
        grows by `growth` frames for each sample: 1, or 0 while it is frozen. */
    double limitStart (double position, double speed, double growth, double length, int samplesAgo) const
    {
        const double now = (double) count - growth * samplesAgo, closing = (speed - growth) * length;
        const double newest = now - reach - std::max (0.0, closing);
        const double oldest = now - kept + std::max (0.0, -closing);
        return std::min (newest, std::max (oldest, position));
    }

    /** The longest grain, in samples, that fits into the recording at a speed. */
    double longestGrain (double speed, double growth) const
    {
        return (kept - reach) / std::max (1.0e-9, std::abs (speed - growth));
    }

    /** How many samples from now a grain at this position can still be read, if it isn't stopped by its length. */
    double samplesLeft (double position, double speed, double growth, int samplesAgo) const
    {
        const double now = (double) count - growth * samplesAgo;
        return speed > growth ? (now - reach - position) / (speed - growth)
                              : (position - (now - kept - fade)) / std::max (1.0e-9, growth - speed);
    }

    /** Frames that a position must stay behind the newest one. */
    static constexpr int reach = 8;

    /** Frames that live grains keep free on both sides, to fade in when the recording is frozen or goes on. */
    static constexpr int fade = 256;

private:
    static constexpr int maxTaps = 16;

    void store (std::size_t channel, std::size_t index, float x)
    {
        // The start is repeated after the end, so that any kernel reads one contiguous run.
        data[channel][index] = x;

        if (index < maxTaps)
            data[channel][index + (std::size_t) mask + 1] = x;
    }

    template <int numTaps>
    StereoFrame readWith (const FixedSincTable<numTaps>& table, double position, Speed cutoff) const
    {
        auto before = (std::int64_t) position;          // rounds toward zero, and std::floor would be a slow call

        if ((double) before > position)
            --before;

        const double fraction = position - (double) before;

        if (fraction == 0.0 && cutoff == 0)
            return frame (before);

        constexpr int older = numTaps / 2 - 1;
        const auto first = (std::size_t) ((before - older) & mask);
        const auto [left, right] = table.read (data[0].data() + first + older, data[1].data() + first + older, fraction, cutoff);
        return { left, right };
    }

    const FixedSincTable<8>* narrow = nullptr;
    const FixedSincTable<maxTaps>* wide = nullptr;
    std::array<std::vector<float>, 2> data;
    std::int64_t mask = 0, count = 0;
    int kept = 0;
};

/** A sample that was loaded. Outside its ends there is silence. */
class RecordedSample
{
public:
    explicit RecordedSample (const SampleBuffer& buffer) : reader (buffer) {}

    using Speed = SampleReader::Speed;
    Speed speedFor (double framesPerSample) const       { return Speed::from (std::abs (framesPerSample)); }
    StereoFrame read (double position, const Speed& speed) const                { return reader.readSource (position, speed); }
    double limitStart (double position, double, double, double, int) const      { return position; }
    double longestGrain (double, double) const          { return 1.0e9; }
    double samplesLeft (double, double, double, int) const                      { return 1.0e9; }

private:
    SampleReader reader;
};
}
