#pragma once

#include "dsp/core/MusicalScale.h"
#include "dsp/devices/CommonParameters.h"
#include <algorithm>
#include <array>

/** The parameters with which note effects are told a key: the song's, or one of their own. */
namespace spritz::dsp::keysetting
{
inline constexpr std::string_view rootNames[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
inline constexpr std::size_t numScales = 19;

/** The names of musicalScales(), in the same order. */
inline constexpr std::array<std::string_view, numScales> scaleNames
{
    "Major", "Minor", "Harmonic Minor", "Melodic Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Locrian", "Major Pentatonic",
    "Minor Pentatonic", "Blues", "Phrygian Dominant", "Double Harmonic", "Hungarian Minor", "Hirajoshi", "Whole Tone", "Diminished", "Chromatic"
};

inline constexpr ParameterInfo follow = common::toggle ("follow", "Song Key", true, "Uses the key of the song, if it has one.");
inline constexpr ParameterInfo root = common::choice ("root", "Root", rootNames, 0, "The note that the scale starts on.");
inline constexpr ParameterInfo scale { .id = "scale", .name = "Scale", .max = (float) (numScales - 1), .defaultValue = 1, .choices = scaleNames,
                                       .description = "Which notes belong to the key." };

struct Key
{
    int root = 0;
    MusicalScale scale;
};

inline Key keyFor (const Transport& song, bool followsSong, int ownRoot, int ownScale)
{
    if (followsSong && song.keyNotes != 0) return { song.keyRoot, { "song", "Song", song.keyNotes } };
    return { ownRoot, musicalScales()[(std::size_t) std::clamp (ownScale, 0, (int) numScales - 1)] };
}
}
