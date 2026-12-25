#include "critic/measure/Harmony.h"
#include "dsp/core/Math.h"
#include <algorithm>

namespace spritz::critic
{
namespace
{
constexpr int size = 8192, hop = 4096;          // 5 Hz from bin to bin, less than a semitone at 100 Hz
constexpr double lowest = 100, highest = 2500;

struct Notes
{
    std::array<double, 12> classes {};          // add up to 1
    double level = 0;                           // mean square of everything between lowest and highest
    double tonality = 0;                        // the part of it that is in notes, 0 to 1
};

/** Adds up the notes of a moment. Only peaks of the spectrum count, which leaves drums out. */
class NoteMeter
{
public:
    explicit NoteMeter (double sampleRate) : rate (sampleRate)
    {
        for (int i = 0; i < size; ++i) window[(std::size_t) i] = (float) (0.5 - 0.5 * std::cos (dsp::twoPi * (i + 0.5) / size));
    }

    void add (const engine::RenderResult::Stereo& sound, Frame start, Notes& notes)
    {
        for (std::size_t i = 0; i < (std::size_t) size; ++i)
            x[i] = 0.5f * (sound[0][(std::size_t) start + i] + sound[1][(std::size_t) start + i]) * window[i];
        fft.forward (x.data(), spectrum.data());

        const auto first = (std::size_t) std::lround (lowest * size / rate), last = (std::size_t) std::lround (highest * size / rate);
        for (std::size_t bin = first - 3; bin <= last + 3; ++bin)
            power[bin] = (double) spectrum[2 * bin] * spectrum[2 * bin] + (double) spectrum[2 * bin + 1] * spectrum[2 * bin + 1];

        double all = 0, inPeaks = 0;
        for (std::size_t bin = first; bin <= last; ++bin)
        {
            all += power[bin];
            const double p = power[bin], l = power[bin - 1], r = power[bin + 1];
            if (p <= l || p < r || p < 6 * std::min (power[bin - 3], power[bin + 3])) continue;

            const double a = std::log (l + 1.0e-20), b = std::log (p + 1.0e-20), c = std::log (r + 1.0e-20);
            const double place = (double) bin + (a + c < 2 * b ? 0.5 * (a - c) / (a - 2 * b + c) : 0);
            const double pitch = 69 + 12 * std::log2 (place * rate / size / 440);
            const double nearest = std::round (pitch), off = std::abs (pitch - nearest);
            const auto pitchClass = (std::size_t) (((int) nearest % 12 + 12) % 12), other = (pitchClass + (pitch > nearest ? 1u : 11u)) % 12;

            // The fourth root lets quiet notes count too. What a scale consists of matters, not what is loud.
            const double energy = l + p + r, weight = std::sqrt (std::sqrt (energy));
            inPeaks += energy;
            notes.classes[pitchClass] += weight * (1 - off);
            notes.classes[other] += weight * off;
        }

        notes.level += all;
        notes.tonality += inPeaks;
    }

private:
    double rate;
    dsp::Fft fft { size };
    dsp::AlignedVector window = dsp::AlignedVector ((std::size_t) size), x = window, spectrum = window;
    std::vector<double> power = std::vector<double> ((std::size_t) size / 2);
};

std::vector<Notes> notesOf (const Scene& scene, const Side& side)
{
    std::vector<Notes> bars ((std::size_t) scene.bars());
    if (side.sound == nullptr) return bars;
    NoteMeter meter (scene.rate());

    for (Frame at = 0; at + size <= (Frame) (*side.sound)[0].size(); at += hop)
    {
        const double beat = scene.beatAt ((double) at + size / 2);
        const auto bar = (std::ptrdiff_t) std::floor ((beat - scene.firstBeat) / 4);
        if (bar < 0 || bar >= (std::ptrdiff_t) bars.size() || beat < 0 || beat > scene.end) continue;
        meter.add (*side.sound, at, bars[(std::size_t) bar]);
    }

    for (auto& b : bars)
    {
        double sum = 0;
        for (const double c : b.classes) sum += c;
        if (sum > 0) for (auto& c : b.classes) c /= sum;
        b.tonality = b.level > 0 ? b.tonality / b.level : 0;
    }
    return bars;
}

/** Whether a track plays notes in a bar and the mix lets them through. Drums have peaks in their spectrum too,
    so the sound alone can't tell. */
bool playsNotes (const Scene& scene, const Side& side, const Notes& notes, int bar)
{
    constexpr double tonal = 0.2, heard = 0.1;
    if (notes.tonality < tonal) return false;

    const double beat = scene.firstBeat + bar * 4 + 2;
    const auto at = (std::ptrdiff_t) std::floor (side.trackBeatAt (scene.start + beat) / 4);
    const auto& activity = side.analysis().stemActivity;
    const auto plays = [&] (Stem stem, engine::DeckParam gain)
    {
        const bool isActive = at < 0 || at >= (std::ptrdiff_t) activity.size() || activity[(std::size_t) at][(std::size_t) stem] > 0.2f;
        return isActive && (! side.hasStems() || scene.value (side, gain, beat) > heard);
    };

    return plays (Stem::melody, engine::DeckParam::melody) || plays (Stem::vocals, engine::DeckParam::vocals)
        || (plays (Stem::bass, engine::DeckParam::bass) && scene.value (side, engine::DeckParam::low, beat) > heard);
}

double correlation (const std::array<double, 12>& a, const std::array<double, 12>& b)
{
    double meanA = 0, meanB = 0, ab = 0, aa = 0, bb = 0;
    for (std::size_t i = 0; i < 12; ++i) { meanA += a[i] / 12; meanB += b[i] / 12; }
    for (std::size_t i = 0; i < 12; ++i)
    {
        ab += (a[i] - meanA) * (b[i] - meanB);
        aa += (a[i] - meanA) * (a[i] - meanA);
        bb += (b[i] - meanB) * (b[i] - meanB);
    }
    return aa > 0 && bb > 0 ? ab / std::sqrt (aa * bb) : 0;
}
}

Harmony measureHarmony (const Heard& heard)
{
    constexpr double covered = 12;              // dB: quieter than that it is part of the background

    const auto& scene = heard.scene;
    const auto a = notesOf (scene, scene.out), b = notesOf (scene, scene.in);
    std::array<double, 12> allOfA {}, allOfB {};
    Harmony result;

    // All bars together, as a chord by itself says little about a key.
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        if (! playsNotes (scene, scene.out, a[i], (int) i) || ! playsNotes (scene, scene.in, b[i], (int) i)) continue;
        if (std::abs (toDb (a[i].level * a[i].tonality / (b[i].level * b[i].tonality))) > covered) continue;

        for (std::size_t k = 0; k < 12; ++k) { allOfA[k] += a[i].classes[k]; allOfB[k] += b[i].classes[k]; }
        if (result.bars++ == 0) result.first = (int) i;
        result.last = (int) i + 1;
    }

    if (result.bars > 0) result.strangeness = 0.5 - 0.5 * correlation (allOfA, allOfB);
    return result;
}
}
