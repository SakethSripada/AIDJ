#include "Spectrum.h"
#include "dsp/nonlinear/Waveshaper.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
struct Case
{
    const char* name;
    Curve curve;
    float shape;
    int factor;
    double worstAlias;
};

std::vector<double> shapedSine (const Case& test, double hz, float driveDb)
{
    constexpr std::size_t size = 16384;
    constexpr int block = 256;
    const auto bin = exactBin (hz, 48000, size);
    std::vector<float> left (size * 2);

    for (std::size_t i = 0; i < left.size(); ++i)
        left[i] = dbToGain (driveDb) * (float) std::sin (twoPi * (double) (bin * i % size) / (double) size);

    auto right = left;
    const std::vector<float> bias (block, 0.0f), shape (block, test.shape);
    Waveshaper shaper;
    shaper.prepare ({ test.factor, Oversampler::Filter::lowLatency, 48000, block });
    shaper.setCurve (test.curve);

    for (std::size_t start = 0; start < left.size(); start += block)
        shaper.process (left.data() + start, right.data() + start, block, { bias.data(), shape.data(), true });

    return spectrumDb (left.data() + size, size);
}
}

TEST_CASE ("each curve's integral has the curve as its slope", "[nonlinear]")
{
    for (const auto& [curve, shape] : { std::pair { Curve::tanh, 0.0f }, { Curve::soft, 0.0f }, { Curve::arctan, 0.0f }, { Curve::diode, 1.0f },
                                        { Curve::diode, 3.0f }, { Curve::clip, 0.0f }, { Curve::clip, 0.3f }, { Curve::clip, 1.0f }, { Curve::fold, 0.0f } })
        withCurve (curve, shape, [&] (const auto& f)
        {
            for (double x = -300.0; x < 300.0; x += std::abs (x) < 4.0 ? 0.013 : 1.7)
            {
                constexpr double h = 1.0e-4;
                const double slope = (f.integral (x + h) - f.integral (x - h)) / (2.0 * h);
                INFO ("curve " << (int) curve << " shape " << shape << " at " << x);
                CHECK (slope == Approx (f.value ((float) x)).margin (1.0e-4));
            }

            CHECK (f.value (0.001f) == Approx (0.001).epsilon (0.002));
        });
}

TEST_CASE ("the waveshaper keeps aliases down", "[nonlinear]")
{
    // A 5 kHz sine driven by 12 dB, at the oversampling the saturator picks for each curve.
    for (const auto& test : { Case { "tanh", Curve::tanh, 0, 4, -110 }, { "soft", Curve::soft, 0, 4, -90 }, { "arctan", Curve::arctan, 0, 4, -95 },
                              { "fold", Curve::fold, 0, 4, -95 }, { "diode", Curve::diode, 1, 8, -100 }, { "uneven diode", Curve::diode, 4, 8, -90 },
                              { "hard clip", Curve::clip, 0, 8, -95 }, { "soft clip", Curve::clip, 0.3f, 8, -100 },
                              { "softer clip", Curve::clip, 0.6f, 4, -95 } })
    {
        const double alias = worstAliasDb (shapedSine (test, 5000, 12), exactBin (5000, 48000, 16384), 48000);
        INFO (test.name << ": " << alias);
        CHECK (alias < test.worstAlias);
    }
}

TEST_CASE ("antialiasing doesn't dull or shift the sound", "[nonlinear]")
{
    // Far below the clip's corner the waveshaper should do nothing but delay.
    for (int factor : { 4, 8 })
        for (double hz : { 100.0, 5000.0, 19000.0 })
        {
            const auto spectrum = shapedSine ({ "", Curve::clip, 0.3f, factor, 0 }, hz, -20);
            CHECK (spectrum[exactBin (hz, 48000, 16384)] == Approx (-20.0).margin (0.002));
        }
}
