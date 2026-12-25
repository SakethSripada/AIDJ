#include "dsp/analysis/SoundMeasurement.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>

using namespace spritz::dsp;
using Catch::Approx;

namespace
{
constexpr double rate = 48000;

std::vector<float> sine (double frequency, float level, int length = 96000, int silentFrom = 1 << 30)
{
    std::vector<float> x ((std::size_t) length);
    for (int n = 0; n < length; ++n) x[(std::size_t) n] = n < silentFrom ? level * (float) std::sin (2.0 * std::numbers::pi * frequency * n / rate) : 0.0f;
    return x;
}

BandLevels levels (const std::vector<float>& left, const std::vector<float>& right)
{
    BandLevels b;
    b.prepare (rate);
    b.process (left.data(), right.data(), (int) left.size());
    b.finish();
    return b;
}
}

TEST_CASE ("band levels put a tone in its third octave at its own level", "[measurement]")
{
    const auto tone = sine (1000, 0.5f);
    const auto b = levels (tone, tone);
    int loudest = 0;
    for (int i = 0; i < BandLevels::numBands; ++i) if (b.energy (i) > b.energy (loudest)) loudest = i;
    CHECK (BandLevels::lowestOf (loudest) <= 1000.0f);
    CHECK (BandLevels::highestOf (loudest) > 1000.0f);

    const auto& frame = b.frames()[b.frames().size() / 2];
    float sum = 0;
    for (float e : frame) sum += e;
    CHECK (sum == Approx (2 * 0.125f).epsilon (0.01));
}

TEST_CASE ("stereo measures tell mono, opposite and unrelated channels apart", "[measurement]")
{
    const auto a = sine (300, 0.5f), other = sine (3000, 0.5f);
    auto opposite = a;
    for (auto& x : opposite) x = -x;

    CHECK (levels (a, a).correlation() == Approx (1.0f));
    CHECK (levels (a, a).sideShare() == Approx (0.0f).margin (0.001));
    CHECK (levels (a, opposite).correlation() == Approx (-1.0f));
    CHECK (levels (a, opposite).sideShare() == Approx (1.0f).margin (0.001));
    CHECK (levels (a, other).correlation() == Approx (0.0f).margin (0.01));
    CHECK (levels (a, other).sideShare() == Approx (0.5f).margin (0.01));
}

TEST_CASE ("masking is found where a louder sound plays in the same band at the same time", "[measurement]")
{
    const auto quiet = sine (55, 0.1f), loud = sine (57, 0.5f), half = sine (57, 0.5f, 96000, 48000), elsewhere = sine (2000, 0.9f);
    const auto kick = levels (quiet, quiet);

    const auto whole = maskingOf (kick, levels (loud, loud));
    CHECK (whole.share > 0.95f);
    CHECK (whole.lowest < 55.0f);
    CHECK (whole.highest > 55.0f);

    CHECK (maskingOf (kick, levels (half, half)).share == Approx (0.5f).margin (0.1));
    CHECK (maskingOf (kick, levels (elsewhere, elsewhere)).share == 0.0f);
    CHECK (maskingOf (levels (loud, loud), kick).share == 0.0f);
    CHECK (maskingOf (kick, levels (loud, loud), 1.0f, 0.1f).share == 0.0f);        // turned down by its group
}

TEST_CASE ("a measurement gives the loudness, peak and crest of a tone", "[measurement]")
{
    SoundMeasurement m;
    m.prepare (rate);
    const auto tone = sine (997, 0.1f, 48000 * 5);
    m.process (tone.data(), tone.data(), (int) tone.size());
    m.finish();
    CHECK (m.loudness() == Approx (-20.0f).margin (0.1));               // both channels at -20 dB, by the standard's definition
    CHECK (m.loudestShortTerm() == Approx (-20.0f).margin (0.1));
    CHECK (m.truePeak() == Approx (-20.0f).margin (0.05));
    CHECK (m.crest() == Approx (3.01f).margin (0.05));
}
