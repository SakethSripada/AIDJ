#include "DeviceTests.h"
#include "Spectrum.h"
#include "dsp/spectral/SpectralGain.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <limits>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
constexpr std::size_t size = 1 << 18;

/** Pink noise with an RMS level of -20 dBFS that repeats after `size` samples, plus a tone. */
Stereo pinkWithTone (double hz, float level, double sampleRate = 48000)
{
    auto white = noise (1.0f, size).left;
    std::vector<std::complex<double>> x (white.begin(), white.end());
    transform (x);
    x[0] = 0;

    for (std::size_t k = 1; k < size; ++k)
        x[k] = std::conj (x[k]) / std::sqrt ((double) std::min (k, size - k));

    transform (x);                                              // of the conjugates, so it is the inverse
    double power = 0;
    for (const auto& value : x)
        power += value.real() * value.real();

    const double scale = 0.1 / std::sqrt (power / (double) size);
    const auto tone = sine (hz, level, sampleRate, size);
    Stereo result (size);

    for (std::size_t i = 0; i < size; ++i)
        result.left[i] = result.right[i] = (float) (scale * x[i].real()) + tone.left[i];

    return result;
}

Stereo suppress (Stereo audio, double sampleRate = 48000, SpectralGain::Settings settings = {}, std::size_t blockSize = 512)
{
    SpectralGain gain;
    gain.prepare (sampleRate);
    gain.setSettings (settings);

    for (std::size_t i = 0; i < audio.size(); i += blockSize)
        gain.process (audio.left.data() + i, audio.right.data() + i, (int) std::min (blockSize, audio.size() - i));

    return audio;
}

/** The levels of bands of the last 2.7 seconds. */
class Bands
{
public:
    explicit Bands (const Stereo& audio, double sampleRate = 48000) : rate (sampleRate), x (size / 2)
    {
        for (std::size_t i = 0; i < x.size(); ++i)
            x[i] = audio.left[size / 2 + i] * (0.5 - 0.5 * std::cos (twoPi * (double) i / (double) x.size()));

        transform (x);
    }

    double levelDb (double hz, double octaves) const
    {
        const double binHz = rate / (double) x.size(), edge = std::exp2 (0.5 * octaves);
        double power = 0;

        for (auto k = (std::size_t) std::ceil (hz / edge / binHz); (double) k * binHz < hz * edge; ++k)
            power += std::norm (x[k]);

        return 10.0 * std::log10 (power);
    }

private:
    double rate;
    std::vector<std::complex<double>> x;
};
}

TEST_CASE ("spectral gain takes a ring down and leaves the rest", "[dsp][spectral]")
{
    struct Ring
    {
        double hz, leastCut;
    };

    // Low rings are harder to tell from the notes around them.
    const Bands background (pinkWithTone (1000, 0));

    for (const auto [hz, leastCut] : { Ring { 100, 2.5 }, Ring { 300, 4.5 }, Ring { 1000, 4.3 }, Ring { 3200, 5.7 }, Ring { 9000, 5.7 } })
    {
        const auto input = pinkWithTone (hz, 0.05f);
        const Bands before (input), after (suppress (input));
        INFO (hz << " Hz");
        CHECK (before.levelDb (hz, 1.0 / 6) - background.levelDb (hz, 1.0 / 6) > 11);
        CHECK (before.levelDb (hz, 1.0 / 6) - after.levelDb (hz, 1.0 / 6) > leastCut);

        for (const double other : { hz / 2, hz * 2 })
            CHECK (after.levelDb (other, 1.0 / 6) == Approx (before.levelDb (other, 1.0 / 6)).margin (0.3));
    }
}

TEST_CASE ("spectral gain does the same at other sample rates", "[dsp][spectral]")
{
    for (const double rate : { 44100.0, 96000.0, 192000.0 })
    {
        const auto input = pinkWithTone (3200, 0.05f, rate);
        const Bands before (input, rate), after (suppress (input, rate), rate);
        INFO (rate);
        CHECK (before.levelDb (3200, 1.0 / 6) - after.levelDb (3200, 1.0 / 6) > 5);
        CHECK (after.levelDb (1600, 1.0 / 6) == Approx (before.levelDb (1600, 1.0 / 6)).margin (0.35));
    }
}

TEST_CASE ("spectral gain leaves pink noise alone", "[dsp][spectral]")
{
    const auto input = pinkWithTone (1000, 0);
    const Bands before (input), after (suppress (input));

    for (const double hz : { 100.0, 300.0, 1000.0, 3000.0, 10000.0 })
        CHECK (after.levelDb (hz, 1.0 / 3) == Approx (before.levelDb (hz, 1.0 / 3)).margin (0.25));
}

TEST_CASE ("spectral gain acts the same at any level and block size", "[dsp][spectral]")
{
    const auto input = pinkWithTone (2000, 0.1f);
    const auto output = suppress (input);
    auto quiet = input;

    for (auto* channel : { &quiet.left, &quiet.right })
        for (float& x : *channel)
            x *= 0.0625f;

    quiet = suppress (quiet);

    for (auto* channel : { &quiet.left, &quiet.right })
        for (float& x : *channel)
            x *= 16.0f;

    CHECK (differenceDb (quiet, output) < -90);
    CHECK (differenceDb (suppress (input, 48000, {}, 64), output) < -110);
    CHECK (differenceDb (suppress (input, 48000, {}, 777), output) < -110);
    CHECK (differenceDb (output, input) > -40);
}

TEST_CASE ("spectral gain has no delay and passes a click unchanged", "[dsp][spectral]")
{
    Stereo click (20000);
    click.left[10000] = click.right[10000] = 0.8f;
    CHECK (differenceDb (suppress (click), click) < -100);

    // With nothing to do it gives back the input.
    const auto input = pinkWithTone (2000, 0.1f);
    SpectralGain::Settings none;
    none.depth = 0;
    CHECK (differenceDb (suppress (input, 48000, none), input) < -110);
}

TEST_CASE ("spectral gain follows its weights and limits", "[dsp][spectral]")
{
    const auto run = [] (float maxCut, float weightOfLows)
    {
        SpectralGain gain;
        gain.prepare (48000);
        SpectralGain::Settings settings;
        settings.maxCutDb = maxCut;
        settings.depth = 2;
        gain.setSettings (settings);
        gain.setWeights ([=] (double hz) { return hz < 1500 ? weightOfLows : 1.0f; });
        auto low = sine (1000, 0.2f, 48000, 48000);
        const auto high = sine (4000, 0.2f, 48000, 48000);

        for (std::size_t i = 0; i < low.size(); ++i)
            low.left[i] = low.right[i] = low.left[i] + high.left[i];

        gain.process (low.left.data(), low.right.data(), 48000);
        const std::vector<float> end (low.left.begin() + 24000, low.left.end());
        CHECK (levelAt (end, 1000, 48000) == Approx (-13.98 - gain.reductionAt (1000)).margin (0.3));
        CHECK (levelAt (end, 4000, 48000) == Approx (-13.98 - gain.reductionAt (4000)).margin (0.3));
        return std::pair { gain.reductionAt (1000), gain.reductionAt (4000) };
    };

    const auto [low, high] = run (6, 1);
    CHECK (low == Approx (6).margin (0.01));
    CHECK (high == Approx (6).margin (0.01));
    CHECK (run (18, 0).first == 0.0f);
    CHECK (run (18, 0).second > 10);
}

TEST_CASE ("spectral gain recovers from broken audio", "[dsp][spectral]")
{
    SpectralGain gain;
    gain.prepare (48000);
    auto audio = noise (0.5f, 48000);
    audio.left[100] = std::numeric_limits<float>::quiet_NaN();
    audio.right[200] = std::numeric_limits<float>::infinity();
    gain.process (audio.left.data(), audio.right.data(), 48000);
    CHECK (std::all_of (audio.left.begin() + 24000, audio.left.end(), [] (float x) { return std::abs (x) < 2; }));
}

TEST_CASE ("a minimum phase filter has the curve it was given", "[dsp][spectral]")
{
    constexpr int hop = 256, length = 4096;
    MinimumPhaseFilter filter;
    filter.prepare (hop, length);
    const auto wantedDb = [] (double hz) { return -20.0 * std::exp (-std::pow (std::log2 (std::max (hz, 1.0) / 1500) * 2, 2.0)); };
    Stereo impulse (length + 3 * hop);
    impulse.left[3 * hop] = impulse.right[3 * hop] = 1;

    for (std::size_t start = 0; start < impulse.size(); start += hop)
    {
        for (int bin = 0; bin < filter.numBins(); ++bin)
            filter.logGains()[bin] = (float) (wantedDb (bin * 48000.0 / length) * std::log (10.0) / 20);

        for (int step = 0; step < MinimumPhaseFilter::numSteps; ++step)
            filter.work (step);

        filter.process (impulse.left.data() + start, impulse.right.data() + start, hop);
    }

    const auto spectrum = spectrumDb (impulse.left.data() + 3 * hop, length);

    for (const double hz : { 100.0, 700.0, 1500.0, 3000.0, 12000.0 })
    {
        const auto bin = (std::size_t) std::lround (hz * length / 48000);
        const double level = spectrum[bin] + 20 * std::log10 (length / 2.0);
        CHECK (level == Approx (wantedDb ((double) bin * 48000 / length)).margin (0.02));
    }

    // Nearly all of it comes at the start: a filter with linear phase would peak in the middle.
    CHECK (std::abs (impulse.left[3 * hop]) > 0.7f);
}
