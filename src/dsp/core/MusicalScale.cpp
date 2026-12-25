#include "MusicalScale.h"
#include <algorithm>
#include <bit>

namespace spritz::dsp
{
namespace
{
constexpr std::uint16_t notes (std::initializer_list<int> semitones)
{
    int bits = 0;

    for (int n : semitones)
        bits |= 1 << n;

    return (std::uint16_t) bits;
}

constexpr MusicalScale scaleTable[]
{
    { "major", "Major", notes ({ 0, 2, 4, 5, 7, 9, 11 }) },
    { "minor", "Minor", notes ({ 0, 2, 3, 5, 7, 8, 10 }) },
    { "harmonicMinor", "Harmonic Minor", notes ({ 0, 2, 3, 5, 7, 8, 11 }) },
    { "melodicMinor", "Melodic Minor", notes ({ 0, 2, 3, 5, 7, 9, 11 }) },
    { "dorian", "Dorian", notes ({ 0, 2, 3, 5, 7, 9, 10 }) },
    { "phrygian", "Phrygian", notes ({ 0, 1, 3, 5, 7, 8, 10 }) },
    { "lydian", "Lydian", notes ({ 0, 2, 4, 6, 7, 9, 11 }) },
    { "mixolydian", "Mixolydian", notes ({ 0, 2, 4, 5, 7, 9, 10 }) },
    { "locrian", "Locrian", notes ({ 0, 1, 3, 5, 6, 8, 10 }) },
    { "majorPentatonic", "Major Pentatonic", notes ({ 0, 2, 4, 7, 9 }) },
    { "minorPentatonic", "Minor Pentatonic", notes ({ 0, 3, 5, 7, 10 }) },
    { "blues", "Blues", notes ({ 0, 3, 5, 6, 7, 10 }) },
    { "phrygianDominant", "Phrygian Dominant", notes ({ 0, 1, 4, 5, 7, 8, 10 }) },
    { "doubleHarmonic", "Double Harmonic", notes ({ 0, 1, 4, 5, 7, 8, 11 }) },
    { "hungarianMinor", "Hungarian Minor", notes ({ 0, 2, 3, 6, 7, 8, 11 }) },
    { "hirajoshi", "Hirajoshi", notes ({ 0, 2, 3, 7, 8 }) },
    { "wholeTone", "Whole Tone", notes ({ 0, 2, 4, 6, 8, 10 }) },
    { "diminished", "Diminished", notes ({ 0, 2, 3, 5, 6, 8, 9, 11 }) },
    { "chromatic", "Chromatic", notes ({ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }) }
};

constexpr ChordShape chordTable[]
{
    { "maj", "Major", { 0, 4, 7 }, 3 },
    { "min", "Minor", { 0, 3, 7 }, 3 },
    { "dim", "Diminished", { 0, 3, 6 }, 3 },
    { "aug", "Augmented", { 0, 4, 8 }, 3 },
    { "sus2", "Suspended Second", { 0, 2, 7 }, 3 },
    { "sus4", "Suspended Fourth", { 0, 5, 7 }, 3 },
    { "5", "Fifth", { 0, 7 }, 2 },
    { "6", "Sixth", { 0, 4, 7, 9 }, 4 },
    { "m6", "Minor Sixth", { 0, 3, 7, 9 }, 4 },
    { "7", "Seventh", { 0, 4, 7, 10 }, 4 },
    { "maj7", "Major Seventh", { 0, 4, 7, 11 }, 4 },
    { "m7", "Minor Seventh", { 0, 3, 7, 10 }, 4 },
    { "mMaj7", "Minor Major Seventh", { 0, 3, 7, 11 }, 4 },
    { "m7b5", "Half Diminished", { 0, 3, 6, 10 }, 4 },
    { "dim7", "Diminished Seventh", { 0, 3, 6, 9 }, 4 },
    { "aug7", "Augmented Seventh", { 0, 4, 8, 10 }, 4 },
    { "7sus4", "Seventh Suspended Fourth", { 0, 5, 7, 10 }, 4 },
    { "add9", "Added Ninth", { 0, 4, 7, 14 }, 4 },
    { "madd9", "Minor Added Ninth", { 0, 3, 7, 14 }, 4 },
    { "69", "Sixth and Ninth", { 0, 4, 7, 9, 14 }, 5 },
    { "9", "Ninth", { 0, 4, 7, 10, 14 }, 5 },
    { "maj9", "Major Ninth", { 0, 4, 7, 11, 14 }, 5 },
    { "m9", "Minor Ninth", { 0, 3, 7, 10, 14 }, 5 },
    { "11", "Eleventh", { 0, 4, 7, 10, 14, 17 }, 6 },
    { "m11", "Minor Eleventh", { 0, 3, 7, 10, 14, 17 }, 6 },
    { "13", "Thirteenth", { 0, 4, 7, 10, 14, 21 }, 6 },
    { "maj13", "Major Thirteenth", { 0, 4, 7, 11, 14, 21 }, 6 },
    { "m13", "Minor Thirteenth", { 0, 3, 7, 10, 14, 21 }, 6 }
};

template <typename Table>
auto find (const Table& table, std::string_view id) -> decltype (&table[0])
{
    const auto found = std::find_if (std::begin (table), std::end (table), [&] (const auto& entry) { return entry.id == id; });
    return found != std::end (table) ? &*found : nullptr;
}
}

int MusicalScale::size() const          { return std::popcount (notes); }

int MusicalScale::nearest (int pitch, int root) const
{
    for (int distance = 0; distance < 12; ++distance)
        for (int candidate : { pitch - distance, pitch + distance })
            if (contains (candidate, root))
                return candidate;

    return pitch;
}

int MusicalScale::stepsFrom (int pitch, int root, int steps) const
{
    pitch = nearest (pitch, root);

    if (size() == 0)
        return pitch;

    // Whole octaves first, so that the loop is short.
    pitch += 12 * (steps / size());
    steps %= size();

    while (steps != 0)
    {
        const int direction = steps > 0 ? 1 : -1;
        pitch += direction;

        if (contains (pitch, root))
            steps -= direction;
    }

    return pitch;
}

std::span<const MusicalScale> musicalScales()           { return scaleTable; }
const MusicalScale* findScale (std::string_view id)     { return find (scaleTable, id); }
std::span<const ChordShape> chordShapes()               { return chordTable; }
const ChordShape* findChord (std::string_view id)       { return find (chordTable, id); }

ChordShape chordInScale (const MusicalScale& scale, int root, int pitch, int size)
{
    ChordShape chord;
    chord.size = std::clamp (size, 1, (int) chord.intervals.size());
    const int lowest = scale.nearest (pitch, root);

    for (int i = 0; i < chord.size; ++i)
        chord.intervals[(std::size_t) i] = (std::int8_t) (scale.stepsFrom (lowest, root, 2 * i) - lowest);

    for (const auto& known : chordTable)
        if (std::ranges::equal (known.notes(), chord.notes()))
            return known;

    return chord;
}
}
