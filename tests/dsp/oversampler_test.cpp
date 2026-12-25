#include "DeviceTests.h"
#include "Spectrum.h"
#include "dsp/core/FastMath.h"
#include "dsp/resample/Oversampler.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;

namespace
{
Stereo roundTrip (const Oversampler::Options& options, Stereo audio, int blockSize)
{
    Oversampler oversampler;
    oversampler.prepare (options);

    for (std::size_t start = 0; start < audio.size(); start += (std::size_t) blockSize)
    {
        const int n = (int) std::min ((std::size_t) blockSize, audio.size() - start);
        oversampler.up (audio.left.data() + start, audio.right.data() + start, n);
        oversampler.down (audio.left.data() + start, audio.right.data() + start, n);
    }

    return audio;
}
}

TEST_CASE ("fast math stays close to the standard library", "[dsp]")
{
    double logError = 0, expError = 0, tanhError = 0;

    for (float x = 1.0e-7f; x < 1.0e6f; x *= 1.0001f)
        logError = std::max (logError, std::abs ((double) fastGainToDb (x) - 20.0 * std::log10 ((double) x)));

    for (float x = -120.0f; x < 120.0f; x += 0.0007f)
        expError = std::max (expError, std::abs (fastExp2 (x) / std::exp2 ((double) x) - 1.0));

    for (float x = -20.0f; x < 20.0f; x += 0.0003f)
        tanhError = std::max (tanhError, std::abs (fastTanh (x) - std::tanh ((double) x)));

    CHECK (logError < 2.0e-5);
    CHECK (expError < 3.0e-7);
    CHECK (tanhError < 3.0e-7);
}

TEST_CASE ("an oversampled round trip is transparent up to 20 kHz", "[dsp][oversampler]")
{
    using Filter = Oversampler::Filter;
    const double rate = GENERATE (44100.0, 48000.0, 96000.0);
    const int factor = GENERATE (1, 2, 4, 8, 16);
    const auto filter = GENERATE (Filter::lowLatency, Filter::linearPhase);
    const Oversampler::Options options { factor, filter, rate, 512, 0 };
    Oversampler oversampler;
    oversampler.prepare (options);
    INFO ("rate " << rate << " factor " << factor << " linear " << (filter == Filter::linearPhase)
                  << " latency " << oversampler.latencySamples());

    constexpr std::size_t size = 16384;

    for (double hz : { 50.0, 1000.0, 10000.0, 19900.0 })
    {
        const auto bin = exactBin (hz, rate, size);
        const auto input = sine ((double) bin * rate / size, 0.5f, rate, size * 2);
        const auto output = roundTrip (options, input, 512);
        const auto spectrum = spectrumDb (output.left.data() + size, size);
        CHECK (spectrum[bin] == Catch::Approx (-6.0206).margin (0.001));
        CHECK (worstAliasDb (spectrum, bin, rate) < -95.0);

        if (filter == Filter::linearPhase || hz < 100.0)
        {
            double error = 0;
            for (std::size_t i = size; i < size * 2; ++i)
                error = std::max (error, (double) std::abs (output.left[i] - input.left[i - (std::size_t) oversampler.latencySamples()]));
            CHECK (20.0 * std::log10 (error + 1.0e-12) < (filter == Filter::linearPhase ? -100.0 : -90.0));
        }
    }

    const auto input = noise (0.5f, 5000);
    CHECK (differenceDb (roundTrip (options, input, 512), roundTrip (options, input, 7)) < -120.0);
}

TEST_CASE ("images are filtered out at the high rate", "[dsp][oversampler]")
{
    const auto filter = GENERATE (Oversampler::Filter::lowLatency, Oversampler::Filter::linearPhase);
    constexpr std::size_t size = 8192;
    constexpr int factor = 8;
    Oversampler oversampler;
    oversampler.prepare ({ factor, filter, 48000, (int) size, 0 });
    const auto bin = exactBin (19000, 48000, size);
    const auto input = sine ((double) bin * 48000 / size, 1.0f, 48000, size);
    oversampler.up (input.left.data(), input.right.data(), (int) size);
    const auto high = oversampler.up (input.left.data(), input.right.data(), (int) size);
    const auto spectrum = spectrumDb (high.left, size * factor);

    for (std::size_t k = 0; k < spectrum.size(); ++k)
        if (k != bin && spectrum[k] > -94.0)
            FAIL_CHECK ("image at bin " << k << ": " << spectrum[k]);
}

TEST_CASE ("oversampler latency includes the process inside it", "[dsp][oversampler]")
{
    for (int innerDelay : { 0, 1, 4, 9 })
    {
        Oversampler oversampler;
        oversampler.prepare ({ 4, Oversampler::Filter::linearPhase, 48000, 1024, innerDelay });
        Stereo audio (1024);
        audio.left[10] = 1;
        auto high = oversampler.up (audio.left.data(), audio.right.data(), 1024);
        std::copy_backward (high.left, high.left + high.numSamples - innerDelay, high.left + high.numSamples);
        std::fill_n (high.left, innerDelay, 0.0f);
        oversampler.down (audio.left.data(), audio.right.data(), 1024);
        const auto peak = std::max_element (audio.left.begin(), audio.left.end()) - audio.left.begin();
        CHECK (peak == 10 + oversampler.latencySamples());
    }
}
