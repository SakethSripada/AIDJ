#include "EffectMeasurements.h"
#include "dsp/core/FastMath.h"
#include "dsp/core/Math.h"
#include "dsp/devices/filter/FilterDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <limits>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
constexpr float stateVariable = 0, ladder = 1, comb = 2, formant = 3;
constexpr float lowPass = 0, bandPass = 1, highPass = 2, notch = 3, peak = 4, morph = 5;

std::unique_ptr<Processor> filterWith (std::vector<Preset> presets, double rate = 48000)
{
    return prepared (withDefaults (FilterDevice::create, std::move (presets)), { rate, 512 });
}

/** Gain at one frequency, for a level low enough that nothing saturates. */
double gainAt (Processor& device, double hz, double rate, float amplitude = 0.01f)
{
    device.reset();
    auto audio = sine (hz, amplitude, rate, (std::size_t) (rate * 0.6));
    run (device, audio, 512);
    return levelAt ({ audio.left.end() - (long) (rate * 0.3), audio.left.end() }, hz, rate) - 20 * std::log10 (amplitude);
}

/** The frequency of a steady tone, from the time between its first and last rising zero crossings. */
double frequencyOf (const std::vector<float>& x, double rate)
{
    double first = -1, last = 0;
    int cycles = -1;

    for (std::size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0 && x[i] >= 0)
        {
            last = (double) i - x[i] / (x[i] - x[i - 1]);
            first = first < 0 ? last : first;
            ++cycles;
        }

    return cycles > 0 ? cycles * rate / (last - first) : 0;
}

double centsBetween (double a, double b)        { return 1200 * std::log2 (a / b); }
}

TEST_CASE ("the fast approximations are accurate enough to tune with", "[dsp][filter]")
{
    double worstTan = 0, worstExp = 0, worstTanh = 0;

    for (int i = 1; i < 4990; ++i)
        worstTan = std::max (worstTan, std::abs (fastTanPi (i * 1.0e-4) / std::tan (pi * i * 1.0e-4) - 1));

    for (double x = -20; x < 20; x += 0.0137)
        worstExp = std::max (worstExp, std::abs (fastExp2 (x) / std::exp2 (x) - 1));

    for (double x = -8; x < 8; x += 0.01)
        worstTanh = std::max (worstTanh, std::abs (fastTanh (Double2 (x)).first() - std::tanh (x)));

    CHECK (worstTan < 1.0e-8);
    CHECK (worstExp < 1.0e-7);
    CHECK (worstTanh < 1.1e-4);
}

TEST_CASE ("the halfband filters pass the audio band and reject images", "[dsp][filter]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const HalfbandRoundTrip design (rate);
        INFO ("rate " << rate);

        // Upsampling alone: a tone at 19 kHz must leave next to nothing at its image.
        HalfbandUpsampler up;
        std::vector<float> doubled;

        for (int i = 0; i < 20000; ++i)
        {
            const auto pair = up.process (std::sin (twoPi * 19000 * i / rate), design);
            doubled.push_back ((float) pair[0].first());
            doubled.push_back ((float) pair[1].first());
        }

        const std::vector<float> settled (doubled.begin() + 8000, doubled.end());
        CHECK (levelAt (settled, 19000, 2 * rate) == Approx (0).margin (0.001));
        CHECK (levelAt (settled, rate - 19000, 2 * rate) < -94);
    }
}

TEST_CASE ("the halfband round trip has a usable design at any rate", "[dsp][filter]")
{
    for (double rate : { 8000.0, 22050.0, 32000.0, 40000.0, 44100.0, 384000.0 })
    {
        const HalfbandRoundTrip design (rate);
        INFO ("rate " << rate);
        CHECK (design.latency >= 3);
        CHECK (design.latency <= 6);
        CHECK (std::abs (design.alignment) < 1.0);
    }
}

TEST_CASE ("every filter model meets the device contract", "[dsp][filter]")
{
    for (float model : { stateVariable, ladder, comb, formant })
    {
        INFO ("model " << model);
        const auto create = withDefaults (FilterDevice::create, { { "model", model } });
        checkCommon (create);

        // The comb's cutoff is a delay time: jumping it end to end sweeps the echoes' pitch.
        const std::vector<std::string_view> excluded { "cutoff" };
        checkNoClicks (create, model == comb ? std::span (excluded) : std::span<const std::string_view>());

        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
            checkLatency (*filterWith ({ { "model", model }, { "mix", 0 } }, rate));

        CHECK (create()->latencySamples() == 0);
        CHECK ((prepared (create)->latencySamples() == 0) == (model == stateVariable));

        // With modulation and drive, blocks of any size must still agree.
        checkCommon (withDefaults (FilterDevice::create, { { "model", model }, { "envAmount", 24 }, { "lfoAmount", 12 }, { "lfoShape", 5 },
                                                          { "drive", 12 }, { "resonance", 60 }, { "morph", 40 }, { "mix", 80 } }));
    }
}

TEST_CASE ("a bypassed filter is bit exact at its reported latency", "[dsp][filter]")
{
    for (float model : { stateVariable, ladder })
    {
        auto device = filterWith ({ { "model", model }, { "bypass", 1 }, { "drive", 12 } });
        const auto input = noise (0.5f, 5000);
        auto audio = input;
        run (*device, audio, 100);
        const auto latency = device->latencySamples();
        CHECK (std::equal (audio.left.begin() + latency, audio.left.end(), input.left.begin()));
    }
}

TEST_CASE ("the state variable filter has its corner where it says", "[dsp][filter]")
{
    for (double rate : { 44100.0, 96000.0 })
        for (double cutoff : { 50.0, 1000.0, 8000.0 })
            for (float slope : { 0.0f, 1.0f })
                for (float type : { lowPass, highPass })
                {
                    INFO (cutoff << " Hz at " << rate << ", slope " << slope << ", type " << type);
                    auto device = filterWith ({ { "type", type }, { "slope", slope }, { "resonance", 0 }, { "cutoff", (float) cutoff } }, rate);

                    // Within half a percent in frequency means the response brackets -3 dB there.
                    const double below[] { cutoff * 0.995, cutoff * 1.005 };
                    const auto gains = transferFunction (*device, below, rate);
                    const double a = decibels (gains[0]), b = decibels (gains[1]);
                    CHECK (std::min (a, b) < -3.0103);
                    CHECK (std::max (a, b) > -3.0103);
                }
}

TEST_CASE ("the state variable filter's types and slopes have the right shape", "[dsp][filter]")
{
    const auto gain = [] (float type, float slope, double hz, float morphed = 0)
    {
        auto device = filterWith ({ { "type", type }, { "slope", slope }, { "resonance", 0 }, { "morph", morphed } });
        const double at[] { hz };
        return decibels (transferFunction (*device, at, 48000)[0]);
    };

    CHECK (gain (lowPass, 0, 4000) - gain (lowPass, 0, 2000) == Approx (-12).margin (0.8));
    CHECK (gain (lowPass, 1, 4000) - gain (lowPass, 1, 2000) == Approx (-24).margin (1.0));
    CHECK (gain (highPass, 1, 125) - gain (highPass, 1, 250) == Approx (-24).margin (0.2));
    CHECK (gain (bandPass, 0, 1000) == Approx (0).margin (0.01));
    CHECK (gain (bandPass, 1, 1000) == Approx (0).margin (0.01));
    CHECK (gain (notch, 0, 1000) < -60);
    CHECK (gain (notch, 0, 100) == Approx (0).margin (0.1));
    CHECK (gain (peak, 0, 1000) == Approx (0).margin (0.01));               // flat without resonance
    CHECK (gain (morph, 1, 1000, 0) == Approx (gain (lowPass, 1, 1000)));
    CHECK (gain (morph, 1, 1000, 50) == Approx (0).margin (0.01));
    CHECK (gain (morph, 1, 5000, 100) == Approx (gain (highPass, 1, 5000)));
}

TEST_CASE ("the ladder's responses match an analog ladder", "[dsp][filter]")
{
    // H = the weights applied to powers of G = 1 / (1 + s), over 1 + k G^4.
    const double k = 0.5 * StereoLadder::maxFeedback;
    const auto analog = [&] (float type, float slope, double x)
    {
        const std::complex<double> g = 1.0 / std::complex<double> (1, x), h = 1.0 - g;
        const std::complex<double> shapes[4][2] { { g * g, g * g * g * g }, { 2.0 * g * h, 4.0 * g * g * h * h },
                                                  { h * h, h * h * h * h }, { g * g + h * h, (g * g + h * h) * (g * g + h * h) } };
        return decibels (shapes[(int) type][(int) slope] / (1.0 + k * g * g * g * g));
    };

    for (float type : { lowPass, bandPass, highPass, notch })
        for (float slope : { 0.0f, 1.0f })
        {
            auto device = filterWith ({ { "model", ladder }, { "type", type }, { "slope", slope }, { "resonance", 50 }, { "bass", 0 }, { "cutoff", 500 } });

            for (double hz : { 60.0, 250.0, 450.0, 1000.0, 2000.0 })
            {
                INFO ("type " << type << ", slope " << slope << " at " << hz);
                CHECK (gainAt (*device, hz, 48000, 0.001f) == Approx (analog (type, slope, hz / 500)).margin (0.05));
            }
        }
}

TEST_CASE ("the ladder oscillates in tune", "[dsp][filter]")
{
    double worst = 0;

    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (double hz : { 50.0, 110.0, 440.0, 1000.0, 3000.0, 7000.0, 10000.0 })
        {
            auto device = filterWith ({ { "model", ladder }, { "resonance", 100 }, { "cutoff", (float) hz } }, rate);
            Stereo audio ((std::size_t) (rate * 3));
            audio.left[0] = audio.right[0] = 0.5f;
            run (*device, audio, 512);
            const std::vector<float> settled (audio.left.end() - (long) rate, audio.left.end());
            const double cents = centsBetween (frequencyOf (settled, rate), hz);
            INFO (hz << " Hz at " << rate << " is " << cents << " cents off");
            CHECK (std::abs (cents) < 3);
            CHECK (levelAt (settled, hz, rate) > -24);
            CHECK (levelAt (settled, hz, rate) < 0);
            worst = std::max (worst, std::abs (cents));
        }

    INFO ("worst " << worst);
    CHECK (worst < 1);
}

TEST_CASE ("the ladder solves its feedback loop", "[dsp][filter]")
{
    for (double amplitude : { 0.25, 8.0, 60.0 })
        for (double hz : { 500.0, 5000.0, 20000.0 })
        {
            StereoLadder filter;
            double worst = 0;

            for (int i = 0; i < 48000; ++i)
            {
                const double x = amplitude * std::sin (twoPi * 1220 * i / 96000.0), k = 4.0;
                const auto taps = filter.process (x, std::tan (pi * hz / 96000.0), k);

                // The saturated input must equal saturate (x - k * output).
                const Double2 expected = StereoLadder::saturate (Double2 (x) - taps[4] * k);
                worst = std::max (worst, std::abs ((expected - taps[0]).first()));
            }

            INFO ("amplitude " << amplitude << ", cutoff " << hz);
            CHECK (worst < 1.0e-3);
        }
}

TEST_CASE ("no model blows up when its cutoff moves at audio rate", "[dsp][filter]")
{
    using namespace spritz::dsp::filter;
    constexpr double rate = 48000;
    const auto loudest = [&] (auto& model, float type, double internalRate, double modulationHz, double toneHz)
    {
        Values v;

        for (std::size_t i = 0; i < parameterTable().size(); ++i)
            v[(Parameter) i] = parameterTable()[i].defaultValue;

        v[Parameter::resonance] = 100;
        v[Parameter::type] = type;
        model.prepare (internalRate, 16);
        model.reset (v);
        double highest = 0;

        for (int i = 0; i < 48000; ++i)
        {
            if (i % 16 == 0)
                model.beginTick (v);

            const double sweep = std::sin (twoPi * modulationHz * i / internalRate);
            const double hz = std::min (0.49 * internalRate, 632.0 * std::exp2 (4.98 * sweep));
            const auto y = model.process (std::sin (twoPi * toneHz * i / internalRate), hz);
            highest = std::max (highest, std::abs (y.first()));
        }

        return 20 * std::log10 (highest);
    };

    for (double modulation : { 0.0, 3.0, 110.0, 1000.0, 7000.0 })
        for (double tone : { 55.0, 632.0, 4000.0 })
        {
            INFO ("modulation " << modulation << " Hz, tone " << tone << " Hz");

            for (float type : { lowPass, bandPass, highPass, notch, peak })
            {
                INFO ("type " << type);
                StateVariableModel svf;
                CHECK (loudest (svf, type, rate, modulation, tone) < 18);
                LadderModel ladderModel;
                CHECK (loudest (ladderModel, type, 2 * rate, modulation, tone) < 18);
            }

            CombModel combModel;
            CHECK (loudest (combModel, 0, 2 * rate, modulation, tone) < 18);
            FormantModel formantModel;
            CHECK (loudest (formantModel, 0, 2 * rate, modulation, tone) < 18);
        }
}

TEST_CASE ("the comb is tuned to its cutoff at any damping", "[dsp][filter]")
{
    for (float polarity : { 0.0f, 1.0f })
        for (float damping : { 0.0f, 25.0f })
            for (double hz : { 55.0, 440.0, 2000.0 })
            {
                auto device = filterWith ({ { "model", comb }, { "cutoff", (float) hz }, { "resonance", 95 }, { "damping", damping }, { "polarity", polarity } });

                // The peak nearest the wanted pitch, to a fifth of a cent.
                std::vector<double> near;

                for (double cents = -20; cents <= 20; cents += 0.2)
                    near.push_back (hz * std::exp2 (cents / 1200));

                const auto gains = transferFunction (*device, near, 48000, 2.0);
                const auto top = std::max_element (gains.begin(), gains.end(), [] (auto a, auto b) { return std::abs (a) < std::abs (b); });
                const double cents = centsBetween (near[(std::size_t) (top - gains.begin())], hz);
                INFO (hz << " Hz, damping " << damping << ", polarity " << polarity << ": " << cents << " cents");
                CHECK (std::abs (cents) < 3);

                // Negative feedback has a dip at the octave where positive has a peak.
                const double octave[] { hz, 2 * hz };
                const auto pair = transferFunction (*device, octave, 48000, 2.0);
                CHECK ((decibels (pair[1]) < decibels (pair[0]) - 20) == (polarity > 0 ));
            }
}

TEST_CASE ("the formant filter speaks its vowels", "[dsp][filter]")
{
    const auto gain = [] (float vowel, double hz)
    {
        auto device = filterWith ({ { "model", formant }, { "morph", vowel }, { "resonance", 50 } });
        const double at[] { hz };
        return decibels (transferFunction (*device, at, 48000)[0]);
    };

    CHECK (gain (0, 730) > gain (0, 300) + 6);             // A
    CHECK (gain (50, 270) > gain (50, 730) + 6);            // I
    CHECK (gain (50, 2290) > gain (50, 1000) + 6);
    CHECK (gain (100, 300) > gain (100, 2290) + 10);        // U
}

TEST_CASE ("a partial mix has no comb filtering", "[dsp][filter]")
{
    // A wide-open ladder is close to the dry signal, so any misalignment would cut the highs.
    auto wet = filterWith ({ { "model", ladder }, { "type", highPass }, { "slope", 0 }, { "cutoff", 10 }, { "resonance", 0 } });
    auto half = filterWith ({ { "model", ladder }, { "type", highPass }, { "slope", 0 }, { "cutoff", 10 }, { "resonance", 0 }, { "mix", 50 } });
    const auto frequencies = logSpaced (200, 20000, 30);
    const auto a = transferFunction (*wet, frequencies, 48000), b = transferFunction (*half, frequencies, 48000);

    for (std::size_t i = 0; i < frequencies.size(); ++i)
        CHECK (decibels (b[i]) == Approx (decibels (a[i])).margin (0.6));
}

TEST_CASE ("the cutoff follows the envelope, the LFO and the keys", "[dsp][filter]")
{
    SECTION ("envelope")
    {
        auto device = filterWith ({ { "envAmount", 24 }, { "envAttack", 1 }, { "envRelease", 5000 } });
        auto audio = sine (1000, 1.0f, 48000, 24000);
        run (*device, audio, 512);
        CHECK (device->meterValue (0) == Approx (4000).epsilon (0.05));

        auto keyed = filterWith ({ { "envAmount", 24 }, { "envAttack", 1 }, { "envSource", 1 } });
        audio = sine (1000, 1.0f, 48000, 24000);
        run (*keyed, audio, 512);
        CHECK (keyed->meterValue (0) == Approx (1000));
    }

    SECTION ("synced LFO")
    {
        // A square LFO of one beat, which is 24000 samples in the test transport.
        auto device = filterWith ({ { "lfoAmount", 12 }, { "lfoShape", 4 } });
        auto audio = noise (0.1f, 11000);
        run (*device, audio, 500);
        CHECK (device->meterValue (0) == Approx (2000).epsilon (0.001));
        audio = noise (0.1f, 23000);
        run (*device, audio, 500);
        CHECK (device->meterValue (0) == Approx (500).epsilon (0.001));
    }

    SECTION ("keys")
    {
        auto device = filterWith ({ { "keyTracking", 100 } });
        auto audio = noise (0.1f, 9600);
        const NoteEvent note { NoteEvent::Type::on, 100, 1, 72 };
        run (*device, audio, 512, { &note, 1 });
        CHECK (device->meterValue (0) == Approx (2000).epsilon (0.001));
    }
}

TEST_CASE ("drive adds harmonics and little else", "[dsp][filter]")
{
    // The aliases of this tone's harmonics all land away from its multiples.
    constexpr double hz = 4987.0;
    const auto worstAlias = [&] (float model, float drive)
    {
        auto device = filterWith ({ { "model", model }, { "cutoff", 5000 }, { "drive", drive }, { "resonance", 0 } });
        auto audio = sine (hz, 0.5f, 48000, 96000);
        run (*device, audio, 512);
        const std::vector<float> settled (audio.left.end() - 48000, audio.left.end());
        const double fundamental = levelAt (settled, hz, 48000);
        CHECK (levelAt (settled, 3 * hz, 48000) - fundamental > -60);
        double worst = -200;

        for (int harmonic = 5; harmonic < 40; harmonic += 2)
        {
            double f = std::fmod (harmonic * hz, 48000);
            f = f > 24000 ? 48000 - f : f;

            if (f < 20000)
                worst = std::max (worst, levelAt (settled, f, 48000) - fundamental);
        }

        return worst;
    };

    CHECK (worstAlias (ladder, 12) < -90);
    CHECK (worstAlias (ladder, 24) < -45);
    CHECK (worstAlias (stateVariable, 12) < -50);           // not oversampled, to have no latency
}

TEST_CASE ("bringing in drive doesn't shift or color the sound", "[dsp][filter]")
{
    // A quiet tone passes the drive stage unchanged but for its gain, which the output makes
    // up by half. Its phase must stay put, or automating the drive would be heard as a dip.
    const auto frequencies = logSpaced (50, 15000, 20);
    auto off = filterWith ({ { "model", ladder }, { "cutoff", 20000 }, { "bass", 0 } });
    auto on = filterWith ({ { "model", ladder }, { "cutoff", 20000 }, { "bass", 0 }, { "drive", 1 } });
    const auto gainOf = [&] (Processor& device, double hz)
    {
        auto audio = sine (hz, 0.001f, 48000, 48000);
        device.reset();
        run (device, audio, 512);
        std::complex<double> sum;

        for (std::size_t i = 24000; i < 48000; ++i)
            sum += (double) audio.left[i] * std::polar (1.0, -twoPi * hz * (double) i / 48000);

        return sum;
    };

    for (double hz : frequencies)
    {
        const auto change = gainOf (*on, std::round (hz / 2) * 2) / gainOf (*off, std::round (hz / 2) * 2);
        INFO (hz << " Hz");
        CHECK (decibels (change) == Approx (0.5).margin (0.3));
        CHECK (std::abs (std::arg (change)) < 0.35);
    }
}

TEST_CASE ("the filter's cost", "[dsp][filter][.benchmark]")
{
    for (float model : { stateVariable, ladder, comb, formant })
    {
        WARN ("model " << model << ", still: " << cpuPercent (*filterWith ({ { "model", model } })) << " %");
        WARN ("model " << model << ", driven: " << cpuPercent (*filterWith ({ { "model", model }, { "drive", 12 } })) << " %");
        WARN ("model " << model << ", modulated: " << cpuPercent (*filterWith ({ { "model", model }, { "lfoAmount", 12 }, { "envAmount", 12 } })) << " %");
    }
}
