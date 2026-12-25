#pragma once

#include "engine/mixer/Blocks.h"
#include "media/PcmAsset.h"

namespace spritz::engine::mix
{
/** Plays short sounds on top of the decks: pads, and the one-shots of a plan. */
class Sampler
{
public:
    void prepare (double sampleRate);
    void reset();

    /** `lengthBeats` counts only `inSync`: the sound then takes exactly that long, whatever the tempo does,
        and begins on a beat of the set. `delay` is how many frames into the quantum it starts. */
    void play (int slot, const PcmAsset&, float gain, bool loops, double lengthBeats, bool inSync, Frame offset, Frame length, int delay);
    void stop (int slot);
    bool isPlaying (int slot) const             { return voices[(std::size_t) slot].asset != nullptr; }

    /** Adds to `mix`. Returns false if nothing is playing. */
    bool process (StereoBlock& mix, const MixerTime&);

private:
    static constexpr int fadeFrames = 2 * quantum;

    struct Voice
    {
        const PcmAsset* asset = nullptr;
        Frame offset = 0, length = 0;
        float gain = 1;
        bool loops = false;

        Frame position = 0;                     // frames played; negative before the start
        double lengthBeats = 0;                 // 0: not in sync
        double startBeat = 0;
        bool isWaiting = false;                 // for the beat to start on

        /** The end of what played here before. Read ahead, so that its asset may go at once. */
        std::array<std::array<float, fadeFrames>, 2> leaving {};
        int leavingPosition = fadeFrames;
    };

    /** Reads frames of the sound with its loop and its fades, as if it went on for ever. */
    void read (const Voice&, Frame from, int count, float* left, float* right) const;
    bool render (Voice&, const MixerTime&, float* left, float* right) const;
    void leave (Voice&);

    std::array<Voice, Mixer::numSlots> voices;
    double sampleRate = 44100, framesPerBeat = 22050, lastBeat = 0;
};
}
