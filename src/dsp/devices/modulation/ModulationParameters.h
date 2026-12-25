#pragma once

#include "dsp/control/Lfo.h"
#include "dsp/devices/CommonParameters.h"
#include <array>

namespace spritz::dsp::modulation
{
enum Parameter : std::size_t
{
    type, sync, rate, division, pulseRate, pulseDivision, shape, depth, spread, panning,
    delay, voices, detune, pairs, flangerDelay, throughZero,
    center, range, stages, feedback,
    speed, drive, age, lowCut, highCut,
    mix, output, bypass,
    numParameters
};

enum class Type { chorus, ensemble, dimension, flanger, phaser, vibrato, tremolo, harmonicTremolo, rotary, doubler };
enum class Shape { sine, triangle, random, square };
enum class Speed { slow, fast, brake };

inline constexpr std::string_view typeNames[] { "Chorus", "Ensemble", "Dimension", "Flanger", "Phaser", "Vibrato", "Tremolo", "Harmonic tremolo", "Rotary", "Doubler" };
inline constexpr std::string_view shapeNames[] { "Sine", "Triangle", "Random", "Square" };
inline constexpr std::string_view speedNames[] { "Slow", "Fast", "Brake" };

/** How far a copy may overtake the original when it can. */
inline constexpr double throughZeroSeconds = 0.005;

inline constexpr float lowCutOff = 20, highCutOff = 20000;

using Values = std::array<float, numParameters>;

constexpr ParameterInfo percent (std::string_view id, std::string_view name, float defaultValue, std::string_view description)
{
    return { .id = id, .name = name, .max = 100, .defaultValue = defaultValue, .unit = Unit::percent, .description = description };
}

constexpr ParameterInfo number (std::string_view id, std::string_view name, float min, float max, float defaultValue, Unit unit,
                                Scale scale, std::string_view description)
{
    return { .id = id, .name = name, .min = min, .max = max, .defaultValue = defaultValue, .unit = unit, .scale = scale, .description = description };
}

constexpr ParameterInfo length (std::string_view id, std::string_view name, std::string_view defaultName, std::string_view description)
{
    std::size_t index = 0;
    while (LfoLength::names[index] != defaultName) ++index;
    return { .id = id, .name = name, .max = (float) (LfoLength::names.size() - 1), .defaultValue = (float) index,
             .choices = LfoLength::names, .description = description };
}

inline constexpr std::array<ParameterInfo, numParameters> table
{{
    common::choice ("type", "Type", typeNames, 0, "What moves: copies of the sound, its pitch, its level, notches in its tone, or a spinning speaker."),
    common::toggle ("sync", "Sync", false, "Moves in note lengths of the song instead of at a free speed."),
    number ("rate", "Rate", 0.01f, 20, 0.6f, Unit::hertz, Scale::logarithmic, "Speed of the chorus, ensemble, dimension, flanger and phaser."),
    length ("division", "Length", "1/1", "Length of one movement of the chorus, ensemble, dimension, flanger and phaser when sync is on."),
    number ("pulseRate", "Pulse Rate", 0.1f, 20, 5, Unit::hertz, Scale::logarithmic, "Speed of the vibrato and the tremolos."),
    length ("pulseDivision", "Pulse Length", "1/8", "Length of one pulse of the vibrato and the tremolos when sync is on."),
    common::choice ("shape", "Shape", shapeNames, 0, "Even swings, straight ramps, wandering without a pattern, or jumps between two places."),
    percent ("depth", "Depth", 50, "How far the sound moves away from the original."),
    percent ("spread", "Spread", 100, "How differently the two sides move, from mono to wide."),
    percent ("panning", "Panning", 0, "Turns a tremolo from both sides pulsing together into the sound swinging from side to side."),
    number ("delay", "Delay", 0.1f, 40, 12, Unit::milliseconds, Scale::logarithmic, "How far the copies of a chorus, ensemble, dimension or doubler lag behind: short is tight, long is loose."),
    number ("voices", "Voices", 1, 8, 3, Unit::none, Scale::linear, "Copies in the chorus; more sound thicker and smoother."),
    number ("detune", "Detune", 0, 30, 10, Unit::cents, Scale::linear, "How far the pitch of the doubled voices wanders."),
    number ("pairs", "Pairs", 1, 4, 1, Unit::none, Scale::linear, "How many voices sing along on each side of the doubler."),
    number ("flangerDelay", "Flanger Delay", 0.1f, 10, 1.5f, Unit::milliseconds, Scale::logarithmic, "Where the flanger's sweep has its middle: short whistles high up, long rumbles through the whole range."),
    { "throughZero", "Through Zero", 0, 1, 0, Unit::none, Scale::linear, common::offOn, "Lets the copy of the flanger or doubler overtake the original, as between two tape machines. Adds a delay of 5 ms.", false },
    number ("center", "Center", 40, 12000, 800, Unit::hertz, Scale::logarithmic, "Where the notches of the phaser move around.").storedAs ("centre"),
    number ("range", "Range", 0, 5, 2, Unit::none, Scale::linear, "How many octaves the phaser sweeps up and down from there, from bottom to top."),
    number ("stages", "Stages", 2, 24, 6, Unit::none, Scale::linear, "Filters in the phaser; two of them make one notch, and more sound denser."),
    number ("feedback", "Feedback", -98, 98, 0, Unit::percent, Scale::linear, "Sharpens the flanger and phaser into a whistle; below zero they sound hollow instead."),
    common::choice ("speed", "Speed", speedNames, 0, "How fast the rotary speaker spins. It takes its time to change, the horn less than the drum."),
    percent ("drive", "Drive", 15, "Pushes the tube amplifier of the rotary speaker into a growl."),
    percent ("age", "Age", 0, "Makes the copies darker, rounder and a little noisy, like old analog delay chips."),
    number ("lowCut", "Low Cut", lowCutOff, 1000, lowCutOff, Unit::hertz, Scale::logarithmic, "Leaves everything below this still, so that the bass stays solid; off at 20 Hz."),
    number ("highCut", "High Cut", 1000, highCutOff, highCutOff, Unit::hertz, Scale::logarithmic, "Takes the treble off what is moving; off at 20 kHz."),
    common::mix, common::output, common::bypass
}};

/** Which clock a type moves by. */
constexpr bool usesPulse (Type t)       { return t == Type::vibrato || t == Type::tremolo || t == Type::harmonicTremolo; }
constexpr bool hasCopies (Type t)       { return t == Type::chorus || t == Type::ensemble || t == Type::dimension || t == Type::vibrato || t == Type::doubler; }
}
