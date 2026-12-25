#include "BandLevels.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace spritz::dsp
{
float BandLevels::lowestOf (int band)       { return 20.0f * std::exp2 ((float) band / 3.0f); }

void BandLevels::prepare (double sampleRate)
{
    window.resize (size);
    windowed.resize (size);
    double power = 0;

    for (int i = 0; i < size; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * i / size);
        window[(std::size_t) i] = (float) w;
        power += w * w;
    }

    scale = 2.0 / (size * power);           // so that the bins of a signal add up to its mean square
    bandOfBin.assign (size / 2, -1);

    for (int bin = 1; bin < size / 2; ++bin)
        if (const double frequency = bin * sampleRate / size; frequency >= lowestOf (0) && frequency < highestOf (numBands - 1))
            bandOfBin[(std::size_t) bin] = std::clamp ((int) std::floor (3.0 * std::log2 (frequency / lowestOf (0))), 0, numBands - 1);

    for (auto& h : history) h.assign (size, 0.0f);
    for (auto& s : spectra) s.assign (size, 0.0f);
    measured.clear();
    left = right = cross = {};
    position = 0;
    untilNext = hop;
}

void BandLevels::process (const float* leftIn, const float* rightIn, int numSamples)
{
    for (int n = 0; n < numSamples; ++n)
    {
        history[0][(std::size_t) position] = leftIn[n];
        history[1][(std::size_t) position] = rightIn[n];
        position = (position + 1) % size;

        if (--untilNext == 0)
        {
            untilNext = hop;
            analyze();
        }
    }
}

void BandLevels::finish()
{
    const std::vector<float> silence (size - hop, 0.0f);
    process (silence.data(), silence.data(), (int) silence.size());
}

void BandLevels::analyze()
{
    for (std::size_t channel = 0; channel < 2; ++channel)
    {
        for (int i = 0; i < size; ++i)
            windowed[(std::size_t) i] = history[channel][(std::size_t) ((position + i) % size)] * window[(std::size_t) i];
        fft.forward (windowed.data(), spectra[channel].data());
    }

    std::array<double, numBands> frame {};

    for (std::size_t bin = 1; bin < size / 2; ++bin)
    {
        if (bandOfBin[bin] < 0) continue;
        const auto band = (std::size_t) bandOfBin[bin];
        const double lr = spectra[0][2 * bin], li = spectra[0][2 * bin + 1], rr = spectra[1][2 * bin], ri = spectra[1][2 * bin + 1];
        const double l = (lr * lr + li * li) * scale, r = (rr * rr + ri * ri) * scale;
        left[band] += l;
        right[band] += r;
        cross[band] += (lr * rr + li * ri) * scale;
        frame[band] += l + r;
    }

    auto& stored = measured.emplace_back();
    std::transform (frame.begin(), frame.end(), stored.begin(), [] (double e) { return (float) e; });
}

float BandLevels::correlation (int first, int last) const
{
    double l = 0, r = 0, both = 0;
    for (auto b = (std::size_t) first; b < (std::size_t) last; ++b) { l += left[b]; r += right[b]; both += cross[b]; }
    return l > 0 && r > 0 ? (float) (both / std::sqrt (l * r)) : 1.0f;
}

float BandLevels::sideShare() const
{
    double sum = 0, both = 0;
    for (std::size_t b = 0; b < numBands; ++b) { sum += left[b] + right[b]; both += cross[b]; }
    return sum > 0 ? (float) ((sum - 2.0 * both) / (2.0 * sum)) : 0.0f;
}

//==============================================================================
Masking maskingOf (const BandLevels& covered, const BandLevels& by, float gainOfCovered, float gainOfOther)
{
    constexpr double importantRange = 0.0631;       // bands within 12 dB of its strongest
    constexpr float playingRange = 0.00398f;        // moments within 24 dB of the loudest in a band
    constexpr float clearlyLouder = 2.0f;           // 3 dB
    constexpr float leastShare = 0.2f;

    double strongest = 0;
    for (int b = 0; b < BandLevels::numBands; ++b) strongest = std::max (strongest, covered.energy (b));
    if (strongest <= 0) return {};

    const auto frames = std::min (covered.frames().size(), by.frames().size());
    const float ratio = clearlyLouder * (gainOfCovered * gainOfCovered) / (gainOfOther * gainOfOther);

    Masking worst;
    int runStart = -1, playing = 0, hidden = 0;

    const auto endRun = [&] (int end)
    {
        if (runStart >= 0 && (float) hidden / (float) playing > worst.share)
            worst = { BandLevels::lowestOf (runStart), BandLevels::lowestOf (end), (float) hidden / (float) playing };
        runStart = -1;
        playing = hidden = 0;
    };

    for (int band = 0; band < BandLevels::numBands; ++band)
    {
        const auto b = (std::size_t) band;
        int playingHere = 0, hiddenHere = 0;

        if (covered.energy (band) >= strongest * importantRange)
        {
            float loudest = 0;
            for (std::size_t f = 0; f < frames; ++f) loudest = std::max (loudest, covered.frames()[f][b]);

            for (std::size_t f = 0; f < frames; ++f)
            {
                const float level = covered.frames()[f][b];
                if (level < loudest * playingRange || level <= 0) continue;
                ++playingHere;
                if (by.frames()[f][b] > level * ratio) ++hiddenHere;
            }
        }

        if (playingHere == 0 || (float) hiddenHere < leastShare * (float) playingHere)
        {
            endRun (band);
            continue;
        }

        if (runStart < 0) runStart = band;
        playing += playingHere;
        hidden += hiddenHere;
    }

    endRun (BandLevels::numBands);
    return worst;
}
}
