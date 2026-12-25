#pragma once

#include "dsp/devices/timegate/SongHistory.h"
#include <array>

namespace spritz::dsp::timegate
{
/** Reads the history at a position that is handed in for every sample. When the position
    jumps, the old one plays on for a moment while it is faded out. */
class ReadHeads
{
public:
    struct Target
    {
        SongHistory::Place place;
        double speed = 1;               // samples of history per sample of output
        double beat = 0, nextBeat = 0;  // the song position being read, now and one sample on
        bool isLive = true;             // the incoming sound itself

        /** Identifies the stretch of curve this position came from. Positions are only
            compared, and jumps only looked for, where it changes. */
        struct Source
        {
            double window = 0;
            int piece = 0, version = 0;
            bool operator== (const Source&) const = default;
        } source;
    };

    enum class Entry
    {
        fadeIn,
        atOnce          // for the start of playback, where a fade would blunt the first hit
    };

    void reset();

    /** The recording to go on with if the next position to read is `beat`. Moving to a newer
        one of the same beats is only inaudible while no other fade is under way. */
    SongHistory::Current recordingFor (double beat) const;

    /** Call once per sample, after pushing to the history. */
    SongHistory::Frame next (const SongHistory&, const Target&, Entry, int fadeSamples);

private:
    struct Head
    {
        Target target;
        float gain = 1;                 // the level when the fade out began
        int position = 0, length = 0;   // of the current fade
        bool equalPower = false;

        // Set while fading out a recording of the same beats that are being faded in: it then
        // stays this many samples from the new position instead of going its own way.
        std::optional<double> distance;
    };

    bool continuesAt (double beat) const;
    static float progress (const Head&);
    static float rising (const Head&);
    static float falling (const Head&);
    static SongHistory::Frame read (const SongHistory&, const Target&);
    void release (Head, int fadeSamples, bool equalPower);
    void advance (Head&, const SongHistory&) const;

    Head current;
    std::array<Head, 4> leaving;        // unused ones have a length of 0
};
}
