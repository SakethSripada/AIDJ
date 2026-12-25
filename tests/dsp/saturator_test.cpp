#include "DeviceTests.h"
#include "PinnedDevice.h"
#include "Spectrum.h"
#include "dsp/devices/saturator/SaturatorDevice.h"
#include "dsp/nonlinear/Curves.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
const Factory create = SaturatorDevice::create;
using Values = std::initializer_list<std::pair<std::string_view, float>>;
using P = SaturatorParameters;
constexpr std::size_t size = 32768;

std::unique_ptr<Processor> with (Values values, Setup setup = {})
{
    auto device = create();
    for (auto& [id, value] : values)
        set (*device, id, value);
    device->prepare (setup);
    return device;
}

std::vector<double> sineSpectrum (Processor& device, double hz, float amplitude, double rate = 48000)
{
    device.reset();
    auto audio = sine ((double) exactBin (hz, rate, size) * rate / size, amplitude, rate, size * 4);
    run (device, audio, 512);
    return spectrumDb (audio.left.data() + 3 * size, size);
}

/** Harmonics of a driven sine through a curve, straight from its formula. */
std::vector<double> fourierSeriesDb (const std::function<double (double)>& f, double amplitude)
{
    constexpr int points = 4096;
    std::vector<double> result (8);

    for (std::size_t h = 1; h < result.size(); ++h)
    {
        std::complex<double> sum = 0;
        for (int i = 0; i < points; ++i)
            sum += f (amplitude * std::sin (twoPi * i / points)) * std::polar (1.0, -twoPi * i * (double) h / points);
        result[h] = 20.0 * std::log10 (2.0 * std::abs (sum) / points + 1.0e-12);
    }

    return result;
}
}

TEST_CASE ("saturator: common checks", "[saturator]")
{
    checkCommon (create);
    checkNoClicks (create);
}

TEST_CASE ("saturator: every curve survives the common checks", "[saturator]")
{
    const auto curve = (float) GENERATE (range (1, 8));
    const float linearPhase = curve == (float) P::clip ? 1.0f : 0.0f;
    INFO (saturatorCurveNames[(std::size_t) curve]);
    const auto device = pinned (create, { { "curve", curve }, { "linearPhase", linearPhase } });
    checkCommon (device);
    checkNoClicks (device);
}

TEST_CASE ("saturator: latency is reported exactly at every quality", "[saturator]")
{
    for (float quality : { 0.0f, 1.0f, 2.0f, 3.0f })
        for (float linearPhase : { 0.0f, 1.0f })
            for (float curve : { (float) P::tanh, (float) P::clip })
            {
                auto device = with ({ { "quality", quality }, { "linearPhase", linearPhase }, { "curve", curve }, { "drive", 0 }, { "autoGain", 0 } });
                INFO ("quality " << quality << " linear " << linearPhase << " curve " << curve << " latency " << device->latencySamples());

                // The low-latency filter delays high frequencies more, so an impulse smears. Its
                // latency is defined for the bulk of the sound, measured here with a low tone.
                if (linearPhase > 0.0f || quality == 0.0f)
                    checkLatency (*device);

                device->reset();
                const auto input = sine (100, 0.01f, 48000, 24000);
                auto output = input;
                run (*device, output, 512);
                double error = 0;
                for (std::size_t i = 12000; i < 24000; ++i)
                    error = std::max (error, (double) std::abs (output.left[i] - input.left[i - (std::size_t) device->latencySamples()]));
                CHECK (error < 1.0e-5);
            }
}

TEST_CASE ("saturator: harmonics match each curve's formula", "[saturator]")
{
    struct Case { float curve; float bias; std::function<double (double)> formula; };
    const double b = 0.6 * 0.5, tubeBias = 0.3 + 0.3 * 0.5;
    const auto diode = [] (double x, double k) { return x < 0 ? -(1.0 - std::exp (k * x)) / k : 1.0 - std::exp (-x); };
    const auto clip = [] (double x)
    {
        const double a = std::abs (x);
        return std::copysign (a <= 0.7 ? a : 0.7 + 0.3 * std::tanh ((a - 0.7) / 0.3), x);
    };
    const auto cubic = [] (double x) { const double c = std::clamp (x, -1.5, 1.5); return c - 4.0 / 27.0 * c * c * c; };

    const std::vector<Case> cases
    {
        { P::tanh, 0, [] (double x) { return std::tanh (x); } },
        { P::tanh, 50, [=] (double x) { return std::tanh (x + b); } },
        { P::soft, 0, cubic },
        { P::soft, 50, [=] (double x) { return cubic (x + b); } },
        { P::arctan, 0, [] (double x) { return 2.0 / pi * std::atan (pi / 2.0 * x); } },
        { P::tube, 50, [=] (double x) { return std::tanh (x + tubeBias); } },
        { P::diode, 0, [=] (double x) { return diode (x, 1); } },
        { P::diode, 50, [=] (double x) { return diode (x, 2.5); } },
        { P::clip, 0, clip },
        { P::fold, 0, [] (double x) { return std::sin (x); } }
    };

    for (auto& c : cases)
        for (float drive : { 6.0f, 18.0f })
        {
            auto device = with ({ { "curve", c.curve }, { "bias", c.bias }, { "drive", drive }, { "softness", 30 }, { "autoGain", 0 } });
            const auto spectrum = sineSpectrum (*device, 500, 0.5f);
            const auto expected = fourierSeriesDb (c.formula, 0.5 * dbToGain (drive));
            const auto bin = exactBin (500, 48000, size);

            for (std::size_t h = 1; h < expected.size(); ++h)
            {
                INFO ("curve " << saturatorCurveNames[(std::size_t) c.curve] << " bias " << c.bias << " drive " << drive << " harmonic " << h);

                if (expected[h] > -80.0)
                    CHECK (spectrum[h * bin] == Approx (expected[h]).margin (0.2));
                else
                    CHECK (spectrum[h * bin] < -78.0);
            }

            CHECK (spectrum[0] < -80.0);
        }
}

TEST_CASE ("saturator: aliases stay below -90 dB at default quality", "[saturator]")
{
    for (std::size_t curve = 0; curve < std::size (saturatorCurveNames); ++curve)
        for (float softness : { 0.0f, 30.0f, 59.0f, 60.0f, 100.0f })
        {
            if (curve != P::clip && softness > 0.0f)
                continue;

            auto device = with ({ { "curve", (float) curve }, { "softness", softness }, { "drive", 12 } });
            const double alias = worstAliasDb (sineSpectrum (*device, 5000, 1.0f), exactBin (5000, 48000, size), 48000);
            INFO (saturatorCurveNames[curve] << " softness " << softness << ": " << alias);
            CHECK (alias < -90.0);
        }
}

TEST_CASE ("saturator: quiet sound through tanh stays clean", "[saturator]")
{
    auto device = with ({ { "drive", 0 } });
    CHECK (distortionDb (sineSpectrum (*device, 1000, 0.01f), exactBin (1000, 48000, size)) < -80.0);
}

TEST_CASE ("saturator: a clip changes nothing below its knee", "[saturator]")
{
    auto device = with ({ { "curve", P::clip }, { "drive", 0 }, { "softness", 30 }, { "autoGain", 0 }, { "linearPhase", 1 } });
    Stereo input (48000);

    for (double hz : { 40.0, 900.0, 7000.0, 15000.0, 19500.0 })
    {
        const auto tone = sine (hz, 0.1f, 48000, input.size());
        for (std::size_t i = 0; i < input.size(); ++i)
        {
            input.left[i] += tone.left[i];
            input.right[i] -= tone.right[i];
        }
    }

    auto output = input;
    run (*device, output, 512);
    Stereo delayed (input.size());
    const auto latency = device->latencySamples();
    std::copy (input.left.begin(), input.left.end() - latency, delayed.left.begin() + latency);
    std::copy (input.right.begin(), input.right.end() - latency, delayed.right.begin() + latency);
    CHECK (differenceDb (output, delayed, 1000) < -100.0);

    set (*device, "bypass", 1);
    device->reset();
    output = input;
    run (*device, output, 512);
    CHECK (output.left == delayed.left);
}

TEST_CASE ("saturator: wet and dry stay in phase", "[saturator]")
{
    // With the curve in its linear range, any mix must give the same result as either end.
    for (float linearPhase : { 0.0f, 1.0f })
        for (float quality : { 1.0f, 2.0f, 3.0f })
            for (float low : { 20.0f, 150.0f })
            {
                const auto response = [&] (float mix, double hz)
                {
                    auto device = with ({ { "curve", P::clip }, { "drive", 0 }, { "autoGain", 0 }, { "linearPhase", linearPhase },
                                          { "quality", quality }, { "mix", mix }, { "lowLimit", low }, { "highLimit", low > 20 ? 6000.0f : 20000.0f } });
                    return responseDb (*device, hz, 48000);
                };

                for (double hz : { 60.0, 150.0, 1000.0, 6000.0, 12000.0, 19000.0 })
                    for (float mix : { 0.0f, 50.0f, 100.0f })
                    {
                        // At 2x the antialiasing filter can't correct the top octave fully.
                        INFO ("linear " << linearPhase << " quality " << quality << " low " << low << " mix " << mix << " at " << hz);
                        CHECK (response (mix, hz) == Approx (0.0).margin (quality == 1.0f ? 0.25 : 0.01));
                    }
            }
}

TEST_CASE ("saturator: the low limit keeps a sub clean", "[saturator]")
{
    const auto distortion = [] (float low)
    {
        auto device = with ({ { "curve", P::clip }, { "drive", 12 }, { "lowLimit", low } });
        return distortionDb (sineSpectrum (*device, 45, 0.7f), exactBin (45, 48000, size));
    };

    CHECK (distortion (20) > -20.0);
    CHECK (distortion (250) < -80.0);
}

TEST_CASE ("saturator: strict ceiling is never passed", "[saturator]")
{
    for (float curve : { (float) P::clip, (float) P::tube, (float) P::fold })
    {
        auto device = with ({ { "curve", curve }, { "drive", 24 }, { "softness", 0 }, { "ceiling", -3 }, { "strictCeiling", 1 }, { "autoGain", 0 } });
        auto audio = noise (1.0f, 48000);
        run (*device, audio, 512);
        float peak = 0;
        for (std::size_t i = 0; i < audio.size(); ++i)
            peak = std::max ({ peak, std::abs (audio.left[i]), std::abs (audio.right[i]) });
        CHECK (peak <= dbToGain (-3));
        CHECK (peak > dbToGain (-3.1f));
    }
}

TEST_CASE ("saturator: auto gain holds the level steady", "[saturator]")
{
    for (float curve : { (float) P::tanh, (float) P::tube, (float) P::diode, (float) P::clip })
        for (float drive : { 0.0f, 12.0f, 36.0f })
        {
            auto device = with ({ { "curve", curve }, { "drive", drive } });
            auto audio = sine (1000, 0.25f, 48000, 48000);
            run (*device, audio, 512);
            double power = 0;
            for (std::size_t i = 24000; i < 48000; ++i)
                power += (double) audio.left[i] * audio.left[i];
            INFO ("curve " << curve << " drive " << drive);
            const double difference = 10.0 * std::log10 (power / 24000.0) + 15.05;
            CHECK (difference < 0.3);

            // It never boosts, so what a curve takes off without any drive stays off.
            CHECK (difference > (drive == 0.0f ? -1.0 : -0.3));
        }
}

TEST_CASE ("saturator: tone changes the distortion and not the balance", "[saturator]")
{
    for (float tone : { -100.0f, 100.0f })
        for (double hz : { 60.0, 1000.0, 9000.0 })
        {
            auto device = with ({ { "curve", P::clip }, { "drive", 0 }, { "autoGain", 0 }, { "tone", tone } });
            CHECK (sineSpectrum (*device, hz, 0.1f)[exactBin (hz, 48000, size)] == Approx (-20.0).margin (0.01));
        }

    const auto distortion = [] (float tone)
    {
        auto device = with ({ { "tone", tone } });
        return distortionDb (sineSpectrum (*device, 5000, 0.2f), exactBin (5000, 48000, size));
    };

    CHECK (distortion (100) > distortion (0) + 10.0);
    CHECK (distortion (-100) < distortion (0) - 10.0);
}

TEST_CASE ("saturator: tape rolls off loud highs and lifts the lows", "[saturator]")
{
    auto device = with ({ { "curve", P::tape }, { "drive", 0 }, { "autoGain", 0 } });
    const auto gain = [&] (double hz, float amplitude)
    {
        return sineSpectrum (*device, hz, amplitude)[exactBin (hz, 48000, size)] - gainToDb (amplitude);
    };

    CHECK (gain (80, 0.01f) == Approx (1.5).margin (0.1));
    CHECK (gain (12000, 0.001f) == Approx (0.0).margin (0.1));
    CHECK (gain (12000, 0.5f) < gain (1000, 0.5f) - 3.0);
}

TEST_CASE ("saturator: numeric limits hold at every sample rate", "[saturator]")
{
    const double rate = GENERATE (44100.0, 88200.0, 96000.0, 192000.0);

    for (float curve : { (float) P::tanh, (float) P::clip })
    {
        auto device = with ({ { "curve", curve }, { "drive", 12 } }, { rate, 512 });
        INFO ("rate " << rate << " curve " << curve);
        CHECK (worstAliasDb (sineSpectrum (*device, 5000, 1.0f, rate), exactBin (5000, rate, size), rate) < -90.0);
    }
}

TEST_CASE ("saturator: switching curves doesn't depend on the block size", "[saturator]")
{
    const float linearPhase = GENERATE (0.0f, 1.0f);
    const auto render = [linearPhase] (int blockSize)
    {
        auto device = with ({ { "linearPhase", linearPhase } });
        Stereo result (0);

        for (std::size_t curve = 0; curve < std::size (saturatorCurveNames); ++curve)
        {
            set (*device, "curve", (float) curve);
            set (*device, "lowLimit", curve % 2 == 0 ? 20.0f : 200.0f);
            auto audio = noise (0.4f, curve % 3 == 0 ? 1000 : 4800, (unsigned) curve);
            run (*device, audio, blockSize);
            result.left.insert (result.left.end(), audio.left.begin(), audio.left.end());
            result.right.insert (result.right.end(), audio.right.begin(), audio.right.end());
        }

        return result;
    };

    const auto reference = render (480);
    for (int blockSize : { 1, 37, 512 })
        CHECK (differenceDb (reference, render (blockSize)) < -100.0);
}
