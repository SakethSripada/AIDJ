#pragma once

#include "engine/deck/TapeReader.h"

namespace spritz::engine
{
/** The buffers that voices read into. One set for the whole engine, since voices take turns. */
class Workspace
{
public:
    explicit Workspace (int frames);

    int frames() const                                  { return length; }
    const ChannelPointers& channels() const             { return pointers; }

private:
    std::vector<float> storage;
    ChannelPointers pointers {};
    int length;
};

/** Plays the tape like a turntable: at any rate, through a standstill and backward. It reads at the
    position itself, so it follows a hand at once. */
class VinylVoice
{
public:
    static constexpr double fastestRate = 8;

    /** How many frames of tape it needs at once at most. */
    static int longestRead();

    /** Builds the shared tables, which takes some milliseconds. */
    static void prepare();

    /** Writes one quantum. False if sound was missing. */
    bool render (const Course&, const PcmAsset&, TapeReader&, const Workspace&, const ChannelPointers& out) noexcept;

private:
    int lastBank = -1;                                  // the filter of the quantum before, -1 at the start
    float level = 1;
};
}
