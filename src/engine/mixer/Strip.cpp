#include "engine/mixer/Strip.h"
#include "engine/mixer/fx/Crush.h"
#include "engine/mixer/fx/Flanger.h"
#include "engine/mixer/fx/Gate.h"
#include "engine/mixer/fx/Phaser.h"
#include "engine/mixer/fx/Roll.h"
#include <bit>

namespace spritz::engine::mix
{
namespace
{
/** In the order that effects on the same stems follow each other. The roll repeats the plain sound, so
    that what comes after it goes on moving; the gate cuts last, so that its gaps are silent. */
constexpr std::array insertOrder { Fx::roll, Fx::crush, Fx::phaser, Fx::flanger, Fx::gate };

FxInput inputFor (Fx f, const Strip::Params& params, const MixerTime& time)
{
    FxInput in { time, params[fxAmount (0, f).index], {} };

    for (int s = 0; s < numFxSettings; ++s)
        in.settings[(std::size_t) s] = params[fxSetting (0, f, s).index];

    return in;
}

StemMask stemsFor (Fx f, const Strip::Params& params)
{
    return (StemMask) ((unsigned) std::lround (params[fxStems (0, f).index].end) & allStems);
}

Ramp get (const Strip::Params& params, DeckParam p)     { return params[(std::size_t) p]; }
}

Strip::Strip (double sampleRate, std::uint64_t seed) : silenceBeforeSleep (0.25 * sampleRate), noise (sampleRate, seed)
{
    inserts[0].prepare (std::make_unique<Roll> (sampleRate), sampleRate);
    inserts[1].prepare (std::make_unique<Crush> (sampleRate), sampleRate);
    inserts[2].prepare (std::make_unique<Phaser> (sampleRate), sampleRate);
    inserts[3].prepare (std::make_unique<Flanger> (sampleRate), sampleRate);
    inserts[4].prepare (std::make_unique<Gate> (sampleRate), sampleRate);
    echo.prepare (sampleRate);
    reverb.prepare (sampleRate);
    tone.prepare (sampleRate);
    stemsApply.prepare (sampleRate, 0.02);
    recovery.prepare (sampleRate, 0.005);
    reset();
}

void Strip::reset()
{
    sleep();
    echo.reset();
    reverb.reset();
    recovery.snap (1);
    wasBad = false;
}

void Strip::sleep()
{
    for (auto& i : inserts) i.reset();
    tone.reset();
    isAwake = hadSound = false;
    power = {};
}

/** Something produced numbers that no sound has. All of it starts from nothing, and fades in. */
void Strip::startAgain()
{
    reset();
    recovery.snap (0);
    wasBad = true;
}

void Strip::loadStems (DeckSound& deck, const Params& params)
{
    power = {};

    if (deck.isSilent)
    {
        for (auto& b : set.blocks) clear (b);
        set.contents = { 1, 2, 4, 8 };
        hadSound = false;
        return;
    }

    // Stems that arrive under a playing track start as they were heard before, all at full level.
    if (! deck.hasStems)    stemsApply.snap (0);
    else if (! hadSound)    stemsApply.snap (1);

    const Ramp apply = stemsApply.toward (deck.hasStems ? 1.0f : 0.0f);
    const Ramp match { hadSound ? loadGain : deck.loadGain, deck.loadGain };
    loadGain = deck.loadGain;
    hadSound = true;

    for (std::size_t s = 0; s < (std::size_t) numStems; ++s)
    {
        set.contents[s] = hasStems ? maskOf ((Stem) s) : s == 0 ? allStems : (StemMask) 0;
        if (set.contents[s] == 0) continue;

        const Ramp level = params[stemGain (0, (Stem) s).index];
        const Ramp gain { 1.0f + apply.start * (level.start - 1.0f), 1.0f + apply.end * (level.end - 1.0f) };
        set.blocks[s] = deck.stems[s];
        applyGain (set.blocks[s], gain * match);
        power[s] = energyOf (set.blocks[s]) * (1.0f / (2 * quantum));
    }
}

void Strip::runStemEffects (const Params& params, const MixerTime& time)
{
    std::array<FxInput, numInserts> inputs;
    const auto wantedBy = [&] (Fx f) { return hasStems ? stemsFor (f, params) : allStems; };

    for (std::size_t i = 0; i < numInserts; ++i)
    {
        inputs[i] = inputFor (insertOrder[i], params, time);
        inserts[i].begin (inputs[i], wantedBy (insertOrder[i]));
    }

    if (inserts[rollSlot].takes() == 0)
        inserts[rollSlot].listen (set, wantedBy (Fx::roll), time);

    const Ramp trim = get (params, DeckParam::trim);
    const auto tapFor = [&] (auto& send, int size)
    {
        if (send.takes() != 0 && std::popcount (send.takes()) == size) send.tap (set, trim, params);
    };

    // Whatever takes fewer stems goes first. So an effect on the vocals works on the vocals alone, also
    // when another one takes the whole track.
    for (int size = 1; size <= numStems; ++size)
    {
        for (std::size_t i = 0; i < numInserts; ++i)
            if (inserts[i].takes() != 0 && std::popcount (inserts[i].takes()) == size)
                inserts[i].process (set, inputs[i]);

        tapFor (echo, size);
        tapFor (reverb, size);
    }
}

bool Strip::processSound (DeckSound& deck, const Params& params, const MixerTime& time)
{
    if (! deck.isSilent)
        for (std::size_t s = 0; s < (deck.hasStems ? (std::size_t) numStems : 1); ++s)
            if (! isUsable (deck.stems[s]))
            {
                // Only this quantum is lost: what already rings goes on.
                deck.isSilent = wasBad = true;
                recovery.snap (0);
                break;
            }

    if (! deck.isSilent)
        hasStems = deck.hasStems;

    const auto echoInput = inputFor (Fx::echo, params, time), reverbInput = inputFor (Fx::reverb, params, time);
    const auto noiseInput = inputFor (Fx::noise, params, time);
    echo.begin (echoInput, hasStems ? stemsFor (Fx::echo, params) : allStems);
    reverb.begin (reverbInput, hasStems ? stemsFor (Fx::reverb, params) : allStems);

    if (! deck.isSilent || ! isSilent (noiseInput.amount))
    {
        isAwake = true;
        quiet.restart();
    }

    if (! isAwake)
        return false;

    loadStems (deck, params);
    runStemEffects (params, time);
    set.collect (allStems, sound);
    applyGain (sound, get (params, DeckParam::trim));

    if (! isSilent (noiseInput.amount))
        noise.addTo (sound, noiseInput);

    tone.process (sound, params);

    if (recovery.now() < 1)
        applyGain (sound, recovery.toward (deck.isSilent ? 0.0f : 1.0f));

    if (! isUsable (sound))
    {
        startAgain();
        return false;
    }

    // A roll goes on without the track, also through a gap in it.
    quiet.saw (deck.isSilent && inserts[rollSlot].takes() == 0 ? peakOf (sound) : 1.0f);
    if (quiet.isOver (silenceBeforeSleep)) sleep();
    return isAwake;
}

bool Strip::processFader (const Params& params, Ramp crossfader, const MixerTime& time)
{
    const Ramp fader = get (params, DeckParam::fader) * crossfader;
    const bool isHeard = isAwake && ! isSilent (fader);
    clear (finished);

    if (isHeard)
        add (finished, sound, fader);

    const bool rings = echo.isActive() || reverb.isActive();

    // Both listen to the deck itself, not to each other.
    const StereoBlock dry = finished;
    const auto* source = isHeard ? &dry : nullptr;
    echo.process (source, fader, finished, inputFor (Fx::echo, params, time));
    reverb.process (source, fader, finished, inputFor (Fx::reverb, params, time));

    if (! isUsable (finished))
    {
        startAgain();
        clear (finished);
        return false;
    }

    return isHeard || rings;
}
}
