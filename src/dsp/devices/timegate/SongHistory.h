#pragma once

#include "dsp/delay/FixedSincTable.h"
#include <cstdint>
#include <optional>
#include <vector>

namespace spritz::dsp::timegate
{
/** The last 48 seconds of input, found by position in the song.

    Sound is looked up by the beat it belongs to rather than by how long ago it arrived. That
    is what makes the device repeatable: after a loop or a seek, a beat that has been played
    before is still found, and a change of tempo doesn't shift anything. */
class SongHistory
{
public:
    /** Eight bars at 40 BPM. */
    static constexpr double secondsKept = 48.0;

    void prepare (double sampleRate);
    void clear();

    /** Playback has stopped. What was heard so far no longer counts, because the song may be
        edited before it starts again. */
    void forgetSong();

    /** Call before pushing a block that starts at `beat`. Returns true if the song has jumped
        there rather than arrived there. */
    bool moveTo (double beat, double beatsPerSample, int numSamples);

    void push (float left, float right);

    std::int64_t newest() const         { return written - 1; }

    /** The song position of the newest sample. */
    double beat() const                 { return beatAt (knot (numKnots - 1), newest()); }

    struct Place
    {
        double index = 0;               // samples since the history began
        std::int64_t runStart = 0;      // the first sample that belongs with this one
    };

    /** The recording a reader is on already. */
    struct Current
    {
        std::int64_t runStart = -1;
        bool mayMoveOn = true;          // to a newer recording
    };

    /** Finds the latest recording of a song position with `required` samples before it. One
        with less than `preferred` is used only if there is no other, or to stay on it. */
    std::optional<Place> find (double beat, double preferred, double required, Current) const;

    /** Where the recording now being made began. */
    std::int64_t currentRunStart() const    { return runs[(std::size_t) ((numRuns - 1) % maxRuns)].firstIndex; }

    struct Frame { float left = 0, right = 0; };

    /** Reads between samples, at up to four times normal speed without aliasing. Close to
        either end of a recording it uses fewer samples instead of adding latency. */
    Frame read (Place, double speed) const;

    Frame newestFrame() const
    {
        const auto position = (writePosition == 0 ? (std::size_t) capacity : writePosition) - 1;
        return { left[position], right[position] };
    }

private:
    /** The song position moves in straight lines between knots; there is one for every change
        of tempo. */
    struct Knot
    {
        std::int64_t index = 0;
        double beat = 0, beatsPerSample = 1;
    };

    /** A stretch of continuous playback. */
    struct Run
    {
        std::int64_t firstIndex = 0, endIndex = 0, firstKnot = 0, endKnot = 0;
    };

    static constexpr int guard = 32;                            // samples in the longest kernel
    static constexpr std::int64_t maxKnots = 1 << 16, maxRuns = 64;

    static double beatAt (const Knot& k, std::int64_t index)    { return k.beat + (double) (index - k.index) * k.beatsPerSample; }
    const Knot& knot (std::int64_t number) const                { return knots[(std::size_t) (number % maxKnots)]; }
    void addKnot (Knot);
    void startRun (double beat, double beatsPerSample);
    std::int64_t oldest() const                                 { return written - capacity + guard; }
    Frame frame (std::int64_t index) const;

    template <int numTaps>
    Frame interpolate (const FixedSincTable<numTaps>&, std::int64_t center, double fraction, double speed) const;

    // Both channels are kept twice at the start and end, so a kernel never has to wrap.
    std::vector<float> left, right;
    std::int64_t capacity = 0, written = 0;
    std::size_t writePosition = 0;      // written % capacity
    int previousBlock = 0;

    std::vector<Knot> knots;
    std::vector<Run> runs;
    std::int64_t numKnots = 0, numRuns = 0, firstUsableRun = 0;
};
}
