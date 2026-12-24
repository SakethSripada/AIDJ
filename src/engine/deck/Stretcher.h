#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace aidj::engine
{
/** Changes tempo and pitch independently of each other.

    It takes exactly as many frames as it is given and makes exactly as many as it is asked for, so
    whoever feeds it by position can't drift. All channels are treated together, which keeps the stems
    of a track in phase: their sum sounds like the stretched original. */
class Stretcher
{
public:
    Stretcher (int channels, double sampleRate, std::uint32_t seed);    // allocates everything
    ~Stretcher();

    int channels() const                                { return numChannels; }

    /** The input has to be this far ahead of the position that is heard... */
    int inputLatency() const;
    /** ...at the time that is this much later than the output. */
    int outputLatency() const;
    /** How much sound from before the first input it wants to know. */
    int historyLength() const;

    /** Forgets everything and starts after this sound. */
    void begin (const float* const* history, int frames, double rate) noexcept;
    void setSemitones (float) noexcept;
    void process (const float* const* input, int numInput, float* const* output, int numOutput) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    int numChannels;
    float semitones = 0;
};

/** The stretchers of an engine. Making one takes megabytes and milliseconds, so they are made ahead and
    lent to whoever plays with key lock. */
class StretcherPool
{
public:
    StretcherPool (int count, double sampleRate, std::uint32_t seed);

    /** Null if all are in use. */
    Stretcher* borrow (int channels) noexcept;
    void giveBack (Stretcher*) noexcept;

    /** All are alike, so that one can be asked for its latencies. */
    const Stretcher& example() const                    { return *all.front(); }

private:
    std::vector<std::unique_ptr<Stretcher>> all;
    std::vector<Stretcher*> available;
};
}
