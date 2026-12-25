#include "SpectralGain.h"
#include "dsp/core/FastMath.h"
#include "dsp/core/Math.h"

namespace spritz::dsp
{
namespace
{
constexpr int baseHop = 256, baseLongSize = 8192;       // up to 50 kHz, and twice as long up to 100 kHz
constexpr double blendFromHz = 500, blendToHz = 1000;   // from the longer detector to the shorter
constexpr double mostSlowedHz = 40;                     // below it, times don't get any longer
constexpr float silence = 1.0e-12f;                     // added to the power, so that it sticks out nowhere
}

void SpectralGain::Detector::prepare (int size, int numBins, double bandwidth)
{
    fft = std::make_unique<Fft> (size);
    window.resize ((std::size_t) size);
    frame.resize ((std::size_t) size);

    for (auto& spectrum : spectra)
        spectrum.resize ((std::size_t) size);

    for (int i = 0; i < size; ++i)
        window[(std::size_t) i] = (float) (0.5 - 0.5 * std::cos (twoPi * i / size));

    const int last = size / 2;
    const auto rangeAround = [&] (int bin, double octaves)
    {
        const double edge = std::exp2 (0.5 * octaves);
        const int first = std::min ((int) (bin / edge), last - 1);
        return Range { first, std::clamp ((int) (bin * edge) + 1, first + 1, last) };
    };

    narrow.clear();
    wide.clear();

    for (int bin = 0; bin < numBins; ++bin)
    {
        narrow.push_back (rangeAround (bin, bandwidth));
        wide.push_back (rangeAround (bin, 1.0));
    }

    sums.assign ((std::size_t) wide.back().last + 1, 0.0);
}

void SpectralGain::Detector::measure (std::size_t channel, const float* audio)
{
    for (std::size_t i = 0; i < frame.size(); ++i)
        frame[i] = audio[i] * window[i];

    fft->forward (frame.data(), spectra[channel].data());
}

void SpectralGain::Detector::sumPower()
{
    const float* l = spectra[0].data();
    const float* r = spectra[1].data();
    sums[1] = l[0] * l[0] + r[0] * r[0] + silence;

    for (std::size_t bin = 1; bin + 1 < sums.size(); ++bin)
    {
        const auto re = 2 * bin, im = re + 1;
        sums[bin + 1] = sums[bin] + (double) (l[re] * l[re] + l[im] * l[im] + r[re] * r[re] + r[im] * r[im] + silence);
    }
}

float SpectralGain::Detector::excessDb (int bin) const
{
    const auto mean = [this] (Range range)
    {
        return (float) ((sums[(std::size_t) range.last] - sums[(std::size_t) range.first]) / (range.last - range.first));
    };

    // The limit keeps the logarithm in its range.
    return 3.01029996f * fastLog2 (std::max (1.0e-6f, mean (narrow[(std::size_t) bin]) / mean (wide[(std::size_t) bin])));
}

void SpectralGain::prepare (double sampleRate, double bandwidth)
{
    rate = sampleRate;
    const int scale = sampleRate > 100000.0 ? 4 : sampleRate > 50000.0 ? 2 : 1;
    hop = baseHop * scale;
    longSize = baseLongSize * scale;

    const double binHz = rate / longSize;
    const int firstShort = binRatio * (int) std::ceil (blendToHz / binHz / binRatio);
    points.clear();

    for (int bin = 0; bin <= longSize / 2; bin += bin < firstShort ? 1 : binRatio)
    {
        const double hz = bin * binHz;
        const double share = (std::max (hz, 1.0) - blendFromHz) / (blendToHz - blendFromHz);
        points.push_back ({ hz, bin, (float) std::clamp (share, 0.0, 1.0), 1.0f, 0.0f, 0.0f, 0.0f });
    }

    longDetector.prepare (longSize, firstShort, bandwidth);
    shortDetector.prepare (longSize / binRatio, longSize / binRatio / 2 + 1, bandwidth);

    for (auto& channel : history)
        channel.assign ((std::size_t) (longSize + hop), 0.0f);

    filter.prepare (hop, longSize);
    setSettings (settings);
    reset();
}

void SpectralGain::reset()
{
    for (auto& channel : history)
        std::fill (channel.begin(), channel.end(), 0.0f);

    for (auto* detector : { &longDetector, &shortDetector })
        for (auto& spectrum : detector->spectra)
            std::fill (spectrum.begin(), spectrum.end(), 0.0f);

    for (auto& point : points)
        point.reduction = 0.0f;

    filter.reset();
    position = 0;
}

void SpectralGain::setSettings (const Settings& newSettings)
{
    settings = newSettings;

    for (auto& point : points)
    {
        const double slowed = std::max (point.hz, mostSlowedHz), seconds = hop / rate;
        point.attack = (float) onePoleCoefficient (std::max (settings.attackSeconds, 3.0 / slowed) / seconds, 1.0);
        point.release = (float) onePoleCoefficient (std::max (settings.releaseSeconds, 6.0 / slowed) / seconds, 1.0);
    }
}

void SpectralGain::process (float* left, float* right, int numSamples)
{
    const int stepLength = hop / numSteps;

    for (int done = 0; done < numSamples;)
    {
        const int n = std::min (numSamples - done, stepLength - position % stepLength);
        const std::array<float*, 2> audio { left + done, right + done };

        for (std::size_t c = 0; c < 2; ++c)
            std::copy_n (audio[c], n, history[c].begin() + longSize + position);

        position += n;
        done += n;

        if (position % stepLength == 0)
            work (position / stepLength - 1);

        filter.process (audio[0], audio[1], n);

        if (position < hop)
            continue;

        for (auto& channel : history)
            std::copy (channel.begin() + hop, channel.end(), channel.begin());

        position = 0;
    }
}

/** The steps of a hop, arranged so that they take about the same time. */
void SpectralGain::work (int step)
{
    switch (step)
    {
        case 0:
        case 1:
            longDetector.measure ((std::size_t) step, history[(std::size_t) step].data());
            break;

        case 2:
            for (std::size_t c = 0; c < 2; ++c)
                shortDetector.measure (c, history[c].data() + longSize - longSize / binRatio);

            updateReductions();
            break;

        case 3:
            updateCurve();
            break;

        default:
            filter.work (step - 4);
            break;
    }
}

void SpectralGain::updateReductions()
{
    longDetector.sumPower();
    shortDetector.sumPower();

    for (auto& point : points)
    {
        float excess = 0.0f;

        if (point.shortShare < 1.0f)
            excess += (1.0f - point.shortShare) * longDetector.excessDb (point.bin);

        if (point.shortShare > 0.0f)
            excess += point.shortShare * shortDetector.excessDb (point.bin / binRatio);

        // In this order the comparisons turn a value that isn't a number into zero.
        const float wanted = std::min (settings.maxCutDb, std::max (0.0f, settings.depth * point.weight * (excess - settings.selectivityDb)));
        point.reduction += (wanted - point.reduction) * (wanted > point.reduction ? point.attack : point.release);
    }
}

void SpectralGain::updateCurve()
{
    constexpr float logPerDb = -0.115129255f;
    float* curve = filter.logGains();

    for (std::size_t i = 0; i + 1 < points.size(); ++i)
    {
        const int first = points[i].bin, count = points[i + 1].bin - first;
        const float from = logPerDb * points[i].reduction, to = logPerDb * points[i + 1].reduction;
        const float slope = (to - from) / (float) count;

        for (int k = 0; k < count; ++k)
            curve[first + k] = from + slope * (float) k;
    }

    curve[points.back().bin] = logPerDb * points.back().reduction;
}

float SpectralGain::reductionAt (double hz) const
{
    const auto after = std::lower_bound (points.begin(), points.end(), hz, [] (const Point& p, double x) { return p.hz < x; });
    return after == points.end() ? points.back().reduction : after->reduction;
}
}
