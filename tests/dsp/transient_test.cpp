#include "../Distributions.h"
#include "LevelTools.h"
#include "PinnedDevice.h"
#include "Spectrum.h"
#include "dsp/devices/transient/TransientDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
const Factory create = [] { return std::unique_ptr<Processor> (new TransientDevice); };
using P = TransientParameters;

/** A body at 190 Hz and wires, struck after a tenth of a second. */
Stereo snare (float gain)
{
    Stereo s (48000);
    std::mt19937 random (3);
    for (std::size_t i = 4800; i < s.size(); ++i)
    {
        const double t = (double) (i - 4800) / 48000;
        s.left[i] = s.right[i] = gain * (float) (0.5 * std::exp (-t * 25) * std::sin (twoPi * 190 * t) + 0.35 * std::exp (-t * 18) * spritz::test::between (random, -1.0f, 1.0f));
    }
    return s;
}

struct Change { double start, ring; };         // dB in the first 10 ms, and from 100 to 200 ms

Change changeOf (std::initializer_list<Setting> settings, float gain = 0.5f)
{
    const auto input = snare (gain);
    auto output = input;
    auto device = preparedWith (create, settings);
    run (*device, output, 512);
    const double late = device->latencySamples() / 48000.0;
    return { rmsDb (output, 0.1 + late, 0.11 + late) - rmsDb (input, 0.1, 0.11), rmsDb (output, 0.2 + late, 0.3 + late) - rmsDb (input, 0.2, 0.3) };
}
}

TEST_CASE ("transient: common checks", "[transient]")
{
    checkCommon (create);
    checkNoClicks (create);

    const Setting shaping[] { { "attackAmount", 60 }, { "sustainAmount", 60 }, { "focus", P::highs }, { "softClip", 1 } };
    checkNoClicks (create, {}, shaping);
    checkCommon (pinned (create, { { "attackAmount", 100.0f }, { "sustainAmount", 100.0f }, { "focus", (float) P::lows }, { "softClip", 1.0f } }));

    for (float lookahead : { 0.0f, 1.0f })
        checkLatency (*preparedWith (create, { { "lookahead", lookahead } }));
}

TEST_CASE ("transient: leaves the sound alone when nothing is asked of it", "[transient]")
{
    const auto input = noise (0.5f, 48000);
    auto audio = input;
    auto device = prepared (create);
    run (*device, audio, 512);
    CHECK (audio.left == delayedBy (input, device->latencySamples()).left);
}

TEST_CASE ("transient: attack and sustain each move their own part of a hit", "[transient]")
{
    const auto more = changeOf ({ { "attackAmount", 100 } }), less = changeOf ({ { "attackAmount", -100 } });
    const auto longer = changeOf ({ { "sustainAmount", 100 } }), shorter = changeOf ({ { "sustainAmount", -100 } });
    CHECK (more.start > 8);
    CHECK (less.start < -7);
    CHECK (std::abs (more.ring) < 0.8);
    CHECK (std::abs (less.ring) < 0.8);
    CHECK (longer.ring > 4);
    CHECK (shorter.ring < -4);
    CHECK (std::abs (longer.start) < 0.5);
    CHECK (std::abs (shorter.start) < 0.5);
}

TEST_CASE ("transient: a hit 20 dB quieter is shaped the same", "[transient]")
{
    const auto render = [] (float gain)
    {
        auto audio = snare (gain);
        run (*preparedWith (create, { { "attackAmount", 70 }, { "sustainAmount", 50 } }), audio, 512);
        return audio;
    };
    const auto loud = render (0.5f), quiet = render (0.05f);
    for (double t = 0.1; t < 0.35; t += 0.01)
        CHECK (rmsDb (loud, t, t + 0.01) - rmsDb (quiet, t, t + 0.01) == Approx (20).margin (0.1));
}

TEST_CASE ("transient: a steady bass isn't distorted", "[transient]")
{
    constexpr std::size_t size = 65536;
    const auto bin = exactBin (55, 48000, size);
    auto audio = sine ((double) bin * 48000 / size, 0.5f, 48000, size * 3);
    run (*preparedWith (create, { { "attackAmount", 100 }, { "sustainAmount", 100 } }), audio, 512);
    CHECK (distortionDb (spectrumDb (audio.left.data() + 2 * size, size), bin) < -90);
}

TEST_CASE ("transient: focus leaves the other band as it was", "[transient]")
{
    // A steady low tone under short high bursts.
    Stereo input = sine (80, 0.2f, 48000, 96000);
    for (std::size_t i = 0; i < input.size(); ++i)
        if (i % 12000 < 2400) input.left[i] = input.right[i] = input.left[i] + 0.4f * std::exp (-(float) (i % 12000) / 400.0f) * (float) std::sin (twoPi * 5000 * (double) i / 48000);

    const auto lowTone = [&] (float focus)
    {
        auto audio = input;
        run (*preparedWith (create, { { "attackAmount", 100 }, { "focus", focus }, { "split", 1000 } }), audio, 512);
        return Spectrum (audio.left, 48000, 30000).worstSpurDb (80, 60, 300);
    };
    CHECK (lowTone (P::highs) < -60);
    CHECK (lowTone (P::everything) > -50);
}

TEST_CASE ("transient: soft clip rounds off boosted hits", "[transient]")
{
    auto audio = snare (1.0f), open = audio;
    run (*preparedWith (create, { { "attackAmount", 100 }, { "softClip", 1 } }), audio, 512);
    run (*preparedWith (create, { { "attackAmount", 100 } }), open, 512);
    const auto peak = [] (const Stereo& s) { return *std::max_element (s.left.begin(), s.left.end()); };
    CHECK (peak (open) > 4);
    CHECK (peak (audio) < 1.5f);                // the filters let the hiss swing over a little
}

TEST_CASE ("transient: costs little", "[transient][.cost]")
{
    WARN ("transient " << 100 * costOf (*preparedWith (create, { { "attackAmount", 50 } })) << " %, with clip "
          << 100 * costOf (*preparedWith (create, { { "attackAmount", 50 }, { "softClip", 1 } })) << " %");
}
