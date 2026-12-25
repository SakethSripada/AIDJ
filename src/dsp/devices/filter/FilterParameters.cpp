#include "FilterParameters.h"
#include "dsp/control/Lfo.h"

namespace spritz::dsp::filter
{
namespace
{
constexpr std::string_view offOn[] { "Off", "On" };
constexpr std::string_view modelNames[] { "State variable", "Ladder", "Comb", "Formant" };
constexpr std::string_view typeNames[] { "Low pass", "Band pass", "High pass", "Notch", "Peak", "Morph" };
constexpr std::string_view slopeNames[] { "12 dB/oct", "24 dB/oct" };
constexpr std::string_view polarityNames[] { "Positive", "Negative" };
constexpr std::string_view sourceNames[] { "Input", "Sidechain" };
constexpr std::string_view shapeNames[] { "Sine", "Triangle", "Ramp up", "Ramp down", "Square", "Random" };
static_assert (std::size (typeNames) == numTypes);

constexpr ParameterInfo choice (std::string_view id, std::string_view name, std::span<const std::string_view> names,
                                float defaultValue, std::string_view description, bool automatable = true)
{
    return { id, name, 0, (float) (names.size() - 1), defaultValue, Unit::none, Scale::linear, names, description, automatable };
}

constexpr ParameterInfo percent (std::string_view id, std::string_view name, float defaultValue, std::string_view description)
{
    return { id, name, 0, 100, defaultValue, Unit::percent, Scale::linear, {}, description };
}

constexpr auto log = Scale::logarithmic;
constexpr auto linear = Scale::linear;

constexpr std::array<ParameterInfo, numParameters> table
{
    choice ("model", "Model", modelNames, 0, "The kind of filter. All but the state variable filter add a few samples of delay.", false),
    choice ("type", "Type", typeNames, 0, "What the state variable and ladder filters let through."),
    choice ("slope", "Slope", slopeNames, 1, "How steeply the state variable and ladder filters fall; a peak ignores it."),
    ParameterInfo { "cutoff", "Cutoff", 10, 22000, 1000, Unit::hertz, log, {}, "The corner of the filter, the pitch of the comb, or the size of the formant's voice." },
    percent ("resonance", "Resonance", 10, "Emphasis at the cutoff, up to self-oscillation on the ladder; feedback on the comb."),
    ParameterInfo { "drive", "Drive", 0, 36, 0, Unit::decibels, linear, {}, "Saturates the sound inside the filter." },
    percent ("morph", "Morph", 0, "Moves the morph type from low to band to high pass, or the formant from A through E, I and O to U."),
    percent ("bass", "Bass", 50, "Restores the lows the ladder loses to resonance."),
    percent ("damping", "Damping", 20, "Darkens the comb's echoes."),
    choice ("polarity", "Comb Polarity", polarityNames, 0, "Negative feedback leaves only odd harmonics, for a hollow sound."),
    percent ("keyTracking", "Key Track", 0, "Moves the cutoff with the notes the device receives, from middle C."),
    ParameterInfo { "envAmount", "Envelope Amount", -96, 96, 0, Unit::semitones, linear, {}, "How far a full-scale signal moves the cutoff." },
    ParameterInfo { "envAttack", "Envelope Attack", 0.1f, 500, 5, Unit::milliseconds, log, {}, "How quickly the cutoff follows a rising level." },
    ParameterInfo { "envRelease", "Envelope Release", 5, 5000, 150, Unit::milliseconds, log, {}, "How quickly the cutoff returns." },
    choice ("envSource", "Envelope Source", sourceNames, 0, "Follows the sound itself or the sidechain input."),
    ParameterInfo { "lfoAmount", "LFO Amount", 0, 96, 0, Unit::semitones, linear, {}, "How far the LFO moves the cutoff each way." },
    choice ("lfoShape", "LFO Shape", shapeNames, 0, "The path of the LFO."),
    choice ("lfoSync", "LFO Sync", offOn, 1, "Locks the LFO to the song's beats."),
    ParameterInfo { "lfoRate", "LFO Rate", 0.02f, 40, 2, Unit::hertz, log, {}, "Speed of the LFO when it isn't synced." },
    choice ("lfoDivision", "LFO Division", LfoLength::names, (float) noteLengthIndex ("1/4"), "Length of one LFO cycle when it is synced."),
    percent ("mix", "Mix", 100, "Blends the unfiltered sound back in."),
    ParameterInfo { "output", "Output", -24, 24, 0, Unit::decibels, linear, {}, "Level after the filter." },
    choice ("bypass", "Bypass", offOn, 0, "Passes the sound through untouched, at the same delay.")
};
}

std::span<const ParameterInfo> parameterTable()         { return table; }
}
