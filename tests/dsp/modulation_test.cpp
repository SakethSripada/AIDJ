#include "EffectMeasurements.h"
#include "Spectrum.h"
#include "dsp/devices/modulation/ModulationDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <iostream>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using namespace spritz::dsp::modulation;
using Catch::Approx;

namespace
{
constexpr double rateOfTests = 48000;

std::unique_ptr<Processor> device (Type t, std::initializer_list<Setting> settings, Setup setup = {})
{
    auto d = ModulationDevice::create();
    set (*d, "type", (float) t);
    for (auto& s : settings) set (*d, s.id, s.value);
    d->prepare (setup);
    d->reset();
    return d;
}

/** The delay of a tone's phase in seconds, measured in short windows, one every `step` samples. */
std::vector<double> delaysOf (const std::vector<float>& audio, double hz, std::size_t step)
{
    std::vector<double> result;
    const auto window = (std::size_t) std::lround (rateOfTests / hz * 4);
    double last = 0;

    for (std::size_t start = 0; start + window <= audio.size(); start += step)
    {
        std::complex<double> sum = 0;
        for (std::size_t i = 0; i < window; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (twoPi * ((double) i + 0.5) / (double) window);
            sum += w * (double) audio[start + i] * std::polar (1.0, -twoPi * hz * (double) (start + i) / rateOfTests);
        }
        double cycles = -std::arg (sum) / twoPi;
        cycles += std::round (last - cycles);
        last = cycles;
        result.push_back (cycles / hz);
    }
    return result;
}

double steepestCents (const std::vector<double>& delays, std::size_t step)
{
    double steepest = 0;
    for (std::size_t i = 1; i < delays.size(); ++i)
        steepest = std::max (steepest, std::abs (delays[i] - delays[i - 1]) * rateOfTests / (double) step);
    return 1200.0 * std::log2 (1.0 + steepest);
}

double powerDb (const std::vector<float>& x, std::size_t from = 0)
{
    double sum = 0;
    for (std::size_t i = from; i < x.size(); ++i) sum += (double) x[i] * x[i];
    return 10.0 * std::log10 (sum / (double) (x.size() - from) + 1.0e-20);
}

float peakOf (const Stereo& s, std::size_t from = 0)
{
    float peak = 0;
    for (std::size_t i = from; i < s.size(); ++i) peak = std::max ({ peak, std::abs (s.left[i]), std::abs (s.right[i]) });
    return peak;
}

/** Where the response has a minimum near a frequency, to a fraction of a cent. */
double notchNear (Processor& d, double hz)
{
    std::vector<double> places;
    for (double f = hz * 0.97; f < hz * 1.03; f *= 1.0005) places.push_back (f);
    const auto gains = transferFunction (d, places, rateOfTests);
    const auto lowest = std::min_element (gains.begin(), gains.end(), [] (auto a, auto b) { return std::abs (a) < std::abs (b); });
    return places[(std::size_t) (lowest - gains.begin())];
}
}

TEST_CASE ("modulation passes the common checks", "[dsp][modulation]")
{
    checkCommon (ModulationDevice::create);
    auto d = prepared (ModulationDevice::create);
    CHECK (d->latencySamples() == 8);
    checkLatency (*d);
}

TEST_CASE ("every type of modulation passes the common checks", "[dsp][modulation]")
{
    for (int t = 1; t < (int) std::size (typeNames); ++t)
    {
        INFO (typeNames[(std::size_t) t]);
        checkCommon (withDefaults (ModulationDevice::create, { { "type", (float) t }, { "feedback", 60 }, { "age", 40 }, { "lowCut", 150 } }));
    }
}

TEST_CASE ("no setting of any type of modulation clicks", "[dsp][modulation]")
{
    for (int t = 0; t < (int) std::size (typeNames); ++t)
    {
        INFO (typeNames[(std::size_t) t]);
        // The level is the same code for all. Its ramp over 48 dB is just within what the check allows,
        // which a type that is quieter while it is measured would exceed.
        const std::string_view output[] { "output" };
        const Setting settings[] { { "type", (float) t } };
        checkNoClicks (ModulationDevice::create, std::span (output).first (t == 0 ? 0 : 1), settings);
    }
}

TEST_CASE ("a bypassed or dry modulation is the input, later by its latency", "[dsp][modulation]")
{
    for (const char* id : { "bypass", "mix" })
        for (float throughZero : { 0.0f, 1.0f })
        {
            auto d = device (Type::flanger, { { id, id == std::string_view ("mix") ? 0.0f : 1.0f }, { "throughZero", throughZero }, { "lowCut", 200 } });
            CHECK (d->latencySamples() == (throughZero > 0 ? 248 : 8));
            const auto input = noise (0.5f, 9600);
            auto audio = input;
            run (*d, audio, 512);
            const auto late = (std::size_t) d->latencySamples();
            bool isSame = true;
            for (std::size_t i = late; i < audio.size(); ++i) isSame = isSame && audio.left[i] == input.left[i - late];
            CHECK (isSame);
        }
}

TEST_CASE ("vibrato bends the pitch by its depth at any speed", "[dsp][modulation]")
{
    for (float hz : { 2.0f, 5.0f, 9.0f })
        for (float percent : { 25.0f, 100.0f })
        {
            auto d = device (Type::vibrato, { { "pulseRate", hz }, { "depth", percent } });
            auto audio = sine (3000, 0.25f, rateOfTests, 96000);
            run (*d, audio, 512);
            // A semitone up at full depth; the swing of the delay is in proportion to the depth.
            const double expected = 1200.0 * std::log2 (1.0 + percent * 0.01 * (std::exp2 (1.0 / 12.0) - 1.0));
            const double cents = steepestCents (delaysOf ({ audio.left.begin() + 24000, audio.left.end() }, 3000, 32), 32);
            INFO (hz << " Hz " << percent << " %: " << cents << " of " << expected);
            CHECK (cents == Approx (expected).margin (2.0));
        }
}

TEST_CASE ("moving delays leave no spurs", "[dsp][modulation]")
{
    auto d = device (Type::vibrato, { { "pulseRate", 6 }, { "depth", 50 } });
    auto audio = sine (10000, 0.5f, rateOfTests, 65536 + 24000);
    run (*d, audio, 512);
    const Spectrum spectrum (audio.left, rateOfTests, 24000);

    // Half a semitone of 10 kHz is 300 Hz to each side, plus some multiples of the rate.
    // The rest is the ripple of the delay line's kernels of 16 samples.
    const double worst = std::max (spectrum.worstSpurDb (1.0e9, 100, 9300), spectrum.worstSpurDb (1.0e9, 10700, 20000)) - spectrum.levelDb (10000);
    std::cout << "modulation: spurs of a 10 kHz tone " << worst << " dB\n";
    CHECK (worst < -74.0);
}

TEST_CASE ("the notches of the phaser are where the theory puts them", "[dsp][modulation]")
{
    for (int numStages : { 4, 6, 12 })
        for (float back : { 0.0f, 60.0f, 95.0f, -80.0f })
        {
            auto d = device (Type::phaser, { { "stages", (float) numStages }, { "center", 1000 }, { "range", 0 }, { "feedback", back } });
            const double g = std::tan (pi * 1000 / rateOfTests);

            for (int k = 0; k < numStages / 2; ++k)
            {
                // The stages share an odd number of half turns between them.
                const double turned = std::tan (pi * (2 * k + 1) / (2.0 * numStages));
                const double expected = std::atan (g * turned) * rateOfTests / pi;
                if (expected > 18000) continue;
                INFO (numStages << " stages, feedback " << back << ", notch at " << expected);
                CHECK (notchNear (*d, expected) == Approx (expected).epsilon (0.002));
                const double at[] { expected };
                CHECK (decibels (transferFunction (*d, at, rateOfTests)[0]) < -35.0);
            }
        }
}

TEST_CASE ("the flanger cancels at odd multiples of half its rate of delay", "[dsp][modulation]")
{
    for (float milliseconds : { 0.1f, 0.45f, 2.0f })
        for (float back : { 0.0f, 80.0f, -80.0f })
        {
            auto d = device (Type::flanger, { { "flangerDelay", milliseconds }, { "depth", 0 }, { "feedback", back } });
            for (int k : { 0, 1, 5 })
            {
                const double expected = (2 * k + 1) * 500.0 / milliseconds;
                if (expected > 16000) continue;
                INFO (milliseconds << " ms, feedback " << back << ", notch at " << expected);
                CHECK (notchNear (*d, expected) == Approx (expected).epsilon (0.005));
            }

            // And its peaks are half way between, also with feedback, as the loop is exactly as long.
            const double peak = 1000.0 / milliseconds;
            const double at[] { peak * 0.97, peak, peak * 1.03 };
            if (peak > 12000 || back <= 0) continue;
            const auto gains = transferFunction (*d, at, rateOfTests);
            CHECK (std::abs (gains[1]) > std::abs (gains[0]));
            CHECK (std::abs (gains[1]) > std::abs (gains[2]));
        }
}

TEST_CASE ("a flanger goes through zero when it may", "[dsp][modulation]")
{
    // With both at the same place the two add up, and to either side a high tone is canceled.
    auto d = device (Type::flanger, { { "throughZero", 1 }, { "flangerDelay", 2 }, { "depth", 100 }, { "spread", 0 }, { "rate", 1 } });
    const auto input = noise (0.25f, 48000);
    auto audio = input;
    run (*d, audio, 512);
    const auto late = (std::size_t) d->latencySamples();
    double nearest = 1.0e9;
    std::size_t place = 0;

    for (std::size_t i = 6000; i + late + 64 < audio.size(); i += 8)
    {
        double difference = 0;
        for (std::size_t n = i; n < i + 16; ++n) difference += std::abs (audio.left[n + late] - 1.4142 * input.left[n]);
        if (difference < nearest) { nearest = difference; place = i; }
    }

    INFO (place);
    CHECK (nearest / 16 < 0.02);
    CHECK (std::abs ((double) place + (double) late - 24000) < 60);      // half a turn of a sine
}

TEST_CASE ("full feedback stays bounded while everything sweeps", "[dsp][modulation]")
{
    for (auto t : { Type::flanger, Type::phaser })
        for (float back : { -98.0f, 98.0f })
            for (float throughZero : { 0.0f, 1.0f })
            {
                auto d = device (t, { { "feedback", back }, { "depth", 100 }, { "range", 5 }, { "stages", 24 }, { "rate", 3 }, { "flangerDelay", 1 }, { "throughZero", throughZero } });
                auto audio = noise (0.9f, 48000 * 20);
                run (*d, audio, 512);
                INFO ("feedback " << back << " peak " << peakOf (audio));
                CHECK (peakOf (audio) < 4.0f);

                Stereo silence (96000);
                run (*d, silence, 512);
                CHECK (peakOf (silence, 90000) < 1.0e-3f);
            }
}

TEST_CASE ("the horn's Doppler shift follows from its size and speed", "[dsp][modulation]")
{
    for (auto [setting, rpm] : { std::pair { Speed::fast, 400.0 }, std::pair { Speed::slow, 48.0 } })
    {
        auto d = device (Type::rotary, { { "speed", (float) setting }, { "spread", 0 }, { "drive", 0 } });
        constexpr int apart = 960;
        const int numClicks = setting == Speed::fast ? 150 : 200;
        Stereo audio ((std::size_t) (apart * numClicks));
        for (int i = 0; i < numClicks; ++i) audio.left[(std::size_t) (i * apart)] = audio.right[(std::size_t) (i * apart)] = 0.5f;
        run (*d, audio, 512);

        // When each click arrives, fitted with a sine of the horn's speed.
        double sines = 0, cosines = 0, sinesSquared = 0, cosinesSquared = 0, mean = 0;
        std::vector<double> late, angle;
        for (int i = 2; i < numClicks; ++i)
        {
            const auto start = audio.left.begin() + i * apart;
            const auto top = std::max_element (start, start + 90, [] (float a, float b) { return std::abs (a) < std::abs (b); });
            const double before = std::abs (top[-1]), here = std::abs (*top), after = std::abs (top[1]);
            late.push_back ((double) (top - start) + 0.5 * (before - after) / (before - 2 * here + after));
            angle.push_back (twoPi * rpm / 60.0 * i * apart / rateOfTests);
            mean += late.back();
        }
        mean /= (double) late.size();
        for (std::size_t i = 0; i < late.size(); ++i)
        {
            sines += (late[i] - mean) * std::sin (angle[i]);
            cosines += (late[i] - mean) * std::cos (angle[i]);
            sinesSquared += std::sin (angle[i]) * std::sin (angle[i]);
            cosinesSquared += std::cos (angle[i]) * std::cos (angle[i]);
        }

        const double reach = std::hypot (sines / sinesSquared, cosines / cosinesSquared) / rateOfTests;
        const double cents = 1200.0 * std::log2 (1.0 + twoPi * rpm / 60.0 * reach);
        const double expected = 1200.0 * std::log2 (1.0 + twoPi * rpm / 60.0 * 0.19 / 343.0);
        std::cout << "modulation: horn at " << rpm << " rpm " << cents << " cents, by the formula " << expected << "\n";
        CHECK (cents == Approx (expected).margin (2.0));
    }
}

TEST_CASE ("the rotary speaker takes its time to change speed, the horn less than the drum", "[dsp][modulation]")
{
    Values values {};
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = table[i].defaultValue;
    Rotary rotary;
    rotary.prepare (rateOfTests, 8);
    rotary.reset (values);
    values[speed] = (float) Speed::fast;

    std::vector<float> silence (16), left (16), right (16);
    std::array<double, 2> reached {}, last = rotary.angles();
    for (int tick = 0; tick < 3000 * 8; ++tick)
    {
        Chunk chunk { .ahead = { silence.data(), silence.data() }, .dry = { silence.data(), silence.data() }, .output = { left.data(), right.data() }, .numSamples = 16 };
        rotary.process (chunk, values);
        const auto now = rotary.angles();
        for (std::size_t i = 0; i < 2; ++i)
        {
            double moved = now[i] - last[i];
            moved -= std::round (moved);
            if (reached[i] == 0 && std::abs (moved) * 3000 * 60 > 0.9 * (i == 0 ? 400 : 340)) reached[i] = tick / 3000.0;
        }
        last = now;
    }

    INFO (reached[0] << " and " << reached[1] << " s to 90 %");
    CHECK (reached[0] == Approx (0.97).margin (0.1));
    CHECK (reached[1] == Approx (3.9).margin (0.3));
}

TEST_CASE ("a tremolo moves the level by its depth and a full panning by turns", "[dsp][modulation]")
{
    for (float turn : { 0.0f, 100.0f })
    {
        auto d = device (Type::tremolo, { { "pulseRate", 4 }, { "depth", 60 }, { "panning", turn } });
        Stereo audio (24000);
        std::fill (audio.left.begin(), audio.left.end(), 0.5f);
        audio.right = audio.left;
        run (*d, audio, 512);

        double worst = 0;
        for (std::size_t i = 100; i < audio.size(); ++i)
        {
            const double at = std::cos (twoPi * 4 * (double) i / rateOfTests);
            worst = std::max (worst, std::abs (audio.left[i] - 0.5 * (1 - 0.6 * 0.5 * (1 - at))));
            worst = std::max (worst, std::abs (audio.right[i] - 0.5 * (1 - 0.6 * 0.5 * (1 - (turn > 0 ? -at : at)))));
        }
        CHECK (worst < 0.002);
    }
}

TEST_CASE ("a harmonic tremolo moves lows and highs against each other", "[dsp][modulation]")
{
    const auto levels = [] (double hz)
    {
        auto d = device (Type::harmonicTremolo, { { "pulseRate", 2 }, { "depth", 100 } });
        auto audio = sine (hz, 0.5f, rateOfTests, 48000);
        run (*d, audio, 512);
        const auto around = [&] (long at) { return powerDb ({ audio.left.begin() + at - 960, audio.left.begin() + at + 960 }); };
        return around (24000) - around (36000);             // on the beat against between two
    };
    CHECK (levels (60) > 15.0);
    CHECK (levels (8000) < -15.0);

    // Without depth its two halves are the sound again.
    auto still = device (Type::harmonicTremolo, { { "depth", 0 } });
    for (double hz : { 100.0, 700.0, 5000.0 }) CHECK (responseDb (*still, hz, rateOfTests) == Approx (0.0).margin (0.01));
}

TEST_CASE ("doubled voices wander by their detune and stay in mono", "[dsp][modulation]")
{
    // The copy alone is what is left of the mix without the dry sound.
    Copies doubler (Type::doubler);
    Values values {};
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = table[i].defaultValue;
    values[detune] = 15;
    doubler.prepare (rateOfTests, 8);
    doubler.reset (values);

    const auto input = sine (3000, 0.25f, rateOfTests, 48000 * 12);
    const std::vector<float> silence (input.size());
    Stereo output (input.size());
    for (std::size_t at = 0; at < input.size(); at += tickLength)
    {
        Chunk chunk { .ahead = { input.left.data() + at, input.right.data() + at }, .dry = { silence.data() + at, silence.data() + at },
                      .output = { output.left.data() + at, output.right.data() + at }, .numSamples = tickLength, .seconds = (double) at / rateOfTests };
        doubler.process (chunk, values);
    }

    for (auto* side : { &output.left, &output.right })
    {
        const double cents = steepestCents (delaysOf ({ side->begin() + 4800, side->end() }, 3000, 64), 64);
        INFO (cents);
        CHECK (cents < 15.5);
        CHECK (cents > 9.0);
    }

    for (float numPairs : { 1.0f, 4.0f })
    {
        auto d = device (Type::doubler, { { "pairs", numPairs } });
        auto audio = noise (0.25f, 48000 * 4);
        audio.right = audio.left;
        const double before = powerDb (audio.left);
        run (*d, audio, 512);
        auto mono = audio.left;
        for (std::size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (audio.left[i] + audio.right[i]);
        const double loss = 0.5 * (powerDb (audio.left, 9600) + powerDb (audio.right, 9600)) - powerDb (mono, 9600);
        std::cout << "modulation: a doubler of " << numPairs << " pairs loses " << loss << " dB in mono\n";
        CHECK (loss < 3.0);
        CHECK (powerDb (audio.left, 9600) == Approx (before).margin (1.0));
    }
}

TEST_CASE ("synced movement is where the song is", "[dsp][modulation]")
{
    // The square tremolo is up for the first half of each beat, wherever playback starts.
    for (double startBeat : { 0.0, 7.25, 1000.5 })
    {
        auto d = device (Type::tremolo, { { "sync", 1 }, { "pulseDivision", (float) noteLengthIndex ("1/4") }, { "shape", (float) Shape::square }, { "depth", 100 } });
        Stereo audio (48000);
        std::fill (audio.left.begin(), audio.left.end(), 0.5f);
        audio.right = audio.left;
        run (*d, audio, 512, {}, nullptr, startBeat);

        for (std::size_t i = 4800; i < audio.size(); i += 100)
        {
            const double beat = startBeat + (double) i / 24000.0, place = beat - std::floor (beat);
            INFO ("beat " << beat);
            if (place > 0.05 && place < 0.4) CHECK (audio.left[i] > 0.49f);
            if (place > 0.55 && place < 0.9) CHECK (audio.left[i] < 0.01f);
        }
    }
}

TEST_CASE ("movement glides when the song jumps", "[dsp][modulation]")
{
    for (auto t : { Type::chorus, Type::flanger, Type::phaser, Type::vibrato, Type::tremolo })
    {
        auto d = device (t, { { "sync", 1 }, { "division", (float) noteLengthIndex ("1/2") }, { "pulseDivision", (float) noteLengthIndex ("1/4") } });
        auto first = sine (200, 0.25f, rateOfTests, 48000), second = first;
        run (*d, first, 480, {}, nullptr, 0.1);
        run (*d, second, 480, {}, nullptr, 9.43);
        first.left.insert (first.left.end(), second.left.begin(), second.left.end());

        const auto roughness = [&] (std::size_t from, std::size_t to)
        {
            float worst = 0;
            for (auto n = from; n < to; ++n) worst = std::max (worst, std::abs (first.left[n] - 2 * first.left[n - 1] + first.left[n - 2]));
            return worst;
        };
        INFO (typeNames[(std::size_t) t]);
        CHECK (roughness (47990, 60000) < 1.6f * roughness (24000, 47990) + 1.0e-4f);
    }
}

TEST_CASE ("the lows stay still below the low cut", "[dsp][modulation]")
{
    for (auto t : { Type::chorus, Type::phaser, Type::tremolo })
    {
        const auto movement = [t] (float cut)
        {
            auto d = device (t, { { "lowCut", cut }, { "depth", 100 }, { "rate", 2 }, { "center", 100 } });
            auto audio = sine (50, 0.25f, rateOfTests, 96000);
            const auto input = audio;
            run (*d, audio, 512);
            double lowest = 0, highest = -200;
            for (std::size_t at = 24000; at + 1920 < audio.size(); at += 1920)
            {
                const double level = powerDb ({ audio.left.begin() + (long) at, audio.left.begin() + (long) at + 1920 });
                lowest = std::min (lowest, level);
                highest = std::max (highest, level);
            }
            return highest - lowest;
        };
        INFO (typeNames[(std::size_t) t] << " " << movement (400) << " against " << movement (20));
        CHECK (movement (400) < 1.0);
        CHECK (movement (400) < 0.5 * movement (20));
    }
}

TEST_CASE ("an aged chorus is darker, and silent without sound", "[dsp][modulation]")
{
    Values values {};
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = table[i].defaultValue;
    const auto level = [&] (float age, double hz)
    {
        values[modulation::age] = age;
        AgedInput input;
        input.prepare (rateOfTests);
        input.reset (values);
        auto audio = sine (hz, 0.1f, rateOfTests, 48000);
        for (std::size_t i = 0; i < audio.size(); ++i) input.process (audio.left[i], audio.right[i]);
        return levelAt (audio.left, hz, rateOfTests) + 20.0;
    };
    CHECK (level (0, 10000) == Approx (0.0).margin (0.01));
    CHECK (level (100, 200) == Approx (0.0).margin (0.5));
    CHECK (level (100, 10000) < -15.0);

    auto d = device (Type::chorus, { { "age", 100 } });
    Stereo silence (48000);
    run (*d, silence, 512);
    CHECK (peakOf (silence) == 0.0f);
}

TEST_CASE ("what each type of modulation costs", "[dsp][modulation][cost]")
{
    for (int t = 0; t < (int) std::size (typeNames); ++t)
    {
        auto d = device ((Type) t, {});
        const double usual = cpuPercent (*d);
        auto most = device ((Type) t, { { "voices", 8 }, { "pairs", 4 }, { "stages", 24 }, { "feedback", 90 }, { "age", 50 }, { "lowCut", 150 }, { "highCut", 8000 } });
        const double full = cpuPercent (*most);
        std::cout << "modulation: " << typeNames[(std::size_t) t] << " " << usual << " % of a core, at most " << full << " %\n";
        CHECK (usual < 3.0);
    }
}
