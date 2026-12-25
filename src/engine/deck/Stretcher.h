#pragma once

#include "engine/deck/VinylVoice.h"
#include <memory>

namespace spritz::engine
{
/** Changes tempo and pitch independently of each other.

    It is told where the tape is at a time, not how fast it goes, so it can't drift. All channels are
    treated together, which keeps the stems of a track in phase: their sum sounds like the stretched
    original. */
class Stretcher
{
public:
    Stretcher (int channels, double sampleRate);        // allocates everything
    ~Stretcher();

    int channels() const                                { return numChannels; }

    /** How long it has to run before it can be heard, a multiple of a quantum. */
    Frame warmUp() const;
    /** How long a change of the course takes to be heard. */
    int controlDelay() const;
    /** How far ahead of what is heard it reads the tape. */
    int readAhead() const;
    /** The most that it reads at once. */
    int longestRead() const;

    /** Forgets everything. `time` counts the rendered frames. It works every few quanta, and `stagger`
        moves that by some frames. */
    void begin (Frame time, int stagger) noexcept;

    /** Makes the next quantum, which is heard `ahead` frames after the start of the one that the course
        is at. Returns how many grains that took: 0 or 1. */
    int process (const Course&, double ahead, float semitones, const PcmAsset&, TapeReader&, const Workspace&, const ChannelPointers& out) noexcept;

    /** Whether nothing was missing in the last quantum. */
    bool isWhole() const;
    /** Up to where the tape has been read. */
    Frame readUpTo() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    int numChannels;
};

/** The stretchers of an engine. Making one takes megabytes and milliseconds, so they are made ahead and
    lent to whoever plays with key lock. */
class StretcherPool
{
public:
    StretcherPool (int count, double sampleRate);

    /** Null if all are in use. */
    Stretcher* borrow (int channels) noexcept;
    void giveBack (Stretcher*) noexcept;

    /** All are alike, so that one can be asked for its delays. */
    const Stretcher& example() const                    { return *all.front(); }

private:
    std::vector<std::unique_ptr<Stretcher>> all;
    std::vector<Stretcher*> available;
};
}
