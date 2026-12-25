#include "SoundProfile.h"
#include "dsp/dynamics/LoudnessMeter.h"
#include "dsp/dynamics/TruePeak.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace spritz::dsp
{
namespace
{
using Audio = std::span<const float>;

float decibels (double gain)            { return (float) (20.0 * std::log10 (std::max (gain, 1.0e-6))); }
float powerDecibels (double power)      { return (float) (10.0 * std::log10 (std::max (power, 1.0e-12))); }

void measureLevel (SoundProfile& p, Audio left, Audio right, double rate)
{
    LoudnessMeter meter;
    TruePeakMeter peaks;
    meter.prepare (rate);
    peaks.prepare (rate);
    double squares = 0, highest = 0;
    float truePeak = 0;
    std::array<double, 2> sums {};

    // The true peak meter looks ahead, so the end needs some silence behind it.
    std::vector<float> l (left.begin(), left.end()), r (right.begin(), right.end());
    l.resize (l.size() + 2 * TruePeakDetector::latency);
    r.resize (l.size());

    for (std::size_t start = 0; start < l.size();)
    {
        const int n = (int) std::min<std::size_t> ({ 512, l.size() - start, (std::size_t) meter.samplesUntilUpdate() });
        if (meter.process (&l[start], &r[start], n)) p.loudness = std::max (p.loudness, meter.momentary());
        peaks.process (&l[start], &r[start], n);
        truePeak = std::max (truePeak, peaks.value());
        start += (std::size_t) n;
    }

    for (std::size_t i = 0; i < left.size(); ++i)
    {
        squares += 0.5 * ((double) left[i] * left[i] + (double) right[i] * right[i]);
        highest = std::max ({ highest, (double) std::abs (left[i]), (double) std::abs (right[i]) });
        sums[0] += left[i];
        sums[1] += right[i];
    }

    const auto count = (double) std::max<std::size_t> (left.size(), 1);
    p.truePeak = std::max (decibels (truePeak), decibels (highest));
    p.crest = highest > 0 ? decibels (highest) - powerDecibels (squares / count) : 0.0f;
    p.dc = decibels (std::max (std::abs (sums[0]), std::abs (sums[1])) / count);
}

/** The level after each millisecond, as long as there is a whole window to measure. */
std::vector<float> envelopeOf (Audio left, Audio right, double rate, double windowSeconds)
{
    const auto step = (std::size_t) (rate * 0.001), window = (std::size_t) (rate * windowSeconds);
    std::vector<double> sum (left.size() + 1);
    for (std::size_t i = 0; i < left.size(); ++i)
        sum[i + 1] = sum[i] + 0.5 * ((double) left[i] * left[i] + (double) right[i] * right[i]);

    std::vector<float> envelope;
    for (std::size_t at = 0; at == 0 || at + window <= left.size(); at += step)
        envelope.push_back ((float) std::sqrt (std::max (0.0, sum[std::min (at + window, left.size())] - sum[at]) / (double) window));
    return envelope;
}

/** How a curve goes up and down around its own trend. */
SoundMovement movementOf (std::vector<float> curve, double stepSeconds)
{
    const auto n = curve.size();
    if ((double) n * stepSeconds < 0.3) return {};

    double meanX = 0.5 * (double) (n - 1), meanY = 0, xy = 0, xx = 0;
    for (auto y : curve) meanY += y / (double) n;
    for (std::size_t i = 0; i < n; ++i) { xy += ((double) i - meanX) * (curve[i] - meanY); xx += ((double) i - meanX) * ((double) i - meanX); }

    double energy = 0;
    for (std::size_t i = 0; i < n; ++i)
    {
        curve[i] = (float) (curve[i] - meanY - xy / xx * ((double) i - meanX));
        energy += (double) curve[i] * curve[i];
    }

    SoundMovement movement;
    movement.depth = (float) (2.0 * std::numbers::sqrt2 * std::sqrt (energy / (double) n));

    // The first lag at which the curve clearly repeats itself, once it has first turned away.
    const auto similarity = [&] (std::size_t lag)
    {
        double product = 0, a = 0, b = 0;
        for (std::size_t i = 0; i + lag < n; ++i)
        {
            product += (double) curve[i] * curve[i + lag];
            a += (double) curve[i] * curve[i];
            b += (double) curve[i + lag] * curve[i + lag];
        }
        return a > 0 && b > 0 ? product / std::sqrt (a * b) : 0.0;
    };

    bool hasTurned = false;
    double before = 1, current = 1;
    for (std::size_t lag = 1; lag <= n * 2 / 3; ++lag)
    {
        const double next = similarity (lag);
        if (hasTurned && current > 0.6 && current >= before && current > next)
        {
            movement.rate = (float) (1.0 / ((double) (lag - 1) * stepSeconds));
            break;
        }
        hasTurned = hasTurned || next < 0.2;
        before = current;
        current = next;
    }

    return movement;
}

void measureShape (SoundProfile& p, Audio left, Audio right, double rate)
{
    const auto fast = envelopeOf (left, right, rate, 0.005);
    const auto highest = std::max_element (fast.begin(), fast.end());
    if (highest == fast.end() || *highest <= 0) return;

    // The first time it gets there, so that slow beating later on doesn't count as attack.
    const auto top = std::find_if (fast.begin(), fast.end(), [&] (float x) { return x >= 0.9f * *highest; });
    const auto bottom = std::find_if (fast.begin(), top, [&] (float x) { return x >= 0.1f * *highest; });
    p.attack = (float) (top - bottom) * 0.001f;

    const auto fallsBy = [&] (float decibelsDown) -> std::optional<float>
    {
        const float limit = *highest * std::pow (10.0f, -decibelsDown / 20.0f);
        const auto last = std::find_if (fast.rbegin(), fast.rend(), [&] (float x) { return x > limit; });
        if (last == fast.rbegin()) return {};
        return (float) std::max<std::ptrdiff_t> (0, last.base() - top) * 0.001f;
    };
    p.fallsBy20 = fallsBy (20);
    p.fallsBy60 = fallsBy (60);

    // Movement is what happens in the held part, where the level is within 30 dB of its highest.
    const auto smooth = envelopeOf (left, right, rate, 0.03);
    std::vector<float> curve;
    for (auto i = (std::size_t) (top - fast.begin()); i < smooth.size() && smooth[i] > 0.0316f * *highest; i += 10)
        curve.push_back (decibels (smooth[i]));
    p.levelMovement = movementOf (std::move (curve), 0.01);

    float last = 0;
    for (auto i = left.size() - std::min (left.size(), (std::size_t) (rate * 0.01)); i < left.size(); ++i)
        last = std::max ({ last, std::abs (left[i]), std::abs (right[i]) });
    p.end = decibels (last);
}

/** The average place of the energy on a scale of octaves. */
template <class Energies, class Frequency>
float centerOf (const Energies& energies, Frequency frequencyOf)
{
    double sum = 0, total = 0;
    for (std::size_t b = 0; b < energies.size(); ++b)
    {
        sum += energies[b] * std::log2 (frequencyOf (b));
        total += energies[b];
    }
    return total > 1.0e-12 ? (float) std::exp2 (sum / total) : 0.0f;
}

void measureSpectrum (SoundProfile& p, Audio left, Audio right, double rate)
{
    BandLevels levels;
    levels.prepare (rate);
    levels.process (left.data(), right.data(), (int) left.size());
    levels.finish();

    std::array<double, BandLevels::numBands> energies {};
    for (int b = 0; b < BandLevels::numBands; ++b)
    {
        energies[(std::size_t) b] = levels.energy (b);
        p.bands[(std::size_t) b] = powerDecibels (levels.energy (b) / (double) std::max<std::size_t> (levels.frames().size(), 1));
    }

    p.center = centerOf (energies, [] (std::size_t b) { return (double) BandLevels::lowestOf ((int) b) * std::exp2 (1.0 / 6.0); });
    p.side = levels.sideShare();
    p.monoLoss = -powerDecibels (std::max (1.0e-6, 1.0 - (double) p.side));
    p.lowCorrelation = levels.correlation (0, 8);       // up to 127 Hz

    // The strongest partial, exact to about a hertz.
    constexpr int size = 32768;
    Fft fft { size };
    AlignedVector in (size), spectrum (size);
    std::vector<double> power ((std::size_t) size / 2);
    for (std::size_t start = 0; start < left.size(); start += size / 2)
    {
        for (std::size_t i = 0; i < size; ++i)
            in[i] = start + i < left.size() ? (0.5f - 0.5f * (float) std::cos (2.0 * std::numbers::pi * (double) i / size)) * 0.5f * (left[start + i] + right[start + i]) : 0.0f;
        fft.forward (in.data(), spectrum.data());
        for (std::size_t bin = 1; bin < power.size(); ++bin)
            power[bin] += (double) spectrum[2 * bin] * spectrum[2 * bin] + (double) spectrum[2 * bin + 1] * spectrum[2 * bin + 1];
    }
    const auto lowest = (std::size_t) (18.0 * size / rate);
    p.strongestPartial = (float) ((double) (std::max_element (power.begin() + (std::ptrdiff_t) lowest, power.end()) - power.begin()) * rate / size);

    // The center over time needs shorter frames than the bands have.
    constexpr int shortSize = 2048, hop = 480;
    Fft shortFft { shortSize };
    std::vector<float> centers;
    std::vector<double> bins ((std::size_t) shortSize / 2);
    double loudest = 0;
    std::vector<double> levelsOverTime;
    for (std::size_t start = 0; start + shortSize <= left.size(); start += hop)
    {
        for (std::size_t i = 0; i < shortSize; ++i)
            in[i] = (0.5f - 0.5f * (float) std::cos (2.0 * std::numbers::pi * (double) i / shortSize)) * 0.5f * (left[start + i] + right[start + i]);
        shortFft.forward (in.data(), spectrum.data());
        double total = 0;
        bins[0] = 0;
        for (std::size_t bin = 1; bin < bins.size(); ++bin)
            total += bins[bin] = (double) spectrum[2 * bin] * spectrum[2 * bin] + (double) spectrum[2 * bin + 1] * spectrum[2 * bin + 1];
        loudest = std::max (loudest, total);
        levelsOverTime.push_back (total);
        centers.push_back (centerOf (bins, [&] (std::size_t bin) { return std::max<double> ((double) bin, 0.5) * rate / shortSize; }));
    }

    std::vector<float> curve;
    bool isPlaying = false;
    for (std::size_t i = 0; i < centers.size(); ++i)
    {
        if (levelsOverTime[i] < loudest * 1.0e-6) centers[i] = 0;
        if (levelsOverTime[i] < loudest * 0.001 || centers[i] <= 0) { if (isPlaying) break; continue; }
        isPlaying = true;
        curve.push_back (std::log2 (centers[i]));
    }
    p.centerMovement = movementOf (std::move (curve), hop / rate);

    for (std::size_t i = 0; i < p.centerAt.size(); ++i)
        if (const auto frame = (std::size_t) std::max (0.0, (SoundProfile::centerTimes[i] * rate - shortSize / 2) / hop); frame < centers.size())
            p.centerAt[i] = centers[frame];
}

/** A click bends the wave more sharply than anything near it does. A saw bends sharply too, but once
    in every cycle, so the wave is compared with a few cycles of the lowest notes on either side. */
void findClicks (SoundProfile& p, Audio left, Audio right, double rate, std::span<const double> onsets)
{
    constexpr std::size_t around = 70, own = 2;         // milliseconds
    constexpr float sharper = 4.0f, audible = 0.004f;
    const auto step = (std::size_t) (rate * 0.001);
    std::vector<float> bends;

    for (std::size_t start = 0; start < left.size(); start += step)
    {
        float highest = 0;
        for (auto i = std::max<std::size_t> (start, 3); i < std::min (start + step, left.size()); ++i)
            for (auto& x : { left, right })
                highest = std::max (highest, std::abs (x[i] - 3.0f * x[i - 1] + 3.0f * x[i - 2] - x[i - 3]));
        bends.push_back (highest);
    }

    double last = -1;
    for (std::size_t i = 0; i < bends.size(); ++i)
    {
        const double seconds = (double) i * 0.001;
        if (bends[i] < audible || seconds - last < 0.02) continue;
        if (std::any_of (onsets.begin(), onsets.end(), [&] (double at) { return seconds > at - 0.003 && seconds < at + 0.06; })) continue;

        float nearby = 0;
        for (auto k = i - std::min (i, around); k < std::min (i + around, bends.size()); ++k)
            if (k + own < i || k > i + own) nearby = std::max (nearby, bends[k]);
        if (bends[i] > sharper * nearby) p.clicks.push_back (last = seconds);
    }
}
}

SoundProfile profileOf (Audio left, Audio right, double rate, std::span<const double> onsets)
{
    SoundProfile p;
    if (left.empty()) return p;
    measureLevel (p, left, right, rate);
    measureShape (p, left, right, rate);
    measureSpectrum (p, left, right, rate);
    findClicks (p, left, right, rate, onsets);
    p.pitch = detectRootPitch (*SampleBuffer::create (left, right, rate));
    return p;
}

//==============================================================================
SoundSpectra::SoundSpectra (Audio left, Audio right, double rate, float loudness)
{
    constexpr std::array sizes { 512, 2048, 8192 };
    constexpr float reference = -20;                    // LUFS
    const float gain = 0.5f * std::pow (10.0f, (reference - std::max (loudness, -80.0f)) / 20.0f);
    const auto mel = [] (double hz) { return std::log1p (hz / 700.0); };
    const double lowest = mel (25), highest = mel (18000);

    for (std::size_t scale = 0; scale < sizes.size(); ++scale)
    {
        const auto size = (std::size_t) sizes[scale];
        Fft fft { (int) size };
        AlignedVector window (size), in (size), spectrum (size);
        std::vector<int> bandOf (size / 2, -1);
        for (std::size_t i = 0; i < size; ++i) window[i] = 0.5f - 0.5f * (float) std::cos (2.0 * std::numbers::pi * (double) i / (double) size);
        for (std::size_t bin = 1; bin < bandOf.size(); ++bin)
            if (const double hz = (double) bin * rate / (double) size; hz >= 25 && hz < 18000)
                bandOf[bin] = std::min (numBands - 1, (int) ((mel (hz) - lowest) / (highest - lowest) * numBands));

        const float toPower = 4.0f / ((float) size * (float) size * 0.375f * 4.0f);

        for (std::size_t start = 0; start < left.size(); start += size / 2)
        {
            for (std::size_t i = 0; i < size; ++i)
                in[i] = start + i < left.size() ? gain * (left[start + i] + right[start + i]) * window[i] : 0.0f;
            fft.forward (in.data(), spectrum.data());

            Frame frame {};
            for (std::size_t bin = 1; bin < bandOf.size(); ++bin)
                if (bandOf[bin] >= 0) frame[(std::size_t) bandOf[bin]] += spectrum[2 * bin] * spectrum[2 * bin] + spectrum[2 * bin + 1] * spectrum[2 * bin + 1];
            for (auto& x : frame) x = 10.0f * std::log10 (x * toPower + 1.0e-7f);
            scales[scale].push_back (frame);
        }
    }
}

float distance (const SoundSpectra& a, const SoundSpectra& b)
{
    double total = 0;

    for (std::size_t scale = 0; scale < a.scales.size(); ++scale)
    {
        double sum = 0, weights = 0;
        for (std::size_t t = 0; t < std::min (a.scales[scale].size(), b.scales[scale].size()); ++t)
            for (std::size_t band = 0; band < SoundSpectra::numBands; ++band)
            {
                // Quiet parts count little, and silence in both not at all.
                const float x = a.scales[scale][t][band], y = b.scales[scale][t][band];
                const float weight = std::max (0.0f, (std::max (x, y) + 70.0f) / 70.0f);
                sum += weight * std::abs (x - y);
                weights += weight;
            }
        total += weights > 0 ? sum / weights : 0;
    }

    return (float) (total / (double) a.scales.size());
}
}
