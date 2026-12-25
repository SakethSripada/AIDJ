#include "dsp/devices/timegate/SongHistory.h"
#include <algorithm>
#include <cmath>

namespace spritz::dsp::timegate
{
namespace
{
/** Hosts work out positions in different ways, and the results differ in the last digits.
    This is a few thousandths of a sample at any usable tempo. */
constexpr double beatTolerance = 1.0e-7;
}

void SongHistory::prepare (double sampleRate)
{
    capacity = (std::int64_t) std::ceil (secondsKept * sampleRate) + guard;
    left.assign ((std::size_t) (capacity + guard), 0.0f);
    right.assign ((std::size_t) (capacity + guard), 0.0f);
    knots.assign ((std::size_t) maxKnots, {});
    runs.assign ((std::size_t) maxRuns, {});
    FixedSincTable<32>::shared();
    FixedSincTable<16>::shared();
    FixedSincTable<8>::shared();
    clear();
}

/** Old samples stay in memory, but nothing refers to them any more. */
void SongHistory::clear()
{
    written = capacity;
    writePosition = 0;
    numKnots = numRuns = firstUsableRun = 0;
    previousBlock = 0;
}

void SongHistory::forgetSong()      { firstUsableRun = numRuns; }

void SongHistory::addKnot (Knot k)
{
    knots[(std::size_t) (numKnots % maxKnots)] = k;
    ++numKnots;
}

void SongHistory::startRun (double beat, double beatsPerSample)
{
    addKnot ({ written, beat, beatsPerSample });
    runs[(std::size_t) (numRuns % maxRuns)] = { written, written, numKnots - 1, numKnots };
    ++numRuns;
}

bool SongHistory::moveTo (double beat, double beatsPerSample, int numSamples)
{
    if (numRuns == firstUsableRun)
    {
        startRun (beat, beatsPerSample);
        previousBlock = numSamples;
        return true;
    }

    // While the tempo ramps, the position at the end of a block isn't quite where the tempo at
    // its start pointed, so allow for a little drift before calling it a jump.
    const auto& last = knot (numKnots - 1);
    const double expected = beatAt (last, written);
    const double drift = std::abs (beat - expected) / beatsPerSample;

    if (drift > std::max (4.0, 0.01 * previousBlock))
    {
        startRun (beat, beatsPerSample);
        previousBlock = numSamples;
        return true;
    }

    previousBlock = numSamples;

    if (numSamples == 0)
        return false;

    // Where the host says this block ends is where it has to end. Any drift is spread over the
    // block, because a step in position would be a step in every sound read by position.
    const double end = beat + numSamples * beatsPerSample;

    if (std::abs (beatAt (last, written + numSamples) - end) > beatTolerance)
    {
        if (std::abs (beat - expected) <= beatTolerance)
            addKnot ({ written, beat, beatsPerSample });
        else
            addKnot ({ written, expected, std::clamp ((end - expected) / numSamples, 0.5 * beatsPerSample, 2.0 * beatsPerSample) });

        runs[(std::size_t) ((numRuns - 1) % maxRuns)].endKnot = numKnots;
    }

    return false;
}

void SongHistory::push (float l, float r)
{
    const auto position = writePosition;
    writePosition = writePosition + 1 == (std::size_t) capacity ? 0 : writePosition + 1;
    left[position] = l;
    right[position] = r;

    if (position < (std::size_t) guard)
    {
        left[position + (std::size_t) capacity] = l;
        right[position + (std::size_t) capacity] = r;
    }

    ++written;

    if (numRuns > firstUsableRun)
        runs[(std::size_t) ((numRuns - 1) % maxRuns)].endIndex = written;
}

std::optional<SongHistory::Place> SongHistory::find (double beat, double preferred, double required, Current current) const
{
    std::optional<Place> fallback;

    for (auto r = numRuns - 1; r >= std::max (firstUsableRun, numRuns - maxRuns); --r)
    {
        const auto& run = runs[(std::size_t) (r % maxRuns)];

        // Older runs are older still.
        if (run.endIndex <= oldest() || run.firstKnot < numKnots - maxKnots)
            break;

        if (beat < knot (run.firstKnot).beat - beatTolerance || beat > beatAt (knot (run.endKnot - 1), run.endIndex - 1) + beatTolerance)
            continue;

        // The last knot that isn't after the position.
        auto low = run.firstKnot, high = run.endKnot;

        while (high - low > 1)
        {
            const auto middle = (low + high) / 2;
            (knot (middle).beat <= beat ? low : high) = middle;
        }

        const auto& k = knot (low);
        const double index = std::clamp ((double) k.index + (beat - k.beat) / k.beatsPerSample, (double) run.firstIndex, (double) (run.endIndex - 1));
        const double before = index - (double) run.firstIndex;

        if (index < (double) (oldest() + guard) || before < required)
            continue;

        if (run.firstIndex == current.runStart || (current.mayMoveOn && before >= preferred))
            return Place { index, run.firstIndex };

        if (! fallback)
            fallback = Place { index, run.firstIndex };
    }

    return fallback;
}

SongHistory::Frame SongHistory::frame (std::int64_t index) const
{
    const auto position = (std::size_t) (index % capacity);
    return { left[position], right[position] };
}

template <int numTaps>
SongHistory::Frame SongHistory::interpolate (const FixedSincTable<numTaps>& table, std::int64_t center, double fraction, double speed) const
{
    alignas (32) float kernel[numTaps];
    table.kernelAt (fraction, table.cutoffFor (speed), kernel);
    const auto start = (std::size_t) ((center - numTaps / 2 + 1) % capacity);
    return { table.dot (left.data() + start, kernel), table.dot (right.data() + start, kernel) };
}

SongHistory::Frame SongHistory::read (Place place, double speed) const
{
    const auto center = (std::int64_t) place.index;
    const double fraction = place.index - (double) center;

    if (std::abs (speed) < 1.03)
    {
        if (fraction < 1.0e-5)
            return frame (center);

        if (fraction > 1.0 - 1.0e-5)
            return frame (center + 1);
    }

    // How far a kernel can reach to both sides.
    const auto reach = std::min (newest() - center, center - place.runStart + 1);

    if (reach >= 16)
        return interpolate (FixedSincTable<32>::shared(), center, fraction, speed);

    if (reach >= 8)
        return interpolate (FixedSincTable<16>::shared(), center, fraction, speed);

    if (reach >= 4)
        return interpolate (FixedSincTable<8>::shared(), center, fraction, speed);

    const auto a = frame (center), b = frame (std::min (center + 1, newest()));
    const auto t = (float) fraction;
    return { a.left + t * (b.left - a.left), a.right + t * (b.right - a.right) };
}
}
