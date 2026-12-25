#include "EffectMeasurements.h"
#include "eq_helpers.h"
#include "dsp/core/Math.h"
#include "dsp/devices/eq/EqDevice.h"
#include "dsp/filter/Svf.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <string>

using namespace spritz::dsp;
using namespace spritz::dsp::eq;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
std::vector<double> curveDb (std::span<const BandSettings> bands, std::span<const double> hz, double rate)
{
    const std::vector<float> frequencies (hz.begin(), hz.end());
    std::vector<float> db (hz.size());
    responseDb (bands, rate, ChannelMode::stereo, frequencies, db);
    return { db.begin(), db.end() };
}

/** Plays a sine through the left and right channels at separate levels and returns the output. */
Stereo stereoSine (double hz, float left, float right, std::size_t length)
{
    auto audio = sine (hz, 1.0f, 48000, length);

    for (std::size_t i = 0; i < length; ++i)
    {
        audio.left[i] *= left;
        audio.right[i] *= right;
    }

    return audio;
}
}

TEST_CASE ("the EQ meets the device contract", "[dsp][eq]")
{
    checkCommon (EqDevice::create);
    auto device = prepared (EqDevice::create);
    checkLatency (*device);
    CHECK (device->latencySamples() == 0);
    CHECK (device->parameters()[indexOf (23, PerBand::source)].id == "b24.detector");
}

TEST_CASE ("the EQ changes every kind of band without clicks", "[dsp][eq]")
{
    // Only the globals and one band: the others run the same code.
    std::vector<std::string_view> others;

    for (int b = 1; b < numBands; ++b)
        for (int p = 0; p < numPerBand; ++p)
            others.push_back (parameterTable()[indexOf (b, (PerBand) p)].id);

    // A corner jumping between 10 Hz and 30 kHz passes the test tone at its resonance, which
    // is a real change of level and not a click, so these cover shapes at rest elsewhere.
    checkNoClicks (withDefaults (EqDevice::create, { { "b1.on", 1 }, { "b1.freq", 300 }, { "b1.gain", 9 } }), others);
    checkNoClicks (withDefaults (EqDevice::create, { { "b1.on", 1 }, { "b1.type", 3 }, { "b1.freq", 80 }, { "b1.slope", 7 } }), others);
    checkNoClicks (withDefaults (EqDevice::create, { { "b1.on", 1 }, { "b1.gain", -12 }, { "b1.channel", 3 }, { "b1.dynamicRange", 12 } }), others);
}

TEST_CASE ("an EQ with nothing to do returns its input bit for bit", "[dsp][eq]")
{
    const auto input = noise (0.5f, 20000);

    SECTION ("no bands on")
    {
        auto device = prepared (EqDevice::create);
        auto audio = input;
        run (*device, audio, 100);
        CHECK (audio.left == input.left);
        CHECK (audio.right == input.right);
    }

    SECTION ("bands on at 0 dB")
    {
        auto device = prepared (EqDevice::create);
        setBand (*device, 0, band (BandType::bell, 1000));
        setBand (*device, 1, band (BandType::highShelf, 5000));
        device->reset();
        auto audio = input;
        run (*device, audio, 100);
        CHECK (differenceDb (audio, input) < -140);
    }

    SECTION ("bypassed")
    {
        auto device = prepared (EqDevice::create);
        setBand (*device, 0, band (BandType::bell, 1000, 20));
        set (*device, "bypass", 1);
        device->reset();
        auto audio = input;
        run (*device, audio, 100);
        CHECK (audio.left == input.left);
    }
}

TEST_CASE ("the EQ sounds like the curve it draws", "[dsp][eq]")
{
    const auto frequencies = logSpaced (20, 20000, 90);

    const std::vector<BandSettings> cases
    {
        band (BandType::bell, 40, 24, 4), band (BandType::bell, 1000, -24, 0.3), band (BandType::bell, 10000, 12, 1),
        band (BandType::bell, 16000, 24, 8), band (BandType::bell, 19500, -18, 2), band (BandType::lowShelf, 100, 12),
        band (BandType::lowShelf, 8000, -24, 1.5), band (BandType::highShelf, 5000, 24, 1), band (BandType::highShelf, 14000, -15, 0.5),
        band (BandType::tilt, 1000, 12, 0.4), band (BandType::bandPass, 12000, 0, 2), band (BandType::allPass, 3000, 0, 2),
        cut (BandType::lowCut, 30, 12), cut (BandType::lowCut, 12000, 12), cut (BandType::highCut, 1000, 12),
        cut (BandType::highCut, 15000, 12), cut (BandType::highCut, 8000, 6), cut (BandType::lowCut, 200, 6)
    };

    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto& settings : cases)
        {
            auto device = prepared (EqDevice::create, { rate, 512 });
            setBand (*device, 0, settings);
            const auto measured = transferFunction (*device, frequencies, rate);
            const auto drawn = curveDb ({ &settings, 1 }, frequencies, rate);
            double worst = 0;

            for (std::size_t i = 0; i < frequencies.size(); ++i)
                if (drawn[i] > -60)
                    worst = std::max (worst, std::abs (decibels (measured[i]) - drawn[i]));

            INFO ("type " << (int) settings.type << " at " << settings.hz << " Hz, rate " << rate);
            CHECK (worst < 0.1);
        }
}

TEST_CASE ("steep cuts hold their slope", "[dsp][eq]")
{
    const auto frequencies = logSpaced (20, 20000, 200);

    for (double rate : { 44100.0, 48000.0 })
        for (auto type : { BandType::lowCut, BandType::highCut })
            for (int slope : { 18, 24, 36, 48, 72, 96 })
                for (double hz : { 60.0, 1000.0, 5000.0, 12000.0, 16000.0, 19000.0 })
                {
                    const auto settings = cut (type, hz, slope);
                    auto device = prepared (EqDevice::create, { rate, 512 });
                    setBand (*device, 0, settings);
                    const auto measured = transferFunction (*device, frequencies, rate, 0.5);
                    const auto drawn = curveDb ({ &settings, 1 }, frequencies, rate);
                    double near = 0, far = 0;

                    for (std::size_t i = 0; i < frequencies.size(); ++i)
                    {
                        const double error = std::abs (decibels (measured[i]) - drawn[i]);

                        if (drawn[i] > -6)
                            near = std::max (near, error);
                        else if (drawn[i] > -60)
                            far = std::max (far, error);
                    }

                    INFO (slope << " dB/oct, type " << (int) type << " at " << hz << " Hz, rate " << rate);
                    CHECK (near < 0.1);
                    CHECK (far < 0.5);
                }
}

TEST_CASE ("a band reaches only its channel", "[dsp][eq]")
{
    constexpr std::size_t length = 24000;
    const auto gains = [] (ChannelMode channel, float left, float right)
    {
        auto device = prepared (EqDevice::create);
        auto s = band (BandType::bell, 1000, 12);
        s.channel = channel;
        setBand (*device, 0, s);
        device->reset();
        auto audio = stereoSine (1000, left, right, length);
        run (*device, audio, 512);
        const std::vector<float> l (audio.left.begin() + 12000, audio.left.end()), r (audio.right.begin() + 12000, audio.right.end());
        return std::pair (levelAt (l, 1000, 48000), levelAt (r, 1000, 48000));
    };

    CHECK (gains (ChannelMode::left, 1, 1).first == Approx (12).margin (0.02));
    CHECK (gains (ChannelMode::left, 1, 1).second == Approx (0).margin (0.001));
    CHECK (gains (ChannelMode::right, 1, 1).second == Approx (12).margin (0.02));
    CHECK (gains (ChannelMode::mid, 1, 1).first == Approx (12).margin (0.02));
    CHECK (gains (ChannelMode::mid, 1, -1).first == Approx (0).margin (0.001));
    CHECK (gains (ChannelMode::side, 1, 1).first == Approx (0).margin (0.001));
    CHECK (gains (ChannelMode::side, 1, -1).second == Approx (12).margin (0.02));
}

TEST_CASE ("equal and opposite bands cancel", "[dsp][eq]")
{
    auto device = prepared (EqDevice::create);
    setBand (*device, 0, band (BandType::bell, 3000, 12, 2));
    setBand (*device, 1, band (BandType::bell, 3000, -12, 2));
    setBand (*device, 2, band (BandType::highShelf, 9000, 18, 1));
    setBand (*device, 3, band (BandType::highShelf, 9000, -18, 1));
    device->reset();
    const auto input = noise (0.5f, 48000);
    auto audio = input;
    run (*device, audio, 512);
    CHECK (differenceDb (audio, input) < -120);
}

TEST_CASE ("the EQ adds no distortion or noise of its own", "[dsp][eq]")
{
    auto device = prepared (EqDevice::create);
    setBand (*device, 0, band (BandType::bell, 1000, 6));
    setBand (*device, 1, band (BandType::highShelf, 8000, 6));
    device->reset();
    auto audio = sine (1000, 0.5f, 48000, 96000);
    run (*device, audio, 512);
    CHECK (distortionAndNoiseDb ({ audio.left.begin() + 48000, audio.left.end() }, 1000, 48000) < -120);

    // The hardest case for rounding: a narrow band at the bottom.
    setBand (*device, 0, band (BandType::bell, 20, 12, 40));
    setBand (*device, 1, {});
    device->reset();
    audio = sine (1000, 0.5f, 48000, 48000 * 8);
    run (*device, audio, 512);
    const std::vector<float> settled (audio.left.end() - 48000, audio.left.end());
    CHECK (distortionAndNoiseDb (settled, 1000, 48000) + levelAt (settled, 1000, 48000) < -110);
}

TEST_CASE ("automated bands match their curve at every moment", "[dsp][eq]")
{
    // Sweeping very slowly, so the level at any time is that of a steady band there.
    auto device = prepared (EqDevice::create);
    setBand (*device, 0, band (BandType::bell, 10000, -12, 1));
    device->reset();
    double worst = 0;

    for (int block = 0; block < 400; ++block)
    {
        const double gainDb = -12.0 + 24.0 * block / 399;
        device->setParameter (indexOf (0, PerBand::gain), (float) gainDb);
        Stereo audio (1920);

        for (std::size_t i = 0; i < audio.size(); ++i)
            audio.left[i] = audio.right[i] = 0.25f * (float) std::sin (twoPi * 14000 * (double) i / 48000);

        run (*device, audio, 64);
        const std::vector<float> settled (audio.left.end() - 480, audio.left.end());
        const auto now = band (BandType::bell, 10000, gainDb, 1);
        const double at[] { 14000 };
        worst = std::max (worst, std::abs (levelAt (settled, 14000, 48000) + 12.0412 - curveDb ({ &now, 1 }, at, 48000)[0]));
    }

    CHECK (worst < 0.1);
}

TEST_CASE ("fast moves stay free of zipper noise", "[dsp][eq]")
{
    // A 1 kHz tone while a value jumps end to end. What lands above 8 kHz is an artifact,
    // measured against the louder of input and output because some of these boost by 30 dB.
    const auto artifactsDb = [] (std::vector<Preset> start, std::string_view id, float target)
    {
        auto device = prepared (withDefaults (EqDevice::create, std::move (start)));
        auto audio = sine (1000, 0.5f, 48000, 48000);
        Stereo first (24000), second (24000);
        std::copy_n (audio.left.begin(), 24000, first.left.begin());
        std::copy_n (audio.left.begin() + 24000, 24000, second.left.begin());
        run (*device, first, 480);
        set (*device, id, target);
        run (*device, second, 480);

        std::array<Svf, 4> filters;
        const auto highPass = Svf::Coefficients::highPass (8000, 0.7071, 48000);
        double peak = 0, loudest = 0.5;
        first.left.insert (first.left.end(), second.left.begin(), second.left.end());

        for (std::size_t i = 0; i < first.left.size(); ++i)
        {
            double y = first.left[i];
            loudest = std::max (loudest, std::abs (y));

            for (auto& f : filters)
                y = f.process (y, highPass);

            if (i > 12000)
                peak = std::max (peak, std::abs (y));
        }

        return 20 * std::log10 (std::max (1.0e-9, peak / loudest));
    };

    const std::vector<Preset> bell { { "b1.on", 1 }, { "b1.freq", 1000 }, { "b1.gain", -30 }, { "b1.q", 1 } };
    CHECK (artifactsDb (bell, "b1.gain", 30) < -80);
    CHECK (artifactsDb (bell, "b1.q", 40) < -80);
    CHECK (artifactsDb (bell, "gainScale", 0) < -80);
    CHECK (artifactsDb ({ { "b1.on", 1 }, { "b1.freq", 10 }, { "b1.gain", 12 } }, "b1.freq", 30000) < -80);
    CHECK (artifactsDb (bell, "output", 24) < -80);
}

TEST_CASE ("dynamic bands move by the set range and timing", "[dsp][eq]")
{
    auto s = band (BandType::bell, 1000, 0, 1);
    s.dynamicRangeDb = -9;
    s.autoThreshold = false;
    s.thresholdDb = -30;
    auto device = prepared (EqDevice::create);
    const auto levelAfter = [&] (float amplitude)
    {
        device->reset();
        auto audio = sine (1000, amplitude, 48000, 48000);
        run (*device, audio, 512);
        return levelAt ({ audio.left.end() - 9600, audio.left.end() }, 1000, 48000) - 20 * std::log10 (amplitude);
    };

    setBand (*device, 0, s);
    CHECK (levelAfter (dbToGain (-40)) == Approx (0).margin (0.02));
    CHECK (levelAfter (dbToGain (-24)) == Approx (-6).margin (0.1));        // 6 dB over the threshold
    CHECK (levelAfter (dbToGain (-6)) == Approx (-9).margin (0.05));        // all of the range
    CHECK (device->meterValue (0) == Approx (-9).margin (0.05));

    s.dynamicRangeDb = 6;
    setBand (*device, 0, s);
    CHECK (levelAfter (dbToGain (-6)) == Approx (6).margin (0.05));

    // The meter follows the gain, so it shows the attack: 63% of the way after 50 ms.
    s.dynamicRangeDb = -10;
    s.attackMs = 50;
    setBand (*device, 0, s);
    device->reset();
    auto audio = sine (1000, 0.5f, 48000, 48000);
    std::size_t reached = 0;

    for (std::size_t start = 0; start + 16 <= audio.size() && reached == 0; start += 16)
    {
        Block block { audio.left.data() + start, audio.right.data() + start, 16 };
        device->process (block);

        if (device->meterValue (0) < -6.32f)
            reached = start;
    }

    CHECK ((double) reached / 48.0 == Approx (50).epsilon (0.05));
}

TEST_CASE ("holding the detector keeps dynamic bass clean", "[dsp][eq]")
{
    auto s = band (BandType::bell, 60, 0, 1);
    s.dynamicRangeDb = -20;
    s.autoThreshold = false;
    s.thresholdDb = -20;
    s.attackMs = 1;
    s.releaseMs = 60;
    auto device = prepared (EqDevice::create);
    setBand (*device, 0, s);
    device->reset();
    auto audio = sine (60, 0.25f, 48000, 96000);
    run (*device, audio, 512);
    CHECK (distortionAndNoiseDb ({ audio.left.end() - 48000, audio.left.end() }, 60, 48000) < -90);
}

TEST_CASE ("dynamic bands can follow the sidechain or the average level", "[dsp][eq]")
{
    auto s = band (BandType::bell, 1000, 0, 1);
    s.dynamicRangeDb = -12;
    s.autoThreshold = false;
    s.thresholdDb = -30;
    s.source = DetectorSource::external;
    auto device = prepared (EqDevice::create);
    setBand (*device, 0, s);
    device->reset();

    auto audio = sine (1000, 0.5f, 48000, 24000);
    run (*device, audio, 512);
    CHECK (device->meterValue (0) == 0);

    const auto key = sine (1000, 0.5f, 48000, 24000);
    run (*device, audio, 512, {}, &key);
    CHECK (device->meterValue (0) == Approx (-12).margin (0.1));

    // With an automatic threshold, a steady tone barely moves the gain and a burst does.
    s.source = DetectorSource::band;
    s.autoThreshold = true;
    setBand (*device, 0, s);
    device->reset();
    audio = sine (1000, 0.05f, 48000, 48000);
    run (*device, audio, 512);
    CHECK (std::abs (device->meterValue (0)) < 1.0f);
    audio = sine (1000, 0.5f, 48000, 4800);
    run (*device, audio, 512);
    CHECK (device->meterValue (0) < -8.0f);
}

TEST_CASE ("solo plays only the band's part of the sound", "[dsp][eq]")
{
    auto device = prepared (EqDevice::create);
    auto s = band (BandType::bell, 1000, 12, 4);
    s.solo = true;
    setBand (*device, 0, s);
    CHECK (responseDb (*device, 1000, 48000) == Approx (0).margin (0.05));
    CHECK (responseDb (*device, 8000, 48000) < -25);

    s.type = BandType::lowCut;
    setBand (*device, 0, s);
    CHECK (responseDb (*device, 60, 48000) == Approx (0).margin (0.1));
    CHECK (responseDb (*device, 12000, 48000) < -40);

    // Soloing a band that is off still works, and letting go returns to the full sound.
    s.on = false;
    s.solo = false;
    setBand (*device, 0, s);
    CHECK (responseDb (*device, 8000, 48000) == Approx (0).margin (1.0e-4));
}

TEST_CASE ("the EQ's taps carry what went in and came out", "[dsp][eq]")
{
    auto device = prepared (EqDevice::create);
    auto& eq = dynamic_cast<EqDevice&> (*device);
    set (*device, "output", -6);
    device->reset();
    auto audio = noise (0.5f, 1000);
    run (*device, audio, 100);                                              // nobody is watching yet
    eq.inputTap().setActive (true);
    eq.outputTap().setActive (true);
    const auto input = noise (0.5f, 1000, 2);
    audio = input;
    run (*device, audio, 100);
    std::vector<AudioTap::Frame> before (2000), after (2000);
    REQUIRE (eq.inputTap().take (before) == 1000);
    REQUIRE (eq.outputTap().take (after) == 1000);
    CHECK (before[500].left == input.left[500]);
    CHECK (after[500].right == audio.right[500]);
}

TEST_CASE ("the EQ's cost on a typical setup", "[dsp][eq][.benchmark]")
{
    auto device = prepared (EqDevice::create);

    for (int i = 0; i < 8; ++i)
        setBand (*device, i, band (BandType::bell, 60 * std::pow (2.0, i), 6));

    device->reset();
    WARN ("eight bells: " << cpuPercent (*device) << " %");

    for (int i = 0; i < 8; ++i)
        setBand (*device, i, {});

    setBand (*device, 0, cut (BandType::highCut, 5000, 96));
    device->reset();
    WARN ("one 96 dB/oct cut: " << cpuPercent (*device) << " %");
    setBand (*device, 0, {});
    device->reset();
    WARN ("no bands: " << cpuPercent (*device) << " %");

    for (int i = 0; i < 24; ++i)
    {
        auto s = band (BandType::bell, 60 * std::pow (1.25, i), 6);
        s.dynamicRangeDb = -6;
        setBand (*device, i, s);
    }

    device->reset();
    WARN ("24 dynamic bells: " << cpuPercent (*device) << " %");

    set (*device, "phase", 1);
    device->prepare ({ 48000, 512 });
    WARN ("linear phase: " << cpuPercent (*device) << " %");
}
