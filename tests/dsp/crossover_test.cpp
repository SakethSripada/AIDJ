#include "DeviceTests.h"
#include "Spectrum.h"
#include "dsp/filter/Crossover.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
constexpr int blockSize = 500;

/** Runs audio through and calls use (band, sample, left, right) for everything that comes out. */
template <typename Use>
void split (Crossover& crossover, const Stereo& audio, Use&& use)
{
    for (std::size_t start = 0; start < audio.size(); start += blockSize)
    {
        const auto n = std::min (audio.size() - start, (std::size_t) blockSize);
        crossover.process (audio.left.data() + start, audio.right.data() + start, (int) n);

        for (int b = 0; b < crossover.numBands(); ++b)
            for (std::size_t i = 0; i < n; ++i)
                use (b, start + i, crossover.band (b, 0)[i], crossover.band (b, 1)[i]);
    }
}

Stereo impulse (std::size_t size)
{
    Stereo audio (size);
    audio.left[0] = 1;
    audio.right[0] = 0.5f;
    return audio;
}

std::vector<double> magnitudesDb (const std::vector<float>& response)
{
    std::vector<std::complex<double>> bins (response.begin(), response.end());
    transform (bins);
    std::vector<double> result (bins.size() / 2);

    for (std::size_t i = 0; i < result.size(); ++i)
        result[i] = 20.0 * std::log10 (std::abs (bins[i]) + 1.0e-12);

    return result;
}
}

TEST_CASE ("the bands of a crossover add up flat", "[dsp][filter]")
{
    const std::vector<std::vector<float>> layouts
    {
        { 1000 }, { 88.3f, 2500 }, { 200, 220, 240 }, { 120, 1000, 6000, 12000 },
        { 40, 150, 700, 3000, 11000 }, { 1000, 1000, 1000, 1000, 1000 }
    };

    for (const double rate : { 44100.0, 48000.0, 192000.0 })
        for (const auto& layout : layouts)
        {
            Crossover crossover;
            crossover.prepare (rate, blockSize);
            crossover.setFrequencies (layout);
            crossover.reset();
            REQUIRE (crossover.numBands() == (int) layout.size() + 1);

            Stereo sum (1 << 16);
            split (crossover, impulse (sum.size()), [&] (int, std::size_t i, float left, float right)
            {
                sum.left[i] += left;
                sum.right[i] += right;
            });

            const auto left = magnitudesDb (sum.left), right = magnitudesDb (sum.right);
            const auto first = (std::size_t) (10 * 65536 / rate), last = (std::size_t) (20000 * 65536 / rate);
            double worst = 0;

            for (auto bin = first; bin <= last; ++bin)
                worst = std::max ({ worst, std::abs (left[bin]), std::abs (right[bin] + 6.0206) });

            INFO (layout.size() + 1 << " bands from " << layout[0] << " Hz at " << rate);
            CHECK (worst < 0.001);
        }
}

TEST_CASE ("a crossover cuts at 24 dB per octave", "[dsp][filter]")
{
    Crossover crossover;
    crossover.prepare (48000, blockSize);
    crossover.setFrequencies (std::array { 200.0f, 3200.0f });
    crossover.reset();

    std::array<std::vector<float>, 3> bands;
    for (auto& b : bands)
        b.resize (1 << 16);

    split (crossover, impulse (1 << 16), [&] (int b, std::size_t i, float left, float) { bands[(std::size_t) b][i] = left; });

    const auto at = [&] (std::size_t band, double hz) { return magnitudesDb (bands[band])[(std::size_t) std::lround (hz * 65536 / 48000)]; };
    CHECK (at (0, 200) == Approx (-6.02).margin (0.05));
    CHECK (at (1, 200) == Approx (-6.02).margin (0.05));
    CHECK (at (2, 3200) == Approx (-6.02).margin (0.05));
    CHECK (at (1, 800) == Approx (0).margin (0.1));
    CHECK (at (0, 1600) < -72);
    CHECK (at (2, 400) < -72);
}

TEST_CASE ("sweeping a crossover is not heard in the sum", "[dsp][filter]")
{
    Crossover crossover;
    crossover.prepare (48000, blockSize);
    crossover.setFrequencies (std::array { 200.0f, 5000.0f });
    crossover.reset();
    const auto tone = sine (437, 0.5f, 48000, 48000);
    Stereo sum (tone.size());

    for (std::size_t start = 0; start < tone.size(); start += blockSize)
    {
        // Up to 2 kHz in 100 ms.
        const float along = std::clamp (((float) start - 24000) / 4800, 0.0f, 1.0f);
        crossover.setFrequencies (std::array { 200.0f * std::pow (10.0f, along), 5000.0f });
        crossover.process (tone.left.data() + start, tone.right.data() + start, blockSize);

        for (int b = 0; b < 3; ++b)
            for (std::size_t i = 0; i < blockSize; ++i)
                sum.left[start + i] += crossover.band (b, 0)[i];
    }

    // A sine has no more curvature than its own frequency gives it, and a click has far more.
    const double steepest = 0.5 * std::pow (twoPi * 437 / 48000, 2.0);
    double worst = 0;

    for (std::size_t i = 4800; i + 1 < sum.size(); ++i)
        worst = std::max (worst, std::abs ((double) sum.left[i - 1] - 2.0 * sum.left[i] + sum.left[i + 1]));

    CHECK (worst < 1.15 * steepest);
}
