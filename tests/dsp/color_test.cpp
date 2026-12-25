#include "DeviceTests.h"
#include "Spectrum.h"
#include "dsp/core/Denormals.h"
#include "dsp/nonlinear/Color.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <functional>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;
using Type = Color::Type;

namespace
{
constexpr double rate = 48000;

Color made (Type type, float driveDb)
{
    Color color;
    color.prepare ({ rate, 4 });
    color.setType (type);
    color.setDriveDb (driveDb);
    color.reset();
    return color;
}

void process (Color& color, Stereo& audio, std::size_t blockSize = 256)
{
    for (std::size_t start = 0; start < audio.size(); start += blockSize)
        color.process (audio.left.data() + start, audio.right.data() + start, (int) std::min (blockSize, audio.size() - start));
}

struct Harmonics
{
    double fundamental, second, third;                  // dBFS, then relative to the fundamental
};

Harmonics harmonics (Type type, float driveDb, double hz, float peakDb)
{
    auto color = made (type, driveDb);
    auto audio = sine (hz, dbToGain (peakDb), rate, 3 * 48000);
    process (color, audio);
    const Spectrum spectrum (audio.left, rate, 48000);
    const double level = spectrum.levelDb (hz);
    return { level, spectrum.levelDb (2 * hz) - level, spectrum.levelDb (3 * hz) - level };
}

/** The same for a formula, by adding up its Fourier integrals. */
Harmonics harmonicsOf (const std::function<double (double)>& curve, double amplitude)
{
    std::array<double, 4> level {};

    for (std::size_t h = 1; h < 4; ++h)
    {
        std::complex<double> sum = 0;
        for (int i = 0; i < 4096; ++i)
        {
            const double angle = twoPi * i / 4096;
            sum += curve (amplitude * std::sin (angle)) * std::polar (2.0 / 4096, -(double) h * angle);
        }
        level[h] = 20.0 * std::log10 (std::abs (sum) + 1.0e-15);
    }

    return { level[1], level[2] - level[1], level[3] - level[1] };
}
}

TEST_CASE ("iron saturates low notes first", "[dsp][nonlinear]")
{
    // The formula for small flux: a third harmonic of k/4 (100 / f)^2 A^2 of the note, times 3.
    const double expected = 20.0 * std::log10 (0.05 * 0.75 * std::pow (dbToGain (-6), 2.0));
    const auto low = harmonics (Type::iron, 0, 100, -6), high = harmonics (Type::iron, 0, 1000, -6);
    CHECK (low.third == Approx (expected).margin (0.5));
    CHECK (low.third - high.third == Approx (40).margin (0.5));
    CHECK (low.third - harmonics (Type::iron, 0, 100, -26).third == Approx (40).margin (0.5));
    CHECK (low.second < -110);
}

TEST_CASE ("the flux in the iron forgets an offset", "[dsp][nonlinear]")
{
    IronCore iron;
    iron.prepare (192000);
    Double2 output;

    for (int i = 0; i < 2 * 192000; ++i)
        output = iron.process (Double2 (0.05, -0.05));

    // Settled, the flux no longer changes, so the core passes the offset on as it is.
    CHECK (output.first() == Approx (0.05).margin (1.0e-6));
    CHECK (output.second() == Approx (-0.05).margin (1.0e-6));

    // The flux itself stays at 20 times the offset. Without the leak it would be 1000 times, and
    // a small tone on top would vanish.
    double loudest = 0;
    for (int i = 0; i < 192000; ++i)
        loudest = std::max (loudest, iron.process (Double2 (0.05 + 0.01 * std::sin (twoPi * 1000 * i / 192000))).first() - 0.05);

    CHECK (loudest > 0.008);
}

TEST_CASE ("tube and diode add the harmonics of their curves", "[dsp][nonlinear]")
{
    for (const float drive : { 0.0f, 12.0f, 24.0f })
    {
        INFO ("drive " << drive);
        const double level = dbToGain (drive - 12);
        const auto tube = harmonics (Type::tube, drive, 500, -12);
        const auto tubeFormula = harmonicsOf ([] (double x) { return std::tanh (x + 0.35) - std::tanh (0.35); }, level);
        CHECK (tube.second == Approx (tubeFormula.second).margin (0.5));
        CHECK (tube.third == Approx (tubeFormula.third).margin (0.5));

        const auto diode = harmonics (Type::diode, drive, 500, -12);
        const auto diodeFormula = harmonicsOf ([] (double x) { return x < 0 ? (std::exp (1.25 * x) - 1) / 1.25 : 1 - std::exp (-x); }, level);
        CHECK (diode.second == Approx (diodeFormula.second).margin (0.5));
        CHECK (diode.third == Approx (diodeFormula.third).margin (0.5));
        CHECK (diode.third > diode.second);
    }

    const auto gentle = harmonics (Type::tube, 0, 500, -12);
    CHECK (gentle.second > gentle.third + 10);
}

TEST_CASE ("bright colors only the highs", "[dsp][nonlinear]")
{
    CHECK (harmonics (Type::bright, 24, 200, -12).third < -60);
    CHECK (harmonics (Type::bright, 24, 5000, -12).third > -30);
}

TEST_CASE ("a tone at -18 dBFS keeps its level at any drive", "[dsp][nonlinear]")
{
    for (const auto type : { Type::tube, Type::diode, Type::bright, Type::iron })
        for (const float drive : { -12.0f, 0.0f, 12.0f, 24.0f })
        {
            INFO ("type " << (int) type << " drive " << drive);
            CHECK (harmonics (type, drive, type == Type::bright ? 8000 : 1000, -18).fundamental == Approx (-18).margin (0.3));
        }

    // Iron takes the most from the lowest notes, where it is used the most.
    for (const double hz : { 50.0, 70.0, 100.0, 200.0, 400.0, 1000.0 })
        for (const float drive : { 0.0f, 12.0f, 24.0f, 30.0f, 36.0f })
        {
            INFO ("iron at " << hz << " Hz, drive " << drive);
            CHECK (harmonics (Type::iron, drive, hz, -18).fundamental == Approx (-18).margin (1));
        }
}

TEST_CASE ("colors don't alias", "[dsp][nonlinear]")
{
    constexpr std::size_t size = 1 << 15;
    const auto bin = exactBin (5000, rate, size);

    for (const auto type : { Type::tube, Type::diode, Type::bright, Type::iron })
    {
        auto color = made (type, 12);
        auto audio = sine ((double) bin * rate / size, dbToGain (-6), rate, 4 * size);
        process (color, audio);
        INFO ("type " << (int) type);
        CHECK (worstAliasDb (spectrumDb (audio.left.data() + 3 * size, size), bin, rate) < -90);
    }
}

TEST_CASE ("every color has the same delay and off is exact", "[dsp][nonlinear]")
{
    const auto input = noise (0.3f, 4000);
    auto output = input;
    auto off = made (Type::off, 0);
    process (off, output);
    const auto delay = (std::size_t) off.latencySamples();
    bool isExact = true;

    for (std::size_t i = delay; i < input.size(); ++i)
        isExact &= output.left[i] == input.left[i - delay] && output.right[i] == input.right[i - delay];

    CHECK (isExact);

    // Barely driven, the others give the input back too.
    for (const auto type : { Type::tube, Type::diode, Type::bright, Type::iron })
    {
        auto color = made (type, -24);
        auto tone = sine (1000, 0.05f, rate, 48000);
        const auto original = tone;
        process (color, tone);
        double worst = 0;
        for (std::size_t i = 40000; i < tone.size(); ++i)
            worst = std::max (worst, (double) std::abs (tone.left[i] - original.left[i - delay]));
        INFO ("type " << (int) type);
        CHECK (worst < 0.05 * 0.01);
    }
}

TEST_CASE ("changing a color doesn't click", "[dsp][nonlinear]")
{
    auto color = made (Type::off, 0);
    auto tone = sine (200, 0.25f, rate, 96000);
    int step = 0;

    for (std::size_t start = 0; start < tone.size(); start += 480, ++step)
    {
        if (step % 20 == 5)
            color.setType ((Type) ((step / 20) % 5));
        if (step % 20 == 15)
            color.setDriveDb (step % 40 == 15 ? 9.0f : 0.0f);
        color.process (tone.left.data() + start, tone.right.data() + start, 480);
    }

    // The third difference of a jump by 1 is 3. Of the tone and its lower harmonics it's tiny.
    double worst = 0;
    for (std::size_t i = 100; i < tone.size(); ++i)
        worst = std::max (worst, std::abs ((double) tone.left[i] - 3.0 * tone.left[i - 1] + 3.0 * tone.left[i - 2] - tone.left[i - 3]));

    CHECK (worst < 0.0005);
}

TEST_CASE ("colors survive anything finite", "[dsp][nonlinear]")
{
    for (const auto type : { Type::tube, Type::diode, Type::bright, Type::iron })
    {
        auto color = made (type, 36);
        auto audio = noise (1.0e5f, 9600);
        std::fill (audio.left.begin() + 4800, audio.left.end(), 0.0f);
        std::fill (audio.right.begin() + 4800, audio.right.end(), 1.0f);
        process (color, audio);
        bool isFinite = true;
        for (float x : audio.left)
            isFinite &= std::isfinite (x);
        INFO ("type " << (int) type);
        CHECK (isFinite);
    }
}
