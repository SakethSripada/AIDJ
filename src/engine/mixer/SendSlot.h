#pragma once

#include "engine/mixer/StemEffects.h"
#include "engine/mixer/Tone.h"
#include "engine/mixer/fx/Echo.h"
#include "engine/mixer/fx/Reverb.h"

namespace spritz::engine::mix
{
/** One effect with a tail, behind the fader. What has gone in rings out whatever happens to the fader,
    the stems or the track.

    Usually it is fed with the finished sound of the deck. When it takes only some of the stems, these go
    through an equalizer of their own with the same settings, so that a band that was taken out of the
    deck doesn't come back in the echo. */
template <typename Effect>
class SendSlot
{
public:
    void prepare (double sampleRate)
    {
        effect = std::make_unique<Effect> (sampleRate);
        tone.prepare (sampleRate);
        presence.prepare (sampleRate, 0.006);
        reset();
    }

    void reset()
    {
        effect->reset();
        tone.reset();
        presence.snap (0);
        stems = 0;
        hasTap = false;
    }

    void begin (const FxInput& in, StemMask wantedStems)
    {
        const bool wanted = ! isSilent (in.amount) && wantedStems != 0;

        if (presence.now() == 0 && wanted)
        {
            if (stems != wantedStems) tone.reset();
            stems = wantedStems;
        }

        feed = presence.toward (wanted && stems == wantedStems ? 1.0f : 0.0f) * in.amount;
        hasTap = false;
    }

    bool isActive() const                       { return isFed() || effect->isRinging(); }
    bool isFed() const                          { return ! isSilent (feed); }
    StemMask takes() const                      { return isFed() && stems != allStems ? stems : (StemMask) 0; }

    /** For some of the stems: takes them on their way through the deck. */
    void tap (const StemSet& set, Ramp trim, const std::array<Ramp, numDeckParams>& params)
    {
        set.collect (stems, tapped);
        applyGain (tapped, trim);
        tone.process (tapped, params);
        hasTap = true;
    }

    /** Adds the effect to the sound of the deck. `deck` is null when it is silent. */
    void process (const StereoBlock* deck, Ramp fader, StereoBlock& output, const FxInput& in)
    {
        const auto* source = stems == allStems ? deck : hasTap && deck != nullptr ? &tapped : nullptr;
        const bool hasInput = source != nullptr && isFed();

        if (! hasInput && ! effect->isRinging())
        {
            if constexpr (requires { effect->rest(); }) effect->rest();
            return;
        }

        StereoBlock input;
        clear (input);
        if (hasInput) add (input, *source, stems == allStems ? feed : fader * feed);
        effect->process (input, output, in);
    }

private:
    std::unique_ptr<Effect> effect;
    Tone tone;
    StereoBlock tapped;
    Fade presence;
    Ramp feed {};
    StemMask stems = 0;
    bool hasTap = false;
};
}
