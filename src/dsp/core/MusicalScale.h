#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace spritz::dsp
{
/** A set of notes within the octave, measured in semitones above its root. Pitches are
    semitones too, where 60 is middle C, and may be negative. */
struct MusicalScale
{
    std::string_view id;                                // as written in projects and scripts
    std::string_view name;                              // as shown
    std::uint16_t notes = 0xfff;                        // bit n: the note n semitones above the root

    int size() const;
    bool contains (int pitch, int root) const           { return ((notes >> stepsAbove (pitch, root)) & 1) != 0; }

    /** The nearest pitch in the scale. Halfway between two it takes the lower one. */
    int nearest (int pitch, int root) const;

    /** Moves a pitch by a number of scale steps, so that +2 is the third above in a scale of
        seven notes. A pitch outside the scale is first moved to the nearest one inside. */
    int stepsFrom (int pitch, int root, int steps) const;

private:
    static constexpr int stepsAbove (int pitch, int root)   { return ((pitch - root) % 12 + 12) % 12; }
};

/** Every scale the application offers, starting with major and minor. */
std::span<const MusicalScale> musicalScales();

/** By id, or null. */
const MusicalScale* findScale (std::string_view id);

/** The notes of a chord in semitones above its root, in ascending order. */
struct ChordShape
{
    std::string_view id;                                // "m7", as in Cm7; "maj" and "min" for plain triads
    std::string_view name;
    std::array<std::int8_t, 7> intervals {};
    int size = 0;

    std::span<const std::int8_t> notes() const          { return { intervals.data(), (std::size_t) size }; }
};

/** Every chord the application can name, simple ones first. */
std::span<const ChordShape> chordShapes();

/** By id, or null. */
const ChordShape* findChord (std::string_view id);

/** The chord that a scale of seven notes builds on a pitch from every second note: size 3 is a
    triad, 4 a seventh chord and so on, up to 7. */
ChordShape chordInScale (const MusicalScale&, int root, int pitch, int size);
}
