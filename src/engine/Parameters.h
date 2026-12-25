#pragma once

#include "music/Stem.h"
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

/** Everything in the mixer that can be moved: by the plan, by a hand, or by a live action. */
namespace spritz::engine
{
inline constexpr int maxDecks = 8;              // the interface shows four; a plan may layer more
inline constexpr int numSampleSlots = 16;

/** Each deck has all of these at once. One whose amount is 0 costs nothing after its tail. */
enum class Fx : std::uint8_t { echo, reverb, flanger, phaser, gate, crush, roll, noise };
inline constexpr int numFx = 8, numFxSettings = 3;

/** The parameters of a deck. The effects follow after `fx`, see fxAmount() and fxSetting(). */
enum class DeckParam : std::uint8_t
{
    trim, fader,                                // gains
    drums, bass, melody, vocals,                // gains of the stems
    low, mid, high,                             // gains of the isolator's bands, 0 is silent
    highPass, lowPass, resonance,               // Hz, Hz, 0 to 1. 20 Hz and 20 kHz are off
    semitones,                                  // of the whole track, without changing its tempo
    crossfaderSide,                             // -1 left, 0 neither, 1 right
    cue,                                        // 1: in the headphones
    fx
};

enum class MasterParam : std::uint8_t
{
    gain, crossfader,                           // the crossfader goes from -1 to 1
    crossfaderCurve,                            // 0 smooth blend, 1 hard cut
    headphoneGain, headphoneMix,                // mix: 0 cue only, 1 master only
    headphoneSplit,                             // 1: cue on the left, master on the right
    boothGain, samplerGain, micGain, micDuck,
    count
};

inline constexpr int numDeckParams = (int) DeckParam::fx + numFx * (2 + numFxSettings);
inline constexpr int numMasterParams = (int) MasterParam::count;

/** One parameter of one deck, or of the master. */
struct ParamId
{
    static constexpr std::uint8_t masterScope = 0xff;

    std::uint8_t scope = masterScope;           // the deck, from 0
    std::uint8_t index = 0;

    bool operator== (const ParamId&) const = default;
    bool isMaster() const                       { return scope == masterScope; }
};

constexpr ParamId deckParam (int deck, DeckParam p)         { return { (std::uint8_t) deck, (std::uint8_t) p }; }
constexpr ParamId masterParam (MasterParam p)               { return { ParamId::masterScope, (std::uint8_t) p }; }
constexpr ParamId stemGain (int deck, Stem s)               { return { (std::uint8_t) deck, (std::uint8_t) ((int) DeckParam::drums + (int) s) }; }

/** What a DJ sets up for themselves, such as the side of the crossfader or the level of the headphones. A plan never
    moves it, so setting it doesn't hold it against one, and there is nothing to give back. */
constexpr bool isSetup (ParamId p)
{
    return p.isMaster() ? p.index != (int) MasterParam::crossfader : p.index == (int) DeckParam::crossfaderSide || p.index == (int) DeckParam::cue;
}

/** How much of an effect is heard, 0 to 1. */
constexpr ParamId fxAmount (int deck, Fx f)
{
    return { (std::uint8_t) deck, (std::uint8_t) ((int) DeckParam::fx + (int) f * (2 + numFxSettings)) };
}

/** Which stems an effect takes: a StemMask as a number. Steps, never glides. */
constexpr ParamId fxStems (int deck, Fx f)
{
    return { (std::uint8_t) deck, (std::uint8_t) (fxAmount (deck, f).index + 1) };
}

constexpr ParamId fxSetting (int deck, Fx f, int setting)
{
    return { (std::uint8_t) deck, (std::uint8_t) (fxAmount (deck, f).index + 2 + setting) };
}

struct ParamInfo
{
    enum class Unit : std::uint8_t { gain, hertz, semitones, beats, percent, bipolar, toggle, mask, seconds, number };

    std::string_view id;                        // "low", "echo", "echo.time"
    std::string_view name;                      // for people: "Low", "Echo", "Echo time"
    float min = 0, max = 1, defaultValue = 0;
    Unit unit = Unit::gain;
    float glideSeconds = 0.005f;                // how a step is smoothed, so that it never clicks
    std::string_view description {};
};

/** One for each index of ParamId, in order. */
std::span<const ParamInfo> deckParameters();
std::span<const ParamInfo> masterParameters();
const ParamInfo& infoFor (ParamId);

/** Finds "low", "vocals" or "echo.time"; the scope is `deck`. */
std::optional<ParamId> findDeckParam (int deck, std::string_view id);
std::string_view nameOf (Fx);
}
