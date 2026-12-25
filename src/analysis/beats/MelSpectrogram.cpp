#include "MelSpectrogram.h"
#include "dsp/sample/SampleReader.h"
#include "dsp/core/Math.h"
#include "dsp/spectral/Fft.h"
#include <array>
#include <cstdint>

namespace spritz::analysis
{
namespace
{
constexpr int length = 1024, hop = 441, numBins = length / 2 + 1;

/** Slaney's mel scale: even up to 1 kHz and logarithmic above. */
constexpr double linearStep = 200.0 / 3.0, corner = 1000.0 / linearStep;
const double logStep = std::log (6.4) / 27.0;

double toMel (double hz)        { return hz < 1000 ? hz / linearStep : corner + std::log (hz / 1000.0) / logStep; }
double toHz (double mel)        { return mel < corner ? mel * linearStep : 1000.0 * std::exp (logStep * (mel - corner)); }

/** Edge 0 is the lower end of band 0, edge i + 1 the middle of band i. */
double edgeHz (int edge)
{
    const double low = toMel (MelSpectrogram::lowestHz), high = toMel (MelSpectrogram::highestHz);
    return toHz (low + (high - low) * edge / (MelSpectrogram::numBands + 1));
}

struct Triangle
{
    int first = 0;
    std::vector<float> weights;
};

std::vector<Triangle> makeTriangles()
{
    std::vector<Triangle> result (MelSpectrogram::numBands);

    for (int band = 0; band < MelSpectrogram::numBands; ++band)
    {
        const double from = edgeHz (band), middle = edgeHz (band + 1), to = edgeHz (band + 2);
        auto& triangle = result[(std::size_t) band];

        for (int bin = 0; bin < numBins; ++bin)
        {
            const double hz = bin * MelSpectrogram::sampleRate / length;
            const double weight = std::min ((hz - from) / (middle - from), (to - hz) / (to - middle));
            if (weight <= 0) continue;
            if (triangle.weights.empty()) triangle.first = bin;
            triangle.weights.push_back ((float) weight);
        }
    }

    return result;
}
}

double MelSpectrogram::centerOf (int band)      { return edgeHz (band + 1); }

MelSpectrogram MelSpectrogram::of (std::span<const float> mono)
{
    MelSpectrogram result;
    const auto count = (std::int64_t) mono.size();
    if (count <= length / 2) return result;

    const auto triangles = makeTriangles();
    dsp::Fft fft (length);
    dsp::AlignedVector windowed (length), bins (length);
    std::array<float, length> window;
    std::array<float, numBins> magnitudes;

    // The transform is scaled as an orthonormal one, by the root of its length.
    for (int i = 0; i < length; ++i)
        window[(std::size_t) i] = (float) ((0.5 - 0.5 * std::cos (dsp::twoPi * i / length)) / std::sqrt ((double) length));

    const auto numFrames = (std::size_t) (count / hop + 1);
    result.values.resize (numFrames * numBands);
    auto* out = result.values.data();

    for (std::size_t f = 0; f < numFrames; ++f)
    {
        const auto start = (std::int64_t) f * hop - length / 2;

        for (int i = 0; i < length; ++i)
        {
            // Both ends are mirrored.
            auto n = std::abs (start + i);
            if (n >= count) n = 2 * (count - 1) - n;
            windowed[(std::size_t) i] = mono[(std::size_t) n] * window[(std::size_t) i];
        }

        fft.forward (windowed.data(), bins.data());
        magnitudes.front() = std::abs (bins[0]);
        magnitudes.back() = std::abs (bins[1]);
        for (std::size_t bin = 1; bin + 1 < numBins; ++bin)
            magnitudes[bin] = std::sqrt (bins[2 * bin] * bins[2 * bin] + bins[2 * bin + 1] * bins[2 * bin + 1]);

        for (auto& triangle : triangles)
        {
            float sum = 0;
            for (std::size_t i = 0; i < triangle.weights.size(); ++i) sum += triangle.weights[i] * magnitudes[(std::size_t) triangle.first + i];
            *out++ = std::log1p (1000.0f * sum);
        }
    }

    return result;
}

MelSpectrogram MelSpectrogram::of (const dsp::SampleBuffer& sound)
{
    const double ratio = sound.sampleRate() / sampleRate;
    const dsp::SampleReader reader (sound);
    const auto speed = dsp::SampleReader::Speed::from (ratio);
    std::vector<float> mono ((std::size_t) ((double) sound.numFrames() / ratio));

    for (std::size_t i = 0; i < mono.size(); ++i)
    {
        const auto frame = reader.readSource ((double) i * ratio, speed);
        mono[i] = 0.5f * (frame.left + frame.right);
    }

    return of (mono);
}
}
