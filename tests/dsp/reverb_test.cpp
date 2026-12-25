#include "ReverbAnalysis.h"
#include "dsp/core/Math.h"
#include "dsp/devices/reverb/ReverbDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
constexpr std::string_view modes[] { "room", "hall", "plate", "ambient" };
constexpr float hall = 1, plate = 2;

using Settings = std::initializer_list<std::pair<std::string_view, float>>;

/** Only reverb, starting at once, with nothing cut from either end. */
std::unique_ptr<Processor> wetReverb (Settings settings, int blockSize = 512, double sampleRate = 48000)
{
    auto device = prepared (ReverbDevice::create, { sampleRate, blockSize });

    for (auto [id, value] : { std::pair { "mix", 100.0f }, { "lowCut", 20.0f }, { "highCut", 20000.0f }, { "predelay", 0.0f } })
        set (*device, id, value);

    for (auto [id, value] : settings)
        set (*device, id, value);

    device->reset();
    return device;
}

Stereo impulseResponse (Settings settings, double seconds, double sampleRate = 48000)
{
    Stereo response ((std::size_t) (seconds * sampleRate));
    response.left[0] = response.right[0] = 1.0f;
    run (*wetReverb (settings, 512, sampleRate), response, 512);
    return response;
}

std::span<const float> part (const std::vector<float>& x, double fromSeconds, std::size_t count)
{
    return std::span (x).subspan ((std::size_t) (fromSeconds * 48000), count);
}

double levelDb (const Stereo& s, double fromSeconds, std::size_t count)
{
    const double l = rms (part (s.left, fromSeconds, count)), r = rms (part (s.right, fromSeconds, count));
    return 10.0 * std::log10 (0.5 * (l * l + r * r));
}

/** What the decay parameters promise at one frequency: the rates of loss add up, and each
    shelf has half its effect at its corner. */
double promisedTime (double seconds, double lowRatio, double lowHz, double highRatio, double highHz, double hz)
{
    const double low = 1.0 / (1.0 + (hz / lowHz) * (hz / lowHz)), high = 1.0 / (1.0 + (highHz / hz) * (highHz / hz));
    return seconds / (1.0 + low * (1.0 / lowRatio - 1.0) + high * (1.0 / highRatio - 1.0));
}

/** The average of both channels, which halves the scatter of the measurement. */
double measuredTime (const Stereo& response, double hz, double sampleRate = 48000)
{
    return 0.5 * (reverbTime (response.left, hz, sampleRate) + reverbTime (response.right, hz, sampleRate));
}
}

TEST_CASE ("reverb passes the common checks", "[dsp][reverb]")
{
    checkCommon (ReverbDevice::create);
    checkNoClicks (ReverbDevice::create);
}

TEST_CASE ("every reverb mode is independent of block size", "[dsp][reverb]")
{
    for (float mode = 0; mode < 4; ++mode)
    {
        auto reference = noise (0.25f, 24000);
        run (*wetReverb ({ { "mode", mode } }), reference, 480);

        for (int size : { 1, 17, 4096 })
        {
            INFO (modes[(int) mode] << ", blocks of " << size);
            auto audio = noise (0.25f, 24000);
            run (*wetReverb ({ { "mode", mode } }, size), audio, size);
            CHECK (differenceDb (reference, audio) < -120.0);
        }
    }
}

TEST_CASE ("reverb time matches the decay setting in every band", "[dsp][reverb]")
{
    for (float mode = 0; mode < 4; ++mode)
        for (float seconds : { 1.0f, 2.0f, 6.0f })
        {
            const auto response = impulseResponse ({ { "mode", mode }, { "decay", seconds }, { "highDecay", 1.0f } }, seconds * 1.2);

            for (double hz : { 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0 })
            {
                INFO (modes[(int) mode] << ", " << seconds << " s, " << hz << " Hz");
                CHECK (measuredTime (response, hz) == Approx (seconds).epsilon (hz > 4000.0 ? 0.1 : 0.05));
            }
        }
}

TEST_CASE ("low and high decay shape the reverb time", "[dsp][reverb]")
{
    for (float mode : { hall, plate })
        for (double rate : { 48000.0, 96000.0 })
        {
            const auto response = impulseResponse ({ { "mode", mode }, { "decay", 2.0f }, { "lowDecay", 1.5f }, { "highDecay", 0.4f } }, 4.0, rate);

            for (double hz : { 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0 })
            {
                INFO (modes[(int) mode] << ", " << hz << " Hz at " << rate);
                CHECK (measuredTime (response, hz, rate) == Approx (promisedTime (2.0, 1.5, 250, 0.4, 5000, hz)).epsilon (hz > 4000.0 ? 0.1 : 0.05));
            }
        }
}

TEST_CASE ("the reverb becomes dense quickly", "[dsp][reverb]")
{
    for (auto [mode, limit] : { std::pair { 0.0f, 0.03 }, { hall, 0.06 }, { plate, 0.03 } })
        for (float seconds : { 1.0f, 2.0f, 8.0f })
        {
            const auto response = impulseResponse ({ { "mode", mode }, { "decay", seconds } }, 0.5);
            INFO (modes[(int) mode] << ", " << seconds << " s");
            CHECK (timeToEchoDensity (response.left, 0.9, 48000) <= limit);
            CHECK (timeToEchoDensity (response.right, 0.9, 48000) <= limit);

            // Once dense it must stay dense rather than break up into echoes again.
            for (double from : { 0.1, 0.2, 0.3 })
            {
                const auto later = part (response.left, from, 4800);
                CHECK (timeToEchoDensity ({ later.begin(), later.end() }, 0.8, 48000) < 0.03);
            }
        }
}

TEST_CASE ("no single frequency rings in the tail", "[dsp][reverb]")
{
    constexpr std::size_t window = 65536;

    for (float mode = 0; mode < 4; ++mode)
        for (float seconds : { 1.0f, 2.0f, 6.0f })
        {
            // Long decays belong in large spaces; a small room really does ring for six seconds.
            if (mode == 0 && seconds > 2.0f)
                continue;

            const auto response = impulseResponse ({ { "mode", mode }, { "decay", seconds }, { "highDecay", 1.0f } }, seconds * 0.5 + 1.5);
            INFO (modes[(int) mode] << ", " << seconds << " s");
            CHECK (strongestResonanceDb (part (response.left, seconds * 0.5, window), part (response.right, seconds * 0.5, window), 48000) < 12.0);
        }
}

TEST_CASE ("the tail is wide but survives mono", "[dsp][reverb]")
{
    for (float mode = 0; mode < 4; ++mode)
    {
        const auto response = impulseResponse ({ { "mode", mode } }, 2.0);
        const auto left = part (response.left, 0.2, 48000), right = part (response.right, 0.2, 48000);
        std::vector<float> mono;

        for (std::size_t i = 0; i < left.size(); ++i)
            mono.push_back (0.5f * (left[i] + right[i]));

        INFO (modes[(int) mode] << ": correlation " << correlation (left, right));
        CHECK (std::abs (correlation (left, right)) < 0.2);
        CHECK (20.0 * std::log10 (rms (mono)) - levelDb (response, 0.2, 48000) > -3.0);
    }
}

TEST_CASE ("a frozen reverb holds its level", "[dsp][reverb]")
{
    for (float mode = 0; mode < 4; ++mode)
    {
        auto device = wetReverb ({ { "mode", mode } });
        auto start = noise (0.25f, 96000);
        run (*device, start, 512);
        set (*device, "freeze", 1);

        // Sound arriving while it is frozen must not get in.
        auto held = noise (0.25f, 48000 * 62);
        run (*device, held, 512);
        const double before = levelDb (held, 1.0, 48000), after = levelDb (held, 61.0, 48000);
        INFO (modes[(int) mode] << ": " << before << " dB, then " << after << " dB");
        CHECK (before > -30.0);
        CHECK (std::abs (after - before) < 0.5);
    }
}

TEST_CASE ("switching mode and size in the middle of a tail is smooth", "[dsp][reverb]")
{
    auto device = wetReverb ({ { "decay", 6.0f } });
    const auto roughest = [] (const Stereo& s)
    {
        float worst = 0;
        for (std::size_t i = 2; i < s.size(); ++i)
            worst = std::max (worst, std::abs (s.left[i] - 2 * s.left[i - 1] + s.left[i - 2]));
        return worst;
    };

    auto warmUp = sine (200, 0.25f, 48000, 96000);
    run (*device, warmUp, 512);
    std::copy (warmUp.left.end() - 24000, warmUp.left.end(), warmUp.left.begin());
    warmUp.left.resize (24000);
    warmUp.right.resize (24000);
    const float settled = roughest (warmUp);

    for (auto [id, value] : { std::pair { "mode", plate }, { "size", 40.0f }, { "mode", 3.0f }, { "size", 200.0f }, { "mode", 0.0f } })
    {
        INFO (id << " to " << value);
        set (*device, id, value);
        auto audio = sine (200, 0.25f, 48000, 24000);
        run (*device, audio, 512);
        CHECK (roughest (audio) < settled * 3.0f + 0.002f);
    }
}

TEST_CASE ("predelay holds the reverb back by the set time", "[dsp][reverb]")
{
    const auto firstSound = [] (const Stereo& s)
    {
        return std::find_if (s.left.begin(), s.left.end(), [] (float x) { return std::abs (x) > 1.0e-5f; }) - s.left.begin();
    };

    const auto none = firstSound (impulseResponse ({}, 1.0));
    CHECK (firstSound (impulseResponse ({ { "predelay", 100.0f } }, 1.0)) - none == 4800);
    CHECK (firstSound (impulseResponse ({ { "predelaySync", 1.0f }, { "predelayNote", (float) noteLengthIndex ("1/16") } }, 1.0)) - none == 6000);
}
