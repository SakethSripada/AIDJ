#pragma once

#include "SampleBuffer.h"
#include "dsp/delay/SincTable.h"

namespace spritz::dsp
{
struct StereoFrame
{
    float left = 0, right = 0;
};

/** Which part of a sample plays, and how it repeats.

    Everything is in playback order: when reversed, frame 0 is the last frame of the audio.
    Playing always moves forward through this order, so nothing that uses a region needs
    to know about direction. */
struct SampleRegion
{
    enum class Loop : std::uint8_t { off, forward, pingPong };

    std::int64_t numFrames = 0;                         // in the whole sample
    std::int64_t begin = 0, end = 0;                    // end is one past the last frame
    std::int64_t loopStart = 0, loopEnd = 0;
    std::int64_t crossfade = 0;                         // forward loops only
    Loop loop = Loop::off;
    bool reverse = false;
    float similarity = 0;                               // of the two crossfaded parts, -0.5 to 1

    /** Takes fractions of the sample from 0 to 1 and returns a region that is safe to play:
        ordered, at least one frame long, with a crossfade that has material on both sides. */
    static SampleRegion make (const SampleBuffer&, Loop, bool reverse, double begin, double end,
                              double loopStart, double loopEnd, double crossfadeFrames);

    std::int64_t loopLength() const                 { return loopEnd - loopStart; }

    /** Frames until playback repeats, which for ping-pong is there and back. */
    std::int64_t period() const                     { return loop == Loop::pingPong ? 2 * (loopLength() - 1) : loopLength(); }

    /** Where playback jumps back by one period. */
    std::int64_t wrapPoint() const                  { return loopStart + (loop == Loop::pingPong ? period() : loopLength()); }

    /** The frame in the audio for a playback position. Handles the way back of a ping-pong loop. */
    double toSource (double position) const
    {
        if (loop == Loop::pingPong && position > (double) (loopEnd - 1))
            position = 2.0 * (double) (loopEnd - 1) - position;

        return reverse ? (double) (numFrames - 1) - position : position;
    }

    bool operator== (const SampleRegion&) const = default;
};

/** Reads a sample at any position and speed with band-limited interpolation. */
class SampleReader
{
public:
    /** The octave copy and kernel that suit a playback speed. */
    struct Speed
    {
        int octave = 0, step = 0;
        double scale = 1;                               // from frames to frames of the octave copy
        double stretch = 1;                             // how much wider than at speed 1 the kernel is

        static Speed from (double framesPerSample);
    };

    explicit SampleReader (const SampleBuffer& b) : buffer (&b), table (&SincTable::shared()) {}

    /** Reads the audio as stored. */
    StereoFrame readSource (double sourceFrame, const Speed&) const;

    /** Reads what a region sounds like at a playback position, including across the ends of a
        loop. hasLooped tells whether the loop has come round at least once. */
    StereoFrame read (const SampleRegion&, double position, bool hasLooped, const Speed&) const;

private:
    StereoFrame readAcrossJoin (const SampleRegion&, double position, bool hasLooped, const Speed&) const;
    StereoFrame readCrossfade (const SampleRegion&, double position, const Speed&) const;

    const SampleBuffer* buffer;
    const SincTable* table;
};
}
