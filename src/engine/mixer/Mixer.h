#pragma once

#include "engine/CompiledPlan.h"
#include "engine/Engine.h"
#include "engine/Parameters.h"
#include <array>
#include <memory>

namespace spritz::engine
{
/** Stereo sound of one quantum. */
struct StereoBlock
{
    alignas (32) std::array<std::array<float, quantum>, 2> channels {};
};

/** What a deck gives to the mixer. */
struct DeckSound
{
    std::array<StereoBlock, numStems> stems;    // an unseparated track is all in the first one
    bool hasStems = false;                      // false: stem gains and masks don't apply
    bool isSilent = true;                       // nothing was written; the buffers may hold anything
    float loadGain = 1;                         // matches loudness; set by the plan or on loading, ramps by itself
};

/** The value of every parameter at the start and the end of the quantum; it moves in a straight line
    between. Glides and curves have already been applied. */
struct ParamBlock
{
    struct Ramp { float start = 0, end = 0; };
    std::array<std::array<Ramp, numDeckParams>, maxDecks> decks {};
    std::array<Ramp, numMasterParams> master {};
};

struct MixerTime
{
    Frame frame = 0;
    double beat = 0;                            // of the set, at the start of the quantum
    double beatsPerFrame = 0;
};

/** Everything after the decks: stem gains, equalizer, filters, effects, faders, buses, the sampler and
    the limiter. Always works on one quantum.

        stems -> stem gain -> effects of single stems -> sum -> trim -> isolator -> filters -> [cue tap]
              -> fader x crossfader -> echo and reverb with their tails -> master sum -> limiter

    Echo and reverb are fed by what passes the fader, and their tails don't depend on it afterwards, so
    closing a fader never cuts a tail. The effects that shape the sound itself (flanger, phaser, gate, crush,
    roll, noise) stand before the fader. */
class Mixer
{
public:
    explicit Mixer (const Config&);             // allocates everything
    ~Mixer();

    /** Audio thread. */
    void process (std::array<DeckSound, maxDecks>&, const ParamBlock&, const MixerTime&, const Output&) noexcept;
    void reset() noexcept;

    /** The slots after those of the sampler are for the one-shots of a plan. */
    static constexpr int numSlots = numSampleSlots + 8;

    /** The sampler. Audio thread. The caller keeps an asset alive for as long as isPlaying() says so. It starts
        `delay` frames (less than a quantum) into the next one. In sync it takes `lengthBeats` whatever the
        tempo is, and waits for the next beat of the set. A length of 0 is all of it. */
    void playSample (int slot, const PcmAsset&, float gain, bool loops, double lengthBeats, bool inSync, Frame offset, Frame length, int delay = 0) noexcept;
    void stopSample (int slot) noexcept;
    bool isPlaying (int slot) const noexcept;

    struct Levels
    {
        std::array<std::array<float, 2>, maxDecks> deckPeak {}, deckPeakBeforeFader {};
        std::array<std::array<float, numStems>, maxDecks> stemLevel {};
        std::array<float, 2> masterPeak {}, cuePeak {};
        float limiterReduction = 0, shortTermLoudness = -70;
        std::uint32_t badDecks = 0;             // a bit for each deck that produced not-a-number
    };

    /** Since the last call. Audio thread. */
    Levels takeLevels() noexcept;

    int latency() const noexcept;               // of the limiter, in frames

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
