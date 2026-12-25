#include "KeyDetector.h"
#include "dsp/core/Math.h"
#include "dsp/spectral/Fft.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace spritz::dsp
{
namespace
{
using Notes = std::array<double, 12>;

constexpr int octave = 2, length = 4096, hop = 2048;    // of a copy at about 11 kHz
constexpr double lowestNote = 50, highestNote = 1800, bassEnds = 200;

struct Peak { float pitch, level; };                    // a MIDI note with cents after the point

/** Spectral peaks of the whole recording, frame after frame. */
std::vector<std::vector<Peak>> findPeaks (const SampleBuffer& buffer)
{
    const double sampleRate = buffer.sampleRate() / (1 << octave);
    const auto frames = buffer.numFrames (octave);
    Fft fft (length);
    AlignedVector windowed (length), bins (length);
    std::vector<float> levels (length / 2);
    std::vector<std::vector<Peak>> result;
    const int first = std::max (2, (int) (lowestNote * length / sampleRate)), last = std::min (length / 2 - 2, (int) (highestNote * length / sampleRate));

    for (std::int64_t start = 0; start == 0 || start + length <= frames; start += hop)
    {
        for (int i = 0; i < length; ++i)
        {
            const auto n = start + i;
            const float x = n < frames ? buffer.channel (0, octave)[n] + buffer.channel (1, octave)[n] : 0.0f;
            windowed[(std::size_t) i] = x * (float) (0.5 - 0.5 * std::cos (twoPi * (i + 0.5) / length));
        }

        fft.forward (windowed.data(), bins.data());
        for (int i = first - 2; i <= last + 1; ++i) levels[(std::size_t) i] = std::hypot (bins[2 * (std::size_t) i], bins[2 * (std::size_t) i + 1]);
        const float loudest = *std::max_element (levels.begin() + first, levels.begin() + last);
        std::vector<Peak> peaks;

        for (auto i = (std::size_t) first; i < (std::size_t) last && loudest > 0; ++i)
        {
            const float here = levels[i];
            if (here <= levels[i - 1] || here < levels[i + 1] || here < loudest * 0.01f) continue;

            // A note stands out from what is around it, and a drum doesn't.
            const float around = 0.5f * (levels[i - 2] + levels[i + 2]);
            if (here < around * 2.0f) continue;

            const double a = std::log (levels[i - 1] + 1.0e-12), b = std::log (here), c = std::log (levels[i + 1] + 1.0e-12);
            const double bin = (double) i + 0.5 * (a - c) / (a - 2.0 * b + c - 1.0e-12);
            peaks.push_back ({ (float) (69.0 + 12.0 * std::log2 (bin * sampleRate / length / 440.0)), std::sqrt (here / loudest) });
        }

        result.push_back (std::move (peaks));
    }

    return result;
}

double findTuning (const std::vector<std::vector<Peak>>& peaks)
{
    double x = 0, y = 0;
    for (auto& frame : peaks)
        for (auto& p : frame)
            if (p.pitch > 48)                           // lower down the bins are too wide apart
            {
                x += p.level * std::cos (twoPi * p.pitch);
                y += p.level * std::sin (twoPi * p.pitch);
            }

    return std::atan2 (y, x) / twoPi * 100.0;
}

/** How much each note belongs to a key, from its root up. The minor one has both sevenths. */
constexpr Notes majorProfile { 5.0, 1.0, 3.5, 1.0, 4.5, 3.5, 1.0, 4.5, 1.0, 3.5, 1.0, 3.5 },
                minorProfile { 5.0, 1.0, 3.5, 4.5, 1.0, 3.5, 1.0, 4.5, 3.5, 1.0, 3.5, 2.0 };

double likeness (const Notes& notes, const Notes& profile, int root)
{
    const double meanNote = std::accumulate (notes.begin(), notes.end(), 0.0) / 12.0, meanProfile = std::accumulate (profile.begin(), profile.end(), 0.0) / 12.0;
    double xy = 0, xx = 1.0e-12, yy = 1.0e-12;

    for (int i = 0; i < 12; ++i)
    {
        const double x = notes[(std::size_t) ((root + i) % 12)] - meanNote, y = profile[(std::size_t) i] - meanProfile;
        xy += x * y; xx += x * x; yy += y * y;
    }

    return xy / std::sqrt (xx * yy);
}
}

std::optional<KeyEstimate> detectKey (const SampleBuffer& buffer)
{
    if (buffer.numFrames() == 0 || buffer.peak() <= 0) return {};
    const auto peaks = findPeaks (buffer);
    const double tuning = findTuning (peaks);
    Notes all {}, bass {}, opening {};
    double clear = 0, total = 1.0e-9;

    // The first bar or so with any notes.
    const auto isQuiet = [] (auto& frame) { return frame.size() < 3; };
    const auto starts = (std::size_t) (std::find_if_not (peaks.begin(), peaks.end(), isQuiet) - peaks.begin());
    const auto openingEnds = starts + (std::size_t) (1.5 * buffer.sampleRate() / (1 << octave) / hop);

    for (std::size_t i = 0; i < peaks.size(); ++i)
        for (auto& p : peaks[i])
        {
            const double pitch = p.pitch - tuning / 100.0, note = std::round (pitch), away = pitch - note;
            const double weight = p.level * std::max (0.0, 1.0 - 4.0 * away * away * 4.0);
            const auto place = (std::size_t) (((int) note % 12 + 12) % 12);
            total += p.level;
            clear += weight;
            all[place] += weight;
            if (440.0 * std::exp2 ((pitch - 69.0) / 12.0) < bassEnds) (i < openingEnds ? opening : bass)[place] += weight;
        }

    // Drums have peaks anywhere. Even with the tuning that suits them best only half of them are
    // near a note, against seven in ten and more in music with notes.
    if (clear < total * 0.58 || clear < 2.0) return {};

    for (std::size_t i = 0; i < 12; ++i) bass[i] += opening[i];
    const auto shareOf = [] (const Notes& notes, int note) { return notes[(std::size_t) note] / (std::accumulate (notes.begin(), notes.end(), 1.0e-9)); };
    double best = -10, second = -10;
    KeyEstimate result;

    for (int key = 0; key < 24; ++key)
    {
        const int root = key % 12;
        const bool isMinor = key >= 12;
        const auto& profile = isMinor ? minorProfile : majorProfile;

        // A minor key has the notes of its relative major. What tells them apart is where the bass
        // rests, and that music mostly begins at home.
        const double score = likeness (all, profile, root) + 0.7 * likeness (bass, profile, root) + 0.5 * shareOf (bass, root) + 0.3 * shareOf (opening, root);

        if (score > best) { second = best; best = score; result = { root, isMinor, tuning, 0 }; }
        else              second = std::max (second, score);
    }

    result.confidence = (float) std::clamp ((best - second) / 0.3, 0.0, 1.0);
    return result;
}
}
