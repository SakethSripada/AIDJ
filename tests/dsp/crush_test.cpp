#include "EffectMeasurements.h"
#include "Spectrum.h"
#include "dsp/devices/crush/CrushDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <iostream>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
std::unique_ptr<Processor> crusher (std::initializer_list<Setting> settings)
{
    auto d = prepared (CrushDevice::create);
    for (auto& s : settings) set (*d, s.id, s.value);
    d->reset();
    return d;
}

/** The loudest thing up to 18 kHz that is neither the tone nor what sampling it at `sampled` makes of it. */
double strayDb (Processor& d, double hz, double sampled)
{
    auto audio = sine (hz, 0.8f, 48000, 65536 + 4800);
    run (d, audio, 512);
    const auto levels = windowedSpectrum (std::span<const float> (audio.left).subspan (4800), 17);
    const double bin = 48000.0 / 65536;
    double worst = 1.0e-9;

    for (std::size_t i = 20; i < (std::size_t) (18000 / bin); ++i)
    {
        const double at = (double) i * bin;
        double nearest = std::abs (at - hz);
        for (int k = 1; k * sampled < 60000; ++k) nearest = std::min ({ nearest, std::abs (at - (k * sampled - hz)), std::abs (at - (k * sampled + hz)) });
        if (nearest > 8 * bin) worst = std::max (worst, levels[i]);
    }
    return 20.0 * std::log10 (worst / 0.8);
}
}

TEST_CASE ("crush passes the common checks", "[dsp][crush]")
{
    checkCommon (CrushDevice::create);
    checkCommon (withDefaults (CrushDevice::create, { { "scale", 1 }, { "dither", 100 }, { "jitter", 100 }, { "cleanInput", 1 }, { "rate", 3000 } }));
    auto d = crusher ({ { "bits", 16 }, { "rate", 48000 } });
    checkLatency (*d);
}

TEST_CASE ("no setting of crush clicks", "[dsp][crush]")
{
    // On its way between two rates the staircase has steps of its own, which are what it is for.
    const std::string_view excluded[] { "rate" };
    checkNoClicks (CrushDevice::create, excluded);
}

TEST_CASE ("coarse steps with dither stay within full scale", "[dsp][crush]")
{
    for (float scale : { 0.0f, 1.0f })
        for (float bits : { 1.0f, 2.0f, 4.0f })
        {
            auto d = crusher ({ { "scale", scale }, { "bits", bits }, { "dither", 100 }, { "rate", 48000 } });
            auto audio = sine (440, 0.5f, 48000, 48000);
            run (*d, audio, 512);
            INFO ("scale " << scale << " bits " << bits);
            CHECK (std::ranges::max (audio.left, {}, [] (float x) { return std::abs (x); }) < 1.5f);        // full scale, and the ripple of a clean step
        }
}

TEST_CASE ("crush at full rate and 16 bits is the sound itself", "[dsp][crush]")
{
    auto d = crusher ({ { "bits", 16 }, { "rate", 48000 } });
    const auto input = noise (0.5f, 9600);
    auto audio = input;
    run (*d, audio, 512);
    float worst = 0;
    for (std::size_t i = 10; i < audio.size(); ++i) worst = std::max (worst, std::abs (audio.left[i] - input.left[i - 10]));
    CHECK (worst <= std::exp2 (-16.0f) * 1.01f);
}

TEST_CASE ("each bit is worth six decibels", "[dsp][crush]")
{
    for (float bits : { 4.0f, 6.0f, 8.0f, 9.5f, 12.0f })
    {
        auto d = crusher ({ { "bits", bits }, { "rate", 48000 } });
        const double hz = 48000.0 * 1361 / 65536;
        auto audio = sine (hz, 0.9999f, 48000, 65536 + 4800);
        run (*d, audio, 512);
        const double measured = -distortionAndNoiseDb ({ audio.left.begin() + 4800, audio.left.end() }, hz, 48000);
        INFO (bits << " bits: " << measured << " dB");
        CHECK (measured == Approx (6.02 * bits + 1.76).margin (bits < 5 ? 1.0 : 0.5));
    }
}

TEST_CASE ("smooth steps add only the overtones of the chosen rate", "[dsp][crush]")
{
    for (double rate : { 3170.0, 7300.0, 13333.0 })
    {
        auto smooth = crusher ({ { "bits", 16 }, { "rate", (float) rate } });
        auto harsh = crusher ({ { "bits", 16 }, { "rate", (float) rate }, { "smooth", 0 } });
        const double clean = strayDb (*smooth, 1000, rate), dirty = strayDb (*harsh, 1000, rate);
        std::cout << "crush: at " << rate << " Hz strays are at " << clean << " dB, and at " << dirty << " dB without smoothing\n";
        CHECK (clean < -65.0);
        CHECK (dirty > clean + 20.0);
    }
}

TEST_CASE ("a low rate folds what lies above its half, unless the input is cleaned", "[dsp][crush]")
{
    const auto folded = [] (float clean)
    {
        auto d = crusher ({ { "bits", 16 }, { "rate", 6000 }, { "cleanInput", clean } });
        auto audio = sine (5000, 0.5f, 48000, 48000);
        run (*d, audio, 512);
        return levelAt (audio.left, 1000, 48000);           // 6000 - 5000
    };
    CHECK (folded (0) > -12.0);
    CHECK (folded (1) < folded (0) - 20.0);
}

TEST_CASE ("silence stays silent and logarithmic steps keep quiet sound", "[dsp][crush]")
{
    auto d = crusher ({ { "bits", 3 }, { "dither", 100 }, { "scale", 1 } });
    auto start = noise (0.5f, 9600);
    run (*d, start, 512);
    Stereo silence (48000);
    run (*d, silence, 512);
    CHECK (*std::max_element (silence.left.begin() + 24000, silence.left.end()) == 0.0f);

    const auto level = [] (float scale)
    {
        auto device = crusher ({ { "bits", 4 }, { "scale", scale } });
        auto audio = sine (300, 0.02f, 48000, 48000);
        run (*device, audio, 512);
        return levelAt (audio.left, 300, 48000);
    };
    CHECK (level (0) < -100.0);
    CHECK (level (1) > -40.0);
}

TEST_CASE ("the rate follows the notes", "[dsp][crush]")
{
    auto d = crusher ({ { "bits", 16 }, { "rate", 5000 }, { "followNotes", 1 } });
    const NoteEvent note { NoteEvent::Type::on, 0, 1, 72.0f };
    auto audio = sine (1000, 0.5f, 48000, 48000);
    run (*d, audio, 512, std::span (&note, 1));
    const std::vector<float> settled (audio.left.begin() + 12000, audio.left.end());
    CHECK (levelAt (settled, 9000, 48000) > -40.0);         // of a rate an octave up
    CHECK (levelAt (settled, 4000, 48000) < -65.0);         // of the rate as it is set
}

TEST_CASE ("what crush costs", "[dsp][crush][cost]")
{
    auto usual = prepared (CrushDevice::create);
    auto most = crusher ({ { "rate", 40000 }, { "scale", 1 }, { "dither", 100 }, { "jitter", 50 }, { "cleanInput", 1 }, { "highCut", 8000 } });
    std::cout << "crush: " << cpuPercent (*usual) << " % of a core, at most " << cpuPercent (*most) << " %\n";
}
