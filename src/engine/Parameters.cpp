#include "engine/Parameters.h"
#include <array>
#include <cassert>

namespace spritz::engine
{
namespace
{
using Unit = ParamInfo::Unit;

// A gain of 2 is 6 dB, as far up as the bands of a club mixer go.
constexpr float mostGain = 2.0f;

// Short enough for cuts and long enough not to click.
constexpr float quick = 0.005f, soft = 0.02f, steps = 0.0f;

constexpr ParamInfo gain (std::string_view id, std::string_view name, float max, float defaultValue, std::string_view description)
{
    return { id, name, 0, max, defaultValue, Unit::gain, quick, description };
}

constexpr ParamInfo percent (std::string_view id, std::string_view name, float defaultValue, std::string_view description, float max = 1)
{
    return { id, name, 0, max, defaultValue, Unit::percent, soft, description };
}

constexpr ParamInfo hertz (std::string_view id, std::string_view name, float min, float max, float defaultValue, std::string_view description)
{
    return { id, name, min, max, defaultValue, Unit::hertz, soft, description };
}

/** Lengths step: gliding from one to another passes through times that aren't musical. */
constexpr ParamInfo beats (std::string_view id, std::string_view name, float min, float max, float defaultValue, std::string_view description)
{
    return { id, name, min, max, defaultValue, Unit::beats, steps, description };
}

constexpr ParamInfo toggle (std::string_view id, std::string_view name, std::string_view description)
{
    return { id, name, 0, 1, 0, Unit::toggle, quick, description };
}

constexpr ParamInfo amount (std::string_view id, std::string_view name, std::string_view description)
{
    return { id, name, 0, 1, 0, Unit::percent, quick, description };
}

constexpr ParamInfo stems (std::string_view id, std::string_view name)
{
    return { id, name, 0, (float) allStems, (float) allStems, Unit::mask, steps, "The stems it takes: 1 drums, 2 bass, 4 melody, 8 vocals, added up." };
}

constexpr std::array<ParamInfo, numDeckParams> deckTable
{{
    gain ("trim", "Trim", 4, 1, "Level before the equalizer, on top of the automatic matching of loudness."),
    gain ("fader", "Fader", 1, 1, "The channel fader. Echo and reverb ring on after it is closed."),
    gain ("drums", "Drums", mostGain, 1, "Level of the drums stem."),
    gain ("bass", "Bass", mostGain, 1, "Level of the bass stem. Taking it out is cleaner than killing the lows, but leaves the kick."),
    gain ("melody", "Melody", mostGain, 1, "Level of the melody stem: everything that isn't drums, bass or vocals."),
    gain ("vocals", "Vocals", mostGain, 1, "Level of the vocals stem."),
    gain ("low", "Low", mostGain, 1, "Everything below 246 Hz: kick and bass. 0 is silent."),
    gain ("mid", "Mid", mostGain, 1, "From 246 Hz to 2484 Hz: vocals, chords, snare. 0 is silent."),
    gain ("high", "High", mostGain, 1, "Everything above 2484 Hz: hats and air. 0 is silent."),
    hertz ("highPass", "High-pass", 20, 12000, 20, "Takes out everything below this. Off at 20 Hz."),
    hertz ("lowPass", "Low-pass", 40, 20000, 20000, "Takes out everything above this. Off at 20 kHz."),
    percent ("resonance", "Resonance", 0.25f, "Lifts the edge of both filters, by up to 6 dB. Over 35 % it whistles."),
    { "semitones", "Key shift", -12, 12, 0, Unit::semitones, steps, "Transposes the track without changing its tempo. Up to 2 sounds natural." },
    { "crossfaderSide", "Crossfader side", -1, 1, 0, Unit::bipolar, soft, "Which end of the crossfader the deck is heard at: -1 left, 1 right, 0 always." },
    toggle ("cue", "Headphones", "Sends the deck to the headphones, before its fader."),

    amount ("echo", "Echo", "How loud the first repeat is. At 0 nothing new goes in and the repeats ring out."),
    stems ("echo.stems", "Echo stems"),
    beats ("echo.time", "Echo time", 1.0f / 16, 4, 0.75f, "From one repeat to the next. 3/4 grooves around the beat, 1/2 drives, 1 calls and answers."),
    percent ("echo.feedback", "Echo feedback", 0.55f, "How much of each repeat goes into the next one. 55 % loses 5 dB each time.", 0.95f),
    percent ("echo.tone", "Echo tone", 0.5f, "From dark and dubby to thin and bright."),

    amount ("reverb", "Reverb", "How much goes into the reverb. At 0 nothing new goes in and the tail rings out."),
    stems ("reverb.stems", "Reverb stems"),
    { "reverb.decay", "Reverb decay", 0.3f, 20, 2.5f, Unit::seconds, soft, "Until the tail has fallen by 60 dB. 1 is a room, 2.5 a hall, 8 a wash that hides a change of tempo." },
    hertz ("reverb.lowCut", "Reverb low cut", 20, 1000, 250, "Keeps kick and bass out of the reverb, where they turn to mud."),
    hertz ("reverb.highCut", "Reverb high cut", 1000, 20000, 8000, "Lower is darker and further away."),

    amount ("flanger", "Flanger", "A moving copy of the sound, like a jet passing. The bass stays as it is."),
    stems ("flanger.stems", "Flanger stems"),
    beats ("flanger.time", "Flanger time", 0.25f, 64, 16, "One sweep down and up. It starts at the top on the beat."),
    percent ("flanger.depth", "Flanger depth", 0.75f, "How far it sweeps."),
    percent ("flanger.feedback", "Flanger feedback", 0.5f, "From soft to metallic.", 0.95f),

    amount ("phaser", "Phaser", "Notches that wander through the sound, softer than a flanger. The bass stays as it is."),
    stems ("phaser.stems", "Phaser stems"),
    beats ("phaser.time", "Phaser time", 0.25f, 64, 8, "One sweep up and down, in time with the set."),
    percent ("phaser.depth", "Phaser depth", 0.7f, "How far it sweeps."),
    percent ("phaser.feedback", "Phaser feedback", 0.4f, "From soft to vowel-like.", 0.9f),

    amount ("gate", "Gate", "Chops the sound in time with the set. Half way it only dips."),
    stems ("gate.stems", "Gate stems"),
    beats ("gate.time", "Gate time", 1.0f / 16, 4, 0.25f, "Length of one step of the pattern."),
    { "gate.pattern", "Gate pattern", 0, 5, 0, Unit::number, steps, "0 every step, 1 every other one from the second, 2 long-long-short (3+3+2), 3 gallop, 4 trance, 5 stutter into the bar." },
    percent ("gate.length", "Gate length", 0.5f, "How much of a step is open. Short is choppy, long only takes a breath."),

    amount ("crush", "Crush", "How much of the sound is replaced by a coarse copy of it."),
    stems ("crush.stems", "Crush stems"),
    hertz ("crush.rate", "Crush rate", 500, 24000, 7000, "How often the sound is sampled. Low rates ring; under 2000 little is left of the tune."),
    { "crush.bits", "Crush bits", 2, 16, 8, Unit::number, soft, "How finely its level is stepped. 8 is a sampler of the eighties, 4 a game." },
    percent ("crush.drive", "Crush drive", 0.0f, "Pushes it against its top, by up to 24 dB. The level is evened out."),

    amount ("roll", "Roll", "Repeats the last bit of the deck, cut on the beat of the set. The track goes on underneath."),
    stems ("roll.stems", "Roll stems"),
    beats ("roll.size", "Roll size", 1.0f / 32, 4, 0.5f, "Length of what is repeated. Halving it every bar builds tension."),
    percent ("roll.decay", "Roll decay", 0.0f, "How much each repeat loses."),
    percent ("roll.length", "Roll length", 1.0f, "How much of each repeat is heard. Less makes gaps."),

    amount ("noise", "Noise", "Filtered noise on top. Raise it slowly for a riser: it gets louder and brighter together."),
    { "noise.stems", "Noise stems", 0, (float) allStems, (float) allStems, Unit::mask, steps, "Without effect: the noise is added to the deck as a whole." },
    hertz ("noise.tone", "Noise tone", 200, 16000, 9000, "Where the noise sits at full amount."),
    percent ("noise.sweep", "Noise sweep", 0.7f, "How far below that it starts: up to 5 octaves. 0 changes only the level."),
    percent ("noise.pump", "Noise pump", 0.25f, "Ducks the noise on every beat, as a kick would."),
}};

constexpr std::array<ParamInfo, numMasterParams> masterTable
{{
    gain ("gain", "Master", mostGain, 1, "Level into the limiter, which nothing gets past. Headphones and booth keep theirs."),
    { "crossfader", "Crossfader", -1, 1, 0, Unit::bipolar, quick, "Left is -1, right is 1. The last 2 % at each end are fully closed." },
    percent ("crossfaderCurve", "Crossfader curve", 0.0f, "0 blends with even loudness, 0.5 has both sides fully open in the middle, 1 opens at once for cuts."),
    gain ("headphoneGain", "Headphones", 1, 0.7f, "Level of the headphones."),
    percent ("headphoneMix", "Headphone mix", 0.5f, "0 is only the decks in the headphones, 1 only the master."),
    toggle ("headphoneSplit", "Headphone split", "The decks on the left ear, the master on the right."),
    gain ("boothGain", "Booth", 1, 1, "Level of the booth monitors. The microphone isn't in them."),
    gain ("samplerGain", "Sampler", mostGain, 1, "Level of all samples."),
    gain ("micGain", "Microphone", 8, 0, "Level of the microphone, up to 18 dB."),
    percent ("micDuck", "Talkover", 0.5f, "How far the music goes down while somebody speaks: 50 % is 12 dB, 100 % is 24 dB."),
}};

constexpr std::array<std::string_view, numFx> fxNames { "echo", "reverb", "flanger", "phaser", "gate", "crush", "roll", "noise" };

constexpr bool everythingStandsWhereItBelongs()
{
    for (int f = 0; f < numFx; ++f)
        if (deckTable[fxAmount (0, (Fx) f).index].id != fxNames[(std::size_t) f] || deckTable[fxStems (0, (Fx) f).index].unit != Unit::mask)
            return false;

    return deckTable[(std::size_t) DeckParam::cue].id == "cue" && masterTable[(std::size_t) MasterParam::micDuck].id == "micDuck";
}

static_assert (everythingStandsWhereItBelongs());
}

std::span<const ParamInfo> deckParameters()     { return deckTable; }
std::span<const ParamInfo> masterParameters()   { return masterTable; }

const ParamInfo& infoFor (ParamId p)
{
    assert (p.index < (p.isMaster() ? numMasterParams : numDeckParams));
    return p.isMaster() ? masterTable[p.index] : deckTable[p.index];
}

std::optional<ParamId> findDeckParam (int deck, std::string_view id)
{
    for (std::size_t i = 0; i < deckTable.size(); ++i)
        if (deckTable[i].id == id)
            return ParamId { (std::uint8_t) deck, (std::uint8_t) i };

    return {};
}

std::string_view nameOf (Fx f)                  { return fxNames[(std::size_t) f]; }
}
