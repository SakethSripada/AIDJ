#include "ScaleMatch.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

namespace spritz::analysis
{
namespace
{
using Notes = std::array<double, 12>;

/** How much each note belongs to a key, from its root up. The minor one has both sevenths. */
constexpr Notes majorProfile { 5.0, 1.0, 3.5, 1.0, 4.5, 3.5, 1.0, 4.5, 1.0, 3.5, 1.0, 3.5 },
                minorProfile { 5.0, 1.0, 3.5, 4.5, 1.0, 3.5, 1.0, 4.5, 3.5, 1.0, 3.5, 2.0 };

double correlation (const Notes& notes, const Notes& profile, int root)
{
    const double meanNote = std::accumulate (notes.begin(), notes.end(), 0.0) / 12, meanProfile = std::accumulate (profile.begin(), profile.end(), 0.0) / 12;
    double xy = 0, xx = 1.0e-12, yy = 1.0e-12;

    for (int i = 0; i < 12; ++i)
    {
        const double x = notes[(std::size_t) ((root + i) % 12)] - meanNote, y = profile[(std::size_t) i] - meanProfile;
        xy += x * y; xx += x * x; yy += y * y;
    }

    return xy / std::sqrt (xx * yy);
}
}

ScaleMatch ScaleMatch::of (const NoteSpectrum& spectrum)
{
    // Every other bin is a note, from C2 up, and those between are quarter tones. Drums sound in both alike,
    // notes stand out. The lowest bin has no neighbor below, so it is left out.
    constexpr std::size_t numNotes = NoteSpectrum::numBins / 2, bassEnds = 24;
    std::array<double, numNotes> notes {};
    double total = 1.0e-9, quarterTones = 0, x = 0, y = 0;
    const auto at = [&] (std::size_t bin, std::size_t frame) { return (double) spectrum.values[bin * spectrum.frames + frame]; };

    for (std::size_t bin = 1; bin + 1 < NoteSpectrum::numBins; ++bin)
        for (std::size_t f = 0; f < spectrum.frames; ++f)
        {
            const double here = at (bin, f), below = at (bin - 1, f), above = at (bin + 1, f), standsOut = here - std::max (below, above);
            if (bin % 2 == 0) { total += here; notes[bin / 2] += std::max (0.0, standsOut); }
            else quarterTones += std::max (0.0, standsOut);
            if (standsOut <= 0 || bin < NoteSpectrum::binsPerOctave) continue;

            // Where between the bins the note is, as an angle that goes round once in a semitone.
            const double between = 0.5 * (below - above) / (below - 2 * here + above);
            const double semitones = ((double) bin + between) / 2 + 12 * std::log2 (NoteSpectrum::lowestHz / 440);
            x += standsOut * std::cos (2 * std::numbers::pi * semitones);
            y += standsOut * std::sin (2 * std::numbers::pi * semitones);
        }

    Notes all {}, bass {};
    std::array<int, 12> octaves {};
    for (std::size_t n = 1; n < numNotes; ++n)
    {
        all[n % 12] += notes[n];
        if (n < bassEnds) { bass[n % 12] += notes[n]; ++octaves[n % 12]; }
    }
    for (std::size_t n = 0; n < 12; ++n) bass[n] /= octaves[n];

    ScaleMatch match;
    match.clarity = (std::accumulate (notes.begin(), notes.end(), 0.0) - quarterTones) / total;
    match.tuningCents = std::atan2 (y, x) / (2 * std::numbers::pi) * 100;
    const double allBass = std::accumulate (bass.begin(), bass.end(), 1.0e-9);

    for (std::size_t i = 0; i < match.scores.size(); ++i)
    {
        // A minor key has the notes of its relative major. What tells them apart is where the bass rests.
        const auto key = KeyOdds::keyAt (i);
        const auto& profile = key.isMinor ? minorProfile : majorProfile;
        match.scores[i] = correlation (all, profile, key.tonic) + 0.7 * correlation (bass, profile, key.tonic) + bass[(std::size_t) key.tonic] / allBass;
    }

    return match;
}
}
