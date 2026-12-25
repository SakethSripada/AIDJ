#include "analysis/loudness/Loudness.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>

using namespace spritz;
using namespace spritz::analysis;
using Catch::Approx;

namespace
{
void addSine (Audio& audio, double seconds, double hz, double dB, double phase = 0)
{
    const double gain = std::pow (10.0, dB / 20);
    for (int i = 0; i < (int) (seconds * audio.sampleRate); ++i)
        for (auto& channel : audio.channels) channel.push_back ((float) (gain * std::sin (2 * std::numbers::pi * hz * i / audio.sampleRate + phase)));
}
}

TEST_CASE ("The reference signal of EBU Tech 3341 reads -23 LUFS", "[loudness]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        Audio audio;
        audio.sampleRate = rate;
        addSine (audio, 20, 1000, -23);
        const auto loudness = measureLoudness (audio);
        CHECK (loudness.integrated == Approx (-23).margin (0.1));
        CHECK (loudness.loudSections == Approx (-23).margin (0.1));
        CHECK (loudness.truePeak == Approx (-23).margin (0.2));
    }
}

TEST_CASE ("A long breakdown changes the integrated loudness and not that of the loud sections", "[loudness]")
{
    Audio audio;
    addSine (audio, 30, 1000, -20);
    addSine (audio, 60, 1000, -26);
    addSine (audio, 30, 1000, -20);
    const auto loudness = measureLoudness (audio);
    CHECK (loudness.loudSections == Approx (-20).margin (0.3));
    CHECK (loudness.integrated < -21.5f);
}

TEST_CASE ("The true peak is the one between the samples", "[loudness]")
{
    // At a quarter of the sample rate and this phase, every sample is 3 dB below the peak.
    Audio audio;
    addSine (audio, 2, 11025, -6, std::numbers::pi / 4);
    CHECK (measureLoudness (audio).truePeak == Approx (-6).margin (0.3));
}

TEST_CASE ("Silence and very short sounds have a loudness too", "[loudness]")
{
    Audio silence;
    for (auto& channel : silence.channels) channel.assign (44100 * 5, 0.0f);
    CHECK (measureLoudness (silence).integrated <= -70);
    CHECK (measureLoudness (silence).truePeak <= -99);

    Audio blip;
    addSine (blip, 0.05, 1000, -10);
    CHECK (std::isfinite (measureLoudness (blip).integrated));
    CHECK (measureLoudness (blip).truePeak == Approx (-10).margin (0.3));
}
