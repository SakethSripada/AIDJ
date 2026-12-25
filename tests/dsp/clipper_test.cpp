#include "LevelTools.h"
#include "PinnedDevice.h"
#include "Spectrum.h"
#include "dsp/devices/clipper/ClipperDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
const Factory create = [] { return std::unique_ptr<Processor> (new ClipperDevice); };

float peakOf (const Stereo& s)
{
    float peak = 0;
    for (std::size_t i = 0; i < s.size(); ++i) peak = std::max ({ peak, std::abs (s.left[i]), std::abs (s.right[i]) });
    return peak;
}
}

TEST_CASE ("clipper: common checks", "[clipper]")
{
    checkCommon (create);
    checkNoClicks (create);

    const Setting driven[] { { "input", 12 }, { "bands", 2 }, { "knee", 50 } };
    checkNoClicks (create, {}, driven);

    for (float bands : { 1.0f, 2.0f })
        checkCommon (pinned (create, { { "bands", bands }, { "input", 18.0f } }));

    for (float quality : { 0.0f, 1.0f, 2.0f, 3.0f })
        for (float bands : { 0.0f, 1.0f })
            checkLatency (*preparedWith (create, { { "quality", quality }, { "bands", bands }, { "highSplit", 3000 } }));
}

TEST_CASE ("clipper: strict never lets a sample past the ceiling", "[clipper]")
{
    for (float quality : { 0.0f, 2.0f })
        for (float bands : { 0.0f, 2.0f })
        {
            auto device = preparedWith (create, { { "quality", quality }, { "bands", bands }, { "input", 24 }, { "ceiling", -3 }, { "knee", 0 }, { "strict", 1 } });
            auto audio = noise (1.0f, 96000);
            run (*device, audio, 512);
            CHECK (peakOf (audio) <= dbToGain (-3) * 1.000001f);
            CHECK (peakOf (audio) > dbToGain (-3.1f));
        }
}

TEST_CASE ("clipper: what stays under the knee is unchanged", "[clipper]")
{
    // Nothing above 20 kHz, which the oversampling filters take away.
    const auto input = sine (3000, 0.5f, 48000, 48000);
    auto device = preparedWith (create, { { "knee", 40 } });
    auto audio = input;
    run (*device, audio, 512);
    const auto difference = differenceDb (audio, delayedBy (input, device->latencySamples()), 2000);
    CHECK (difference < -90);
}

TEST_CASE ("clipper: aliases stay below -90 dB at 8x", "[clipper]")
{
    constexpr std::size_t size = 65536;
    const auto bin = exactBin (5000, 48000, size);
    for (const auto [quality, bands] : { std::pair (2.0f, 0.0f), std::pair (3.0f, 0.0f), std::pair (2.0f, 2.0f) })
    {
        auto device = preparedWith (create, { { "input", 12 }, { "knee", 0 }, { "quality", quality }, { "bands", bands } });
        auto audio = sine ((double) bin * 48000 / size, 1.0f, 48000, size * 2);
        run (*device, audio, 512);
        const double worst = worstAliasDb (spectrumDb (audio.left.data() + size, size), bin, 48000);
        CHECK (worst < (bands == 0.0f ? -90 : -75));
    }
}

TEST_CASE ("clipper: level match keeps the level while the clipping deepens", "[clipper]")
{
    const auto levelAt = [] (float input, float matched)
    {
        auto audio = sine (200, dbToGain (-12), 48000, 48000);
        run (*preparedWith (create, { { "input", input }, { "levelMatch", matched }, { "knee", 0 } }), audio, 512);
        return rmsDb (audio, 0.5, 1.0);
    };
    CHECK (levelAt (10, 1) == Approx (levelAt (0, 1)).margin (0.01));       // still just under the ceiling
    CHECK (levelAt (18, 1) > levelAt (0, 1) - 5);                           // only what the ceiling takes
    CHECK (levelAt (18, 1) < levelAt (0, 1) - 3);
    CHECK (levelAt (10, 0) == Approx (levelAt (0, 0) + 10).margin (0.01));
}

TEST_CASE ("clipper: with bands, a loud bass leaves the highs alone", "[clipper]")
{
    // The bass is cut by 9 dB. In one band that swallows a quiet high tone for most of each wave.
    auto input = sine (60, 1.0f, 48000, 96000);
    const auto high = sine (7000, 0.05f, 48000, 96000);
    for (std::size_t i = 0; i < input.size(); ++i) input.left[i] = input.right[i] = input.left[i] + high.left[i];

    const auto highTone = [&] (float bands)
    {
        auto audio = input;
        run (*preparedWith (create, { { "input", 9 }, { "ceiling", -3 }, { "knee", 0 }, { "bands", bands } }), audio, 512);
        return levelAt (std::vector<float> (audio.left.begin() + 24000, audio.left.end()), 7000, 48000);
    };
    CHECK (highTone (2) > highTone (0) + 5);
}

TEST_CASE ("clipper: the meter shows how much of the peaks is gone", "[clipper]")
{
    auto device = preparedWith (create, { { "input", 6 }, { "knee", 0 } });
    auto audio = sine (100, 1.0f, 48000, 48000);
    run (*device, audio, 512);
    CHECK (device->meterValue (ClipperDevice::removedMeter) == Approx (6).margin (0.1));
}

TEST_CASE ("clipper: cost", "[clipper][.cost]")
{
    for (float bands : { 0.0f, 2.0f })
        for (float quality : { 1.0f, 2.0f, 3.0f })
            WARN ("bands " << bands + 1 << " quality " << quality << ": " << 100 * costOf (*preparedWith (create, { { "bands", bands }, { "quality", quality }, { "input", 6 } })) << " %");
}
