#include "DeviceTests.h"
#include "dsp/core/Math.h"
#include "dsp/devices/delay/DelayDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
/** Only echoes, with nothing in the loop that changes them. */
std::unique_ptr<Processor> neutralDelay (Setup setup = {})
{
    auto device = prepared (DelayDevice::create, setup);
    set (*device, "mix", 100);
    set (*device, "lowCut", 20);
    set (*device, "highCut", 20000);
    device->reset();
    return device;
}

std::size_t peakIndex (const std::vector<float>& x, std::size_t from, std::size_t to)
{
    const auto louder = [] (float a, float b) { return std::abs (a) < std::abs (b); };
    return (std::size_t) (std::max_element (x.begin() + (long) from, x.begin() + (long) to, louder) - x.begin());
}

float peakLevel (const Stereo& s, std::size_t from = 0)
{
    return std::max (std::abs (s.left[peakIndex (s.left, from, s.size())]), std::abs (s.right[peakIndex (s.right, from, s.size())]));
}

/** Runs with a tempo that changes from block to block. */
template <typename Tempo>
void runWithTempo (Processor& device, Stereo& audio, Tempo&& tempoAt)
{
    constexpr int size = 64;

    for (int start = 0; start + size <= (int) audio.size(); start += size)
    {
        Block block { audio.left.data() + start, audio.right.data() + start, size };
        block.transport = { tempoAt (start), 0.0, true };
        device.process (block);
    }
}
}

TEST_CASE ("delay passes the common checks", "[dsp][delay]")
{
    checkCommon (DelayDevice::create);

    // Times bend the pitch or fade between two phases of the tone by design; both have
    // their own test below.
    const std::string_view excluded[] { "sync", "leftTime", "rightTime", "leftNote", "rightNote", "offset" };
    checkNoClicks (DelayDevice::create, excluded);
}

TEST_CASE ("synced echoes land within a sample of the beat", "[dsp][delay]")
{
    for (double tempo : { 73.0, 120.0, 141.7 })
        for (auto [note, beats] : { std::pair { "1/1", 4.0 }, { "1/8D", 0.75 }, { "1/4T", 2.0 / 3.0 }, { "1/64", 1.0 / 16.0 } })
        {
            INFO (note << " at " << tempo);
            auto device = neutralDelay();
            set (*device, "leftNote", (float) noteLengthIndex (note));
            Stereo audio (200000);
            audio.left[64] = 0.5f;
            runWithTempo (*device, audio, [&] (int) { return tempo; });
            const double expected = 64 + beats * 48000.0 * 60.0 / tempo;
            CHECK (std::abs ((double) peakIndex (audio.left, 65, audio.size()) - expected) <= 1.0);
        }
}

TEST_CASE ("echoes fade by exactly the feedback amount across the spectrum", "[dsp][delay]")
{
    auto device = neutralDelay();
    set (*device, "sync", 0);
    set (*device, "leftTime", 100);
    set (*device, "feedback", 80);
    device->reset();

    // Each echo of a 50 ms burst is measured on its own.
    for (double hz : { 100.0, 1000.0, 5000.0, 10000.0, 16000.0 })
    {
        device->reset();
        Stereo audio (48000 * 2);
        const auto tone = sine (hz, 0.5f, 48000, 2400);
        std::copy (tone.left.begin(), tone.left.end(), audio.left.begin());
        run (*device, audio, 512);

        const auto echo = [&] (int number)
        {
            const auto start = audio.left.begin() + number * 4800;
            return levelAt ({ start, start + 2400 }, hz, 48000);
        };

        INFO (hz << " Hz: " << echo (11) - echo (1));
        CHECK (echo (11) - echo (1) == Approx (200.0 * std::log10 (0.8)).margin (0.1));
    }
}

TEST_CASE ("feedback over 100 percent stays bounded", "[dsp][delay]")
{
    for (float mode : { 0.0f, 1.0f, 2.0f })
        for (float drive : { 0.0f, 60.0f })
        {
            auto device = neutralDelay();
            set (*device, "mode", mode);
            set (*device, "feedback", 120);
            set (*device, "drive", drive);
            set (*device, "sync", 0);
            set (*device, "leftTime", 40);
            set (*device, "rightTime", 55);
            device->reset();
            auto audio = noise (0.5f, 48000 * 60);
            run (*device, audio, 512);
            const float peak = peakLevel (audio);
            INFO ("mode " << mode << " drive " << drive << " peak " << peak);
            CHECK (peak < 2.0f);
            CHECK (peak > 0.3f);
        }
}

TEST_CASE ("a frozen delay repeats without change", "[dsp][delay]")
{
    auto device = neutralDelay();
    set (*device, "leftNote", (float) noteLengthIndex ("1/4"));
    set (*device, "drive", 50);
    set (*device, "diffusion", 50);
    set (*device, "modulationDepth", 50);
    auto start = noise (0.4f, 48000);
    run (*device, start, 512);
    set (*device, "freeze", 1);
    auto held = noise (0.4f, 24000 * 101);
    run (*device, held, 512);

    float worst = 0;
    for (std::size_t i = 24000 * 100; i < held.size(); ++i)
        worst = std::max (worst, std::abs (held.left[i] - held.left[i - 24000 * 95]));

    CHECK (worst == 0.0f);
    CHECK (peakLevel (held, 24000 * 100) > 0.1f);
}

TEST_CASE ("ping-pong alternates sides", "[dsp][delay]")
{
    auto device = neutralDelay();
    set (*device, "mode", 1);
    set (*device, "leftNote", (float) noteLengthIndex ("1/8"));
    set (*device, "rightNote", (float) noteLengthIndex ("1/8"));
    set (*device, "feedback", 50);
    device->reset();
    Stereo audio (60000);
    audio.left[0] = audio.right[0] = 0.8f;
    run (*device, audio, 512);
    CHECK (audio.left[12000] == Approx (0.8).margin (0.001));
    CHECK (audio.right[12000] == Approx (0.0).margin (0.001));
    CHECK (audio.right[24000] == Approx (0.4).margin (0.001));
    CHECK (audio.left[24000] == Approx (0.0).margin (0.001));
    CHECK (audio.left[36000] == Approx (0.2).margin (0.001));
}

TEST_CASE ("changing the delay time is smooth", "[dsp][delay]")
{
    const auto roughest = [] (const std::vector<float>& x, std::size_t from)
    {
        float worst = 0;
        for (std::size_t i = from + 2; i < x.size(); ++i)
            worst = std::max (worst, std::abs (x[i] - 2 * x[i - 1] + x[i - 2]));
        return worst;
    };

    // The steepest bend of the tone itself, plus what two overlapping copies can add.
    const double hz = 200, bend = 0.25 * std::pow (twoPi * hz / 48000.0, 2.0);

    SECTION ("clean")
    {
        auto device = neutralDelay();
        set (*device, "feedback", 0);
        set (*device, "sync", 0);
        set (*device, "leftTime", 100);
        device->reset();
        auto audio = sine (hz, 0.25f, 48000, 96000);
        run (*device, audio, 512);
        set (*device, "leftTime", 333);
        auto after = sine (hz, 0.25f, 48000, 96000);
        run (*device, after, 512);
        audio.left.insert (audio.left.end(), after.left.begin(), after.left.end());
        CHECK (roughest (audio.left, 48000) < bend * 2.0);
    }

    SECTION ("tempo ramp")
    {
        for (float change : { 0.0f, 1.0f })
        {
            auto device = neutralDelay();
            set (*device, "changeMode", change);
            set (*device, "feedback", 0);
            device->reset();
            auto audio = sine (hz, 0.25f, 48000, 48000 * 6);
            runWithTempo (*device, audio, [] (int sample) { return 120.0 + 40.0 * sample / (48000.0 * 6.0); });
            INFO ("change mode " << change);
            CHECK (roughest (audio.left, 48000) < bend * 2.0);

            float peak = 0;
            for (std::size_t i = 48000; i < audio.size(); ++i)
                peak = std::max (peak, std::abs (audio.left[i]));
            CHECK (peak < 0.27f);
        }
    }

    SECTION ("repitch bends the pitch and settles")
    {
        auto device = neutralDelay();
        set (*device, "changeMode", 0);
        set (*device, "sync", 0);
        set (*device, "feedback", 0);
        set (*device, "leftTime", 400);
        set (*device, "glide", 300);
        device->reset();
        auto audio = sine (hz, 0.25f, 48000, 48000);
        run (*device, audio, 512);
        set (*device, "leftTime", 300);
        auto after = sine (hz, 0.25f, 48000, 96000);
        run (*device, after, 512);
        const std::vector<float> settled (after.left.begin() + 48000, after.left.end());
        CHECK (levelAt (settled, hz, 48000) == Approx (20 * std::log10 (0.25)).margin (0.01));
        CHECK (roughest (after.left, 0) < bend * 6.0);
    }
}

TEST_CASE ("ducking lowers echoes under the dry sound only", "[dsp][delay]")
{
    auto device = neutralDelay();
    set (*device, "duck", 24);
    set (*device, "feedback", 0);
    set (*device, "leftNote", (float) noteLengthIndex ("1/2"));
    device->reset();
    auto audio = sine (1000, 0.5f, 48000, 96000);
    std::fill (audio.left.begin() + 72000, audio.left.end(), 0.0f);
    std::fill (audio.right.begin() + 72000, audio.right.end(), 0.0f);
    run (*device, audio, 512);
    const auto level = [&] (int from) { return levelAt ({ audio.left.begin() + from, audio.left.begin() + from + 4800 }, 1000, 48000); };
    CHECK (level (60000) == Approx (-6.02 - 24.0).margin (0.2));
}

TEST_CASE ("bypass returns the input unchanged", "[dsp][delay]")
{
    auto device = prepared (DelayDevice::create);
    set (*device, "bypass", 1);
    device->reset();
    const auto input = noise (0.5f, 48000);
    auto audio = input;
    run (*device, audio, 512);
    CHECK (audio.left == input.left);
    CHECK (audio.right == input.right);
}
