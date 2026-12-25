#include "EffectMeasurements.h"
#include "eq_helpers.h"
#include "dsp/core/Math.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::eq;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
const Factory createLinear = withDefaults (EqDevice::create, { { "phase", 1 } });

const std::vector<BandSettings> typicalBands
{
    band (BandType::lowShelf, 120, 4), band (BandType::bell, 300, -5, 1.2), band (BandType::bell, 2500, 6, 2),
    band (BandType::highShelf, 9000, 5), cut (BandType::highCut, 18000, 24)
};

std::unique_ptr<Processor> withBands (std::span<const BandSettings> bands, double rate, int quality)
{
    auto device = prepared (withDefaults (createLinear, { { "linearPhaseLength", (float) quality } }), { rate, 512 });

    for (std::size_t i = 0; i < bands.size(); ++i)
        setBand (*device, (int) i, bands[i]);

    device->reset();
    return device;
}
}

TEST_CASE ("the linear-phase EQ meets the device contract", "[dsp][eq]")
{
    checkCommon (createLinear);
    checkLatency (*prepared (createLinear));
    CHECK (prepared (createLinear)->latencySamples() == 4096 + 512);
    CHECK (prepared (createLinear, { 96000, 512 })->latencySamples() == 2 * (4096 + 512));

    auto device = withBands (typicalBands, 48000, 1);
    checkLatency (*device);
}

TEST_CASE ("the linear-phase EQ has the drawn magnitude and no phase shift", "[dsp][eq]")
{
    const auto frequencies = logSpaced (60, 20000, 120);
    std::vector<float> asFloat (frequencies.begin(), frequencies.end()), drawn (frequencies.size());

    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int quality : { 1, 2 })
        {
            auto device = withBands (typicalBands, rate, quality);
            const auto response = transferFunction (*device, frequencies, rate);
            responseDb (typicalBands, rate, ChannelMode::stereo, asFloat, drawn);

            for (std::size_t i = 0; i < frequencies.size(); ++i)
            {
                INFO (frequencies[i] << " Hz, rate " << rate << ", quality " << quality);
                const auto pureDelay = std::polar (1.0, -twoPi * frequencies[i] * device->latencySamples() / rate);
                CHECK (std::abs (std::arg (response[i] / pureDelay)) < 0.01);
                CHECK (std::abs (decibels (response[i]) - drawn[i]) < 0.1);
            }
        }
}

TEST_CASE ("linear-phase bands reach only their channel", "[dsp][eq]")
{
    auto mid = band (BandType::bell, 1000, 12);
    mid.channel = ChannelMode::mid;
    auto left = band (BandType::bell, 1000, -6);
    left.channel = ChannelMode::left;
    const std::vector<BandSettings> bands { mid, left };
    const auto audioThrough = [&] (Processor& device, float rightSign)
    {
        auto audio = sine (1000, 0.1f, 48000, 48000);

        for (auto& x : audio.right)
            x *= rightSign;

        run (device, audio, 512);
        return std::pair (levelAt ({ audio.left.end() - 12000, audio.left.end() }, 1000, 48000) + 20,
                          levelAt ({ audio.right.end() - 12000, audio.right.end() }, 1000, 48000) + 20);
    };

    auto device = withBands (bands, 48000, 1);
    auto levels = audioThrough (*device, 1);
    CHECK (levels.first == Approx (6).margin (0.02));
    CHECK (levels.second == Approx (12).margin (0.02));
    device->reset();
    levels = audioThrough (*device, -1);
    CHECK (levels.first == Approx (-6).margin (0.02));
    CHECK (levels.second == Approx (0).margin (0.02));
}

TEST_CASE ("the linear-phase EQ follows changes without clicks", "[dsp][eq]")
{
    std::vector<std::string_view> others;

    for (int b = 1; b < numBands; ++b)
        for (int p = 0; p < numPerBand; ++p)
            others.push_back (parameterTable()[indexOf (b, (PerBand) p)].id);

    checkNoClicks (withDefaults (createLinear, { { "b1.on", 1 }, { "b1.freq", 1500 }, { "b1.gain", 9 } }), others);

    // A change is in full effect within the latency plus the time to rebuild.
    auto device = withBands ({}, 48000, 1);
    auto audio = sine (1000, 0.1f, 48000, 12000);
    run (*device, audio, 512);
    setBand (*device, 0, band (BandType::bell, 1000, 6));
    audio = sine (1000, 0.1f, 48000, 14400);
    run (*device, audio, 512);
    CHECK (levelAt ({ audio.left.end() - 4800, audio.left.end() }, 1000, 48000) + 20 == Approx (6).margin (0.01));
}
