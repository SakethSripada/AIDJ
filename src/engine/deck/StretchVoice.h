#pragma once

#include "engine/CompiledPlan.h"
#include "engine/deck/Stretcher.h"
#include "engine/deck/VinylVoice.h"

namespace spritz::engine
{
/** Plays the tape with a pitch of its own, at the position that the course has when the sound comes out.

    A stretcher needs a while to fill up. The voice starts so much earlier, at a time that has passed if
    it has to be, and then makes several quanta at once until it has caught up. */
class StretchVoice
{
public:
    StretchVoice (StretcherPool& p, int deck) : pool (&p), stagger (deck * quantum) {}
    ~StretchVoice()                                     { stop(); }
    StretchVoice (const StretchVoice&) = delete;
    StretchVoice& operator= (const StretchVoice&) = delete;

    /** `clock` counts rendered frames. The voice can be heard from `audibleAt` on, if it isn't too soon
        for that. False if no stretcher is free. */
    bool start (int channels, Frame clock, Frame audibleAt) noexcept;
    void stop() noexcept;

    bool isRunning() const                              { return stretcher != nullptr; }
    bool isReady() const                                { return isRunning() && hasSound && stretcher->isWhole(); }

    /** Up to where the tape has been read. */
    Frame readUpTo() const                              { return stretcher->readUpTo(); }

    /** Makes the quantum that starts at `clock`, and before it as many earlier ones as `spareGrains` still
        allows. Afterwards isReady() tells whether output() can be used. */
    void render (const Course&, const PcmAsset&, TapeReader&, const Workspace&, Frame clock, float semitones, int& spareGrains) noexcept;

    const ChannelPointers& output() const               { return pointers; }

private:
    StretcherPool* pool;
    int stagger;                                        // so that not all decks work in the same quantum
    Stretcher* stretcher = nullptr;
    Frame time = 0;                                     // of the next quantum, in rendered frames
    bool hasSound = false;

    std::vector<float> storage = std::vector<float> ((std::size_t) (maxChannels * quantum));
    ChannelPointers pointers {};
};
}
