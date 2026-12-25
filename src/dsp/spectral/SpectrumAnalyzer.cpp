#include "SpectrumAnalyzer.h"
#include "dsp/core/Math.h"

namespace spritz::dsp
{
namespace
{
constexpr float floorDb = -144.0f;
constexpr double lowest = 20.0, binsPerOctave = 12.0;
constexpr double crossover = 1000.0;
constexpr double attackSeconds = 0.030, releaseSeconds = 0.300;
}

float SpectrumAnalyzer::frequencyOf (int bin)       { return (float) (lowest * std::exp2 (bin / binsPerOctave)); }

void SpectrumAnalyzer::prepare (double sampleRate, float tiltPerOctave)
{
    rate = sampleRate;
    const int rateMultiple = rate > 100000 ? 4 : rate > 50000 ? 2 : 1;
    const int split = (int) std::lround (binsPerOctave * std::log2 (crossover / lowest));

    for (std::size_t i = 0; i < 2; ++i)
    {
        auto& r = resolutions[i];
        r.size = (i == 0 ? 8192 : 2048) * rateMultiple;
        r.hop = r.size / 4;
        r.firstBin = i == 0 ? 0 : split;
        r.lastBin = i == 0 ? split : numBins;
        r.attack = (float) onePoleCoefficient (attackSeconds, rate / r.hop);
        r.release = (float) onePoleCoefficient (releaseSeconds, rate / r.hop);
        r.fft = std::make_unique<Fft> (r.size);
        const auto size = (std::size_t) r.size;

        for (auto& h : r.history)
            h.resize (size);

        r.windowed.resize (size);
        r.spectrum.resize (size);
        r.power.resize (size / 2);
        r.window.resize (size);

        for (std::size_t n = 0; n < size; ++n)
            r.window[n] = (float) (0.5 - 0.5 * std::cos (twoPi * (double) n / (double) size));
    }

    for (int bin = 0; bin < numBins; ++bin)
        tilt[(std::size_t) bin] = tiltPerOctave * std::log2 (frequencyOf (bin) / 1000.0f);

    reset();
}

void SpectrumAnalyzer::reset()
{
    smoothed.fill (floorDb);

    for (auto& r : resolutions)
    {
        for (auto& h : r.history)
            std::fill (h.begin(), h.end(), 0.0f);

        r.position = 0;
        r.untilNext = r.hop;
    }
}

void SpectrumAnalyzer::push (std::span<const AudioTap::Frame> frames)
{
    for (auto& r : resolutions)
        for (const auto& frame : frames)
        {
            r.history[0][(std::size_t) r.position] = frame.left;
            r.history[1][(std::size_t) r.position] = frame.right;
            r.position = (r.position + 1) % r.size;

            if (--r.untilNext == 0)
            {
                analyze (r);
                r.untilNext = r.hop;
            }
        }
}

void SpectrumAnalyzer::analyze (Resolution& r)
{
    std::fill (r.power.begin(), r.power.end(), 0.0f);

    // The Hann window halves a sine's peak, and a real transform halves it again. The
    // two channels are averaged.
    const float scale = 0.5f * (4.0f / (float) r.size) * (4.0f / (float) r.size);

    for (const auto& history : r.history)
    {
        for (int i = 0; i < r.size; ++i)
            r.windowed[(std::size_t) i] = history[(std::size_t) ((r.position + i) % r.size)] * r.window[(std::size_t) i];

        r.fft->forward (r.windowed.data(), r.spectrum.data());

        for (std::size_t k = 1; k < r.power.size(); ++k)
            r.power[k] += scale * (r.spectrum[2 * k] * r.spectrum[2 * k] + r.spectrum[2 * k + 1] * r.spectrum[2 * k + 1]);
    }

    const double perHz = r.size / rate, halfStep = std::exp2 (0.5 / binsPerOctave);
    const auto last = (double) (r.power.size() - 1);

    for (int bin = r.firstBin; bin < r.lastBin; ++bin)
    {
        const double center = std::min (frequencyOf (bin) * perHz, last - 1.0);

        // Between two transform bins, read a straight line. Over many, take the highest.
        const auto below = (std::size_t) center;
        const auto fraction = (float) (center - (double) below);
        float power = r.power[below] + (r.power[below + 1] - r.power[below]) * fraction;

        for (auto k = (std::size_t) std::ceil (center / halfStep); (double) k < std::min (center * halfStep, last); ++k)
            power = std::max (power, r.power[k]);

        const float level = std::max (floorDb, 10.0f * std::log10 (std::max (power, 1.0e-20f)) + tilt[(std::size_t) bin]);
        float& shown = smoothed[(std::size_t) bin];
        shown += (level - shown) * (level > shown ? r.attack : r.release);
    }
}
}
