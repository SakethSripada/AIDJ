#include "EffectMeasurements.h"
#include "Spectrum.h"
#include "dsp/devices/shifter/ShifterDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <iostream>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
enum { shiftMode, oppositeMode, ringMode };

std::unique_ptr<Processor> shifterWith (std::initializer_list<Setting> settings)
{
    auto d = prepared (ShifterDevice::create);
    for (auto& s : settings) set (*d, s.id, s.value);
    d->reset();
    return d;
}

Stereo processed (std::initializer_list<Setting> settings, double hz, std::size_t length = 65536 + 9600)
{
    auto d = shifterWith (settings);
    auto audio = sine (hz, 0.5f, 48000, length);
    run (*d, audio, 512);
    return audio;
}

double rms (std::span<const float> x)
{
    double sum = 0;
    for (float y : x) sum += (double) y * (double) y;
    return std::sqrt (sum / (double) x.size());
}

/** The mean frequency of a tone over a time, from how far its phase turns. */
double frequencyOf (const std::vector<float>& x, double near, double rate)
{
    const std::size_t window = 9600, apart = x.size() - window;
    const auto phase = [&] (std::size_t start)
    {
        std::complex<double> sum = 0;
        for (std::size_t i = 0; i < window; ++i)
            sum += (0.5 - 0.5 * std::cos (twoPi * (double) i / (double) window)) * (double) x[start + i] * std::polar (1.0, -twoPi * near * (double) (start + i) / rate);
        return std::arg (sum) / twoPi;
    };
    double turned = phase (apart) - phase (0);
    turned -= std::round (turned);
    return near + turned * rate / (double) apart;
}
}

TEST_CASE ("shifter passes the common checks", "[dsp][shifter]")
{
    checkCommon (ShifterDevice::create);
    checkCommon (withDefaults (ShifterDevice::create, { { "mode", ringMode }, { "carrier", 2 }, { "feedback", 80 }, { "delay", 0.5f }, { "lfoDepth", 200 }, { "drive", 60 } }));
}

TEST_CASE ("no setting of the shifter clicks", "[dsp][shifter]")
{
    // The delay fades between two places, which the echo test of the delay covers.
    const std::string_view excluded[] { "delay", "division", "sync" };
    for (float mode : { 0.0f, 1.0f, 2.0f })
    {
        const Setting settings[] { { "mode", mode }, { "feedback", 30 }, { "shift", 5 } };
        INFO ("mode " << mode);
        checkNoClicks (ShifterDevice::create, excluded, settings);
    }
}

TEST_CASE ("a shift moves tones by exactly its hertz and leaves nothing else", "[dsp][shifter]")
{
    double worst = -200;
    for (double hz : { 60.0, 440.0, 3000.0, 12000.0 })
        for (float shift : { 37.0f, 1234.5f, -20.0f })
        {
            const double expected = hz + shift + 0.25;
            const auto audio = processed ({ { "shift", shift }, { "fine", 0.25f } }, hz);
            const std::vector<float> settled (audio.left.begin() + 9600, audio.left.end());
            INFO (hz << " by " << shift);
            CHECK (std::abs (frequencyOf (settled, expected, 48000) - expected) < 0.01);

            const Spectrum spectrum (settled, 48000);
            const double wanted = spectrum.levelDb (expected);
            CHECK (wanted == Approx (-6.02).margin (0.2));
            worst = std::max ({ worst, spectrum.levelDb (std::abs (hz - shift - 0.25)) - wanted, spectrum.levelDb (hz) - wanted });
        }
    std::cout << "shifter: other sideband and carrier at " << worst << " dB\n";
    CHECK (worst < -75.0);
}

TEST_CASE ("what is shifted past the top doesn't come back", "[dsp][shifter]")
{
    const auto audio = processed ({ { "shift", 5000 } }, 21000);
    const Spectrum spectrum (audio.left, 48000, 9600);
    CHECK (spectrum.worstSpurDb (1.0e9, 100, 20000) < -80.0);
}

TEST_CASE ("opposite moves the sides apart", "[dsp][shifter]")
{
    const auto audio = processed ({ { "mode", oppositeMode }, { "shift", 100 } }, 1000);
    const Spectrum left (audio.left, 48000, 9600), right (audio.right, 48000, 9600);
    CHECK (left.levelDb (1100) == Approx (-6.02).margin (0.2));
    CHECK (left.levelDb (900) < -60.0);
    CHECK (right.levelDb (900) == Approx (-6.02).margin (0.2));
    CHECK (right.levelDb (1100) < -60.0);
}

TEST_CASE ("a ring modulator makes sums and differences without aliases", "[dsp][shifter]")
{
    for (float carrier : { 0.0f, 1.0f, 2.0f })
    {
        const auto audio = processed ({ { "mode", ringMode }, { "shift", 4000 }, { "carrier", carrier } }, 1000);
        const Spectrum spectrum (audio.left, 48000, 9600);
        INFO ("carrier " << carrier);
        CHECK (spectrum.levelDb (5000) == Approx (spectrum.levelDb (3000)).margin (0.1));
        CHECK (spectrum.levelDb (5000) == Approx (-9.03).margin (0.8));
        CHECK (spectrum.levelDb (4000) < -80.0);
        CHECK (spectrum.levelDb (1000) < -80.0);
        // Everything else has to be a multiple of 1000 Hz.
        CHECK (spectrum.worstSpurDb (1000, 100, 20000) < -80.0);
        if (carrier > 0) CHECK (spectrum.levelDb (13000) > -40.0);
    }
}

TEST_CASE ("feedback shifts again on every round", "[dsp][shifter]")
{
    auto d = shifterWith ({ { "shift", 100 }, { "feedback", 50 }, { "delay", 250 } });
    Stereo audio (48000);
    const auto burst = sine (1000, 0.5f, 48000, 4800);
    std::copy (burst.left.begin(), burst.left.end(), audio.left.begin());
    run (*d, audio, 512);

    for (int round = 0; round < 3; ++round)
    {
        const auto start = audio.left.begin() + round * 12000 + d->latencySamples();
        const std::vector<float> echo (start, start + 4800);
        INFO ("round " << round);
        CHECK (levelAt (echo, 1100 + 100 * round, 48000) == Approx (-6.02 - 6.02 * round).margin (0.5));
    }
}

TEST_CASE ("full feedback of the shifter stays bounded and dies away", "[dsp][shifter]")
{
    for (float shift : { 0.0f, 3.0f, -400.0f })
    {
        auto d = shifterWith ({ { "shift", shift }, { "feedback", 95 }, { "delay", 1 } });
        auto audio = noise (0.8f, 48000 * 10);
        run (*d, audio, 512);
        Stereo silence (48000 * 4);
        run (*d, silence, 512);
        const auto peak = [] (const std::vector<float>& x, long from) { return std::abs (*std::max_element (x.begin() + from, x.end(), [] (float a, float b) { return std::abs (a) < std::abs (b); })); };
        CHECK (peak (audio.left, 0) < 5.0f);
        CHECK (peak (silence.left, 48000 * 3) < 1.0e-3f);
    }
}

TEST_CASE ("feedback dies away by the time the shifter reports, whatever the drive and mode", "[dsp][shifter]")
{
    struct Case { float mode, shift, carrier, drive, feedback, delay; };
    for (auto& c : { Case { shiftMode, 80, 0, 100, 40, 30 }, Case { shiftMode, 80, 0, 50, 60, 30 }, Case { shiftMode, 80, 0, 50, 90, 30 }, Case { shiftMode, 0, 0, 7, 90, 30 },
                     Case { ringMode, 1000, 0, 0, 90, 30 }, Case { ringMode, 1000, 1, 100, 90, 30 }, Case { ringMode, 100, 2, 0, 80, 5 } })
    {
        auto d = shifterWith ({ { "mode", c.mode }, { "shift", c.shift }, { "carrier", c.carrier }, { "drive", c.drive }, { "feedback", c.feedback }, { "delay", c.delay } });
        auto audio = noise (0.1f, 48000);
        run (*d, audio, 512);
        const double before = rms (audio.left);
        const auto tail = (std::size_t) (d->tailSeconds() * 48000);
        Stereo silence (tail + 4800);
        run (*d, silence, 512);
        const std::vector<float> after (silence.left.end() - 4800, silence.left.end());
        INFO ("mode " << c.mode << " carrier " << c.carrier << " drive " << c.drive << " feedback " << c.feedback << ": " << 20 * std::log10 (rms (after) / before) << " dB after " << d->tailSeconds() << " s");
        CHECK (rms (after) < 0.002 * before);
        CHECK (tail < 60 * 48000);
    }
}

TEST_CASE ("the ring modulator plays the notes it gets", "[dsp][shifter]")
{
    auto d = shifterWith ({ { "mode", ringMode }, { "shift", 0 }, { "followNotes", 1 } });
    const NoteEvent note { NoteEvent::Type::on, 0, 1, 69.0f };
    auto audio = sine (2000, 0.5f, 48000, 65536 + 9600);
    run (*d, audio, 512, std::span (&note, 1));
    const Spectrum spectrum (audio.left, 48000, 9600);
    CHECK (spectrum.levelDb (2440) > -10.0);
    CHECK (spectrum.levelDb (1560) > -10.0);
}

TEST_CASE ("what the shifter costs", "[dsp][shifter][cost]")
{
    auto usual = prepared (ShifterDevice::create);
    auto most = shifterWith ({ { "mode", ringMode }, { "carrier", 2 }, { "drive", 50 }, { "feedback", 60 }, { "highCut", 8000 }, { "lfoDepth", 50 } });
    std::cout << "shifter: " << cpuPercent (*usual) << " % of a core, at most " << cpuPercent (*most) << " %\n";
}
