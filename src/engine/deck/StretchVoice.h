#pragma once

#include "engine/CompiledPlan.h"
#include "engine/deck/Stretcher.h"
#include "engine/deck/VinylVoice.h"

namespace aidj::engine
{
/** Plays the tape with a pitch of its own, at the position that the course has when the sound comes out.

    A stretcher needs a while to fill up. The voice starts so much earlier, at a time that has passed if
    it has to be, and then makes several quanta at once until it has caught up. */
class StretchVoice
{
public:
    explicit StretchVoice (StretcherPool& p) : pool (&p) {}
    ~StretchVoice()                                     { stop(); }
    StretchVoice (const StretchVoice&) = delete;
    StretchVoice& operator= (const StretchVoice&) = delete;

    /** How long it plays before it can be heard, a multiple of a quantum. */
    static Frame warmUp (const Stretcher&);

    /** `clock` counts rendered frames. The voice can be heard from `audibleAt` on, if it isn't too soon
        for that. False if no stretcher is free. */
    bool start (int channels, Frame clock, Frame audibleAt) noexcept;
    void stop() noexcept;

    bool isRunning() const                              { return stretcher != nullptr; }
    bool isReady() const                                { return isRunning() && hasSound && time - startTime > warmUp (*stretcher); }

    /** Up to where the tape has been read. */
    Frame readUpTo() const                              { return fed; }

    /** Makes the quantum that starts at `clock`, and before it as many earlier ones as `spareSteps` still
        allows. Afterwards isReady() tells whether output() can be used. */
    void render (const Course&, const PcmAsset&, TapeReader&, const Workspace&, Frame clock, float semitones, int& spareSteps) noexcept;

    const ChannelPointers& output() const               { return pointers; }

private:
    void step (const Course&, const PcmAsset&, TapeReader&, const Workspace&, double ahead) noexcept;

    StretcherPool* pool;
    Stretcher* stretcher = nullptr;
    Frame time = 0, startTime = 0;                      // of the next quantum, in rendered frames
    Frame fed = 0;
    bool hasBegun = false, hasSound = false;

    std::vector<float> storage = std::vector<float> ((std::size_t) (maxChannels * quantum));
    ChannelPointers pointers {};
};
}
