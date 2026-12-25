#include "LevelTools.h"
#include "PinnedDevice.h"
#include "dsp/devices/gate/GateDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
const Factory create = [] { return std::unique_ptr<Processor> (new GateDevice); };
using P = GateParameters;

/** A kick after silence: a click on top of a falling sine. */
Stereo kick (std::size_t start, std::size_t length)
{
    Stereo s (length);
    for (std::size_t i = start; i < length; ++i)
    {
        const double t = (double) (i - start) / 48000;
        s.left[i] = s.right[i] = (float) (0.8 * std::exp (-t * 12) * std::cos (twoPi * 55 * t + 6 * std::exp (-t * 60)));
    }
    return s;
}

/** How often the gain crosses the middle between open and shut. */
int movements (const Stereo& input, const Stereo& output, std::size_t from)
{
    int count = 0;
    bool wasOpen = true;
    for (auto i = from; i < input.size(); ++i)
    {
        if (std::abs (input.left[i]) < 1.0e-4f) continue;
        const bool isOpen = std::abs (output.left[i] / input.left[i]) > 0.5f;
        count += isOpen != wasOpen;
        wasOpen = isOpen;
    }
    return count;
}
}

TEST_CASE ("gate: common checks", "[gate]")
{
    checkCommon (create);

    // Slow times, because opening quickly in the middle of a sound is what a gate is for.
    for (float mode : { 0.0f, 1.0f, 2.0f })
    {
        INFO ("mode " << mode);
        const Setting settings[] { { "mode", mode }, { "threshold", mode == 2.0f ? -11.0f : -20.0f }, { "attack", 5 }, { "release", 50 } };
        const std::string_view fast[] { "attack", "release" };
        checkNoClicks (create, fast, settings);
        checkCommon (pinned (create, { { "mode", mode }, { "threshold", -20.0f } }));
    }

    for (float lookahead : { 0.0f, 1.0f, 2.0f, 3.0f })
        checkLatency (*preparedWith (create, { { "lookahead", lookahead }, { "range", 0 } }));
}

TEST_CASE ("gate: a low note just above the threshold never makes it flutter", "[gate]")
{
    for (double hz : { 40.0, 60.0, 110.0 })
    {
        auto device = preparedWith (create, { { "threshold", -20 }, { "lookahead", 0 } });
        const auto input = sine (hz, dbToGain (-19), 48000, 48000 * 4);
        auto output = input;
        run (*device, output, 512);
        INFO (hz << " Hz");
        CHECK (movements (input, output, 4800) == 0);
        CHECK (rmsDb (output, 1, 4) == Approx (rmsDb (input, 1, 4)).margin (0.01));
    }
}

TEST_CASE ("gate: the first millisecond of a kick gets through", "[gate]")
{
    auto device = preparedWith (create, { { "lookahead", 1 } });
    const auto input = kick (4800, 24000);
    auto output = input;
    run (*device, output, 512);
    const auto expected = delayedBy (input, device->latencySamples());
    const double from = (4800.0 + device->latencySamples()) / 48000;
    CHECK (rmsDb (output, from, from + 0.001) == Approx (rmsDb (expected, from, from + 0.001)).margin (0.5));
}

TEST_CASE ("gate: shuts by its range after the hold, with hysteresis between", "[gate]")
{
    auto device = preparedWith (create, { { "threshold", -20 }, { "hysteresis", 6 }, { "range", 30 }, { "hold", 100 }, { "release", 5 }, { "lookahead", 0 } });
    auto audio = sine (1000, 0.5f, 48000, 48000 * 2);
    for (std::size_t i = 0; i < audio.size(); ++i)
    {
        const float level = i < 24000 ? 1.0f : i < 48000 ? dbToGain (-18) : dbToGain (-34);         // -24 and -40 dBFS
        audio.left[i] = audio.right[i] = audio.left[i] * level;
    }
    const auto input = audio;
    run (*device, audio, 512);
    CHECK (rmsDb (audio, 0.6, 1.0) == Approx (rmsDb (input, 0.6, 1.0)).margin (0.01));               // below the threshold, inside the hysteresis
    CHECK (rmsDb (audio, 1.0, 1.09) == Approx (rmsDb (input, 1.0, 1.09)).margin (0.1));
    CHECK (rmsDb (audio, 1.2, 1.9) == Approx (rmsDb (input, 1.2, 1.9) - 30).margin (0.1));
    CHECK (device->meterValue (GateDevice::gainReductionMeter) == Approx (30).margin (0.1));

    auto flipped = preparedWith (create, { { "threshold", -20 }, { "range", 30 }, { "flip", 1 } });
    auto loud = sine (1000, 0.5f, 48000, 48000);
    const double before = rmsDb (loud, 0.5, 1.0);
    run (*flipped, loud, 512);
    CHECK (rmsDb (loud, 0.5, 1.0) == Approx (before - 30).margin (0.1));
}

TEST_CASE ("gate: the expanders follow their static curves", "[gate]")
{
    const auto levelAfter = [] (float mode, float level)
    {
        auto device = preparedWith (create, { { "mode", mode }, { "threshold", -30 }, { "ratio", 3 }, { "range", 20 }, { "boost", 20 }, { "attack", 1 }, { "release", 20 } });
        Stereo audio (48000);
        std::fill (audio.left.begin(), audio.left.end(), dbToGain (level));
        audio.right = audio.left;
        run (*device, audio, 512);
        return gainToDb (audio.left.back());
    };

    CHECK (levelAfter (P::expander, -20) == Approx (-20).margin (0.05));
    CHECK (levelAfter (P::expander, -36) == Approx (-48).margin (0.1));
    CHECK (levelAfter (P::expander, -50) == Approx (-70).margin (0.1));          // no more than the range
    CHECK (levelAfter (P::upward, -40) == Approx (-40).margin (0.05));
    CHECK (levelAfter (P::upward, -25) == Approx (-15).margin (0.1));
    CHECK (levelAfter (P::upward, -10) == Approx (10).margin (0.1));
}

TEST_CASE ("gate: choosing Upward is no blast", "[gate]")
{
    auto device = preparedWith (create, { { "mode", P::upward } });
    auto audio = sine (440, 0.5f, 48000, 48000);
    const double before = rmsDb (audio, 0.5, 1.0);
    run (*device, audio, 512);
    CHECK (rmsDb (audio, 0.5, 1.0) == Approx (before + 4).margin (0.1));
}

TEST_CASE ("gate: notes open it in time", "[gate]")
{
    auto device = preparedWith (create, { { "trigger", P::notes }, { "attack", 1 }, { "hold", 0 }, { "release", 5 }, { "lookahead", 0 } });
    auto audio = sine (440, 0.5f, 48000, 48000);
    const NoteEvent events[] { { NoteEvent::Type::on, 12000, 1, 60 }, { NoteEvent::Type::on, 18000, 2, 64 }, { NoteEvent::Type::off, 20000, 1, 60 },
                               { NoteEvent::Type::off, 24000, 2, 64 }, { NoteEvent::Type::on, 36000, 3, 60 }, { NoteEvent::Type::allOff, 40000 } };
    const double open = rmsDb (audio, 0, 1);
    run (*device, audio, 512, events);
    CHECK (rmsDb (audio, 0.0, 0.25) < open - 55);
    CHECK (rmsDb (audio, 0.252, 0.5) == Approx (open).margin (0.05));
    CHECK (rmsDb (audio, 0.56, 0.75) < open - 55);
    CHECK (rmsDb (audio, 0.752, 0.83) == Approx (open).margin (0.05));
    CHECK (rmsDb (audio, 0.9, 1.0) < open - 55);
}

TEST_CASE ("gate: listens to a sidechain through its filters", "[gate]")
{
    const auto input = sine (440, 0.1f, 48000, 48000), key = sine (100, 0.5f, 48000, 48000);
    const auto levelWith = [&] (float lowCut)
    {
        auto device = preparedWith (create, { { "threshold", -20 }, { "sidechainLowCut", lowCut } });
        auto audio = input;
        run (*device, audio, 512, {}, &key);
        return rmsDb (audio, 0.5, 1.0);
    };
    CHECK (levelWith (10) == Approx (rmsDb (input, 0.5, 1.0)).margin (0.01));
    CHECK (levelWith (1000) < rmsDb (input, 0.5, 1.0) - 55);
}

TEST_CASE ("gate: costs little", "[gate][.cost]")
{
    WARN ("gate " << 100 * costOf (*prepared (create)) << " %, expander " << 100 * costOf (*preparedWith (create, { { "mode", 1 } })) << " %");
}
