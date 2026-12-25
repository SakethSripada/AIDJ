#include "dsp/analysis/SoundProfile.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>

using namespace spritz::dsp;
using Catch::Approx;

namespace
{
constexpr double rate = 48000;
using Audio = std::vector<float>;

template <class Function>
Audio make (double seconds, Function f)
{
    Audio audio ((std::size_t) (seconds * rate));
    for (std::size_t i = 0; i < audio.size(); ++i) audio[i] = (float) f ((double) i / rate);
    return audio;
}

double sine (double hz, double t)       { return std::sin (2.0 * std::numbers::pi * hz * t); }
double saw (double hz, double t)        { return 2.0 * (hz * t - std::floor (hz * t)) - 1.0; }

SoundProfile measure (const Audio& audio)                       { return profileOf (audio, audio, rate); }
SoundSpectra spectra (const Audio& audio)                       { return { audio, audio, rate, measure (audio).loudness }; }
}

TEST_CASE ("a sound's pitch, level and center are measured", "[profile]")
{
    const auto p = measure (make (2, [] (double t) { return 0.1 * sine (440, t); }));
    REQUIRE (p.pitch);
    CHECK (p.pitch->semitones == Approx (69).margin (0.01));
    CHECK (p.truePeak == Approx (-20).margin (0.05));
    CHECK (p.loudness == Approx (-20).margin (0.7));        // in both channels; the weighting is almost flat here
    CHECK (p.crest == Approx (3.01).margin (0.05));
    CHECK (p.dc < -90);
    CHECK (p.strongestPartial == Approx (440).margin (1.5));
    CHECK (p.center == Approx (440).epsilon (0.12));
    CHECK (p.centerAt[2] == Approx (440).epsilon (0.02));
    CHECK (p.end > -22);
}

TEST_CASE ("attack and decay are measured in seconds", "[profile]")
{
    const auto slow = measure (make (2, [] (double t) { return 0.3 * std::min (1.0, t / 0.2) * sine (1000, t); }));
    CHECK (slow.attack == Approx (0.16).margin (0.01));     // 10 to 90 % of a 200 ms ramp
    CHECK (! slow.fallsBy20);

    const auto bell = measure (make (3, [] (double t) { return 0.3 * std::pow (10.0, -t * 30.0 / 20.0) * sine (1000, t); }));    // 30 dB a second
    CHECK (bell.attack < 0.006f);
    REQUIRE ((bell.fallsBy20 && bell.fallsBy60));
    CHECK (*bell.fallsBy20 == Approx (0.667).margin (0.01));
    CHECK (*bell.fallsBy60 == Approx (2.0).margin (0.01));
}

TEST_CASE ("movement has a rate and a depth", "[profile]")
{
    const auto tremolo = measure (make (3, [] (double t) { return 0.3 * std::pow (10.0, 3.0 * sine (5, t) / 20.0) * sine (1000, t); }));    // 6 dB from top to bottom
    CHECK (tremolo.levelMovement.rate == Approx (5).margin (0.2));
    CHECK (tremolo.levelMovement.depth == Approx (6).margin (0.7));

    const auto still = measure (make (3, [] (double t) { return 0.3 * sine (1000, t); }));
    CHECK (still.levelMovement.depth < 0.1f);
    CHECK (still.centerMovement.depth < 0.02f);

    const auto sweeping = measure (make (3, [] (double t) { return 0.3 * std::sin (2.0 * std::numbers::pi * 1000.0 * t - 80.0 * std::cos (2.0 * std::numbers::pi * 2.0 * t)); }));
    CHECK (sweeping.centerMovement.rate == Approx (2).margin (0.1));
    CHECK (sweeping.centerMovement.depth > 0.3f);
}

TEST_CASE ("faults are found: DC, clicks, and sound that mono loses", "[profile]")
{
    const auto offset = measure (make (2, [] (double t) { return 0.01 + 0.1 * sine (300, t); }));
    CHECK (offset.dc == Approx (-40).margin (0.2));

    auto clean = make (2, [] (double t) { return 0.3 * saw (43.65, t); });
    CHECK (measure (clean).clicks.empty());                 // a saw jumps once in every cycle

    auto cut = make (2, [] (double t) { return t < 1.0123 ? 0.3 * sine (110, t) : 0.0; });
    const auto clicks = measure (cut).clicks;
    REQUIRE (clicks.size() == 1);
    CHECK (clicks[0] == Approx (1.0123).margin (0.002));
    CHECK (profileOf (cut, cut, rate, std::vector { 1.0 }).clicks.empty());

    const auto left = make (2, [] (double t) { return 0.2 * sine (80, t); });
    const auto right = make (2, [] (double t) { return -0.2 * sine (80, t); });
    const auto hollow = profileOf (left, right, rate);
    CHECK (hollow.side > 0.99f);
    CHECK (hollow.lowCorrelation == Approx (-1).margin (0.01));
}

TEST_CASE ("silence and very short sounds are measured without harm", "[profile]")
{
    const auto silent = measure (Audio (48000));
    CHECK (! silent.pitch);
    CHECK (silent.loudness <= -100);
    CHECK (silent.clicks.empty());
    CHECK (std::isfinite (measure (Audio (10, 0.5f)).center));
    CHECK (std::isfinite (measure ({}).loudness));
}

TEST_CASE ("the distance between two sounds follows how different they are", "[profile]")
{
    const auto tone = [] (int partials) { return make (1.5, [=] (double t) { double x = 0; for (int k = 1; k <= partials; ++k) x += sine (220.0 * k, t) / k; return 0.2 * x; }); };
    const auto bright = tone (20), almost = tone (18), dark = tone (3);

    CHECK (distance (spectra (bright), spectra (bright)) == 0.0f);

    auto quiet = bright;
    for (auto& x : quiet) x *= 0.25f;
    CHECK (distance (spectra (bright), spectra (quiet)) < 0.3f);

    const float small = distance (spectra (bright), spectra (almost)), large = distance (spectra (bright), spectra (dark));
    CHECK (small < large * 0.5f);
    CHECK (large > 5.0f);
    CHECK (distance (spectra (dark), spectra (bright)) == Approx (large));
}
