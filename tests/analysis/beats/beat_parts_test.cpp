#include "analysis/beats/Bars.h"
#include "analysis/beats/BeatNumbers.h"
#include "analysis/beats/MelSpectrogram.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>

using namespace spritz::analysis;
using Catch::Approx;

TEST_CASE ("The mel spectrogram has the values that the beat model was trained with", "[beats]")
{
    std::vector<float> sine (22050);
    for (std::size_t i = 0; i < sine.size(); ++i) sine[i] = (float) (0.5 * std::sin (2 * std::numbers::pi * 1000 * (double) i / 22050));

    const auto mel = MelSpectrogram::of (sine);
    REQUIRE (mel.frames() == 51);
    const auto frame = mel.frame (25);

    // From the authors' own code, in Python.
    CHECK (frame[35] == Approx (5.678938).margin (0.001));
    CHECK (frame[36] == Approx (7.609602).margin (0.001));
    CHECK (frame[37] == Approx (8.292377).margin (0.001));
    CHECK (frame[38] == Approx (7.505820).margin (0.001));
    CHECK (frame[39] == Approx (5.398054).margin (0.001));
    CHECK (mel.frame (0)[37] == Approx (7.594548).margin (0.001));
}

TEST_CASE ("Beats are counted through gaps and past extra ones", "[beats]")
{
    std::vector<HeardBeat> heard;
    for (int i = 0; i < 64; ++i)
    {
        if (i >= 20 && i < 28) continue;
        heard.push_back ({ 0, i * 0.5 + (i % 2 ? 0.004 : -0.004), 1 });
        if (i == 40) heard.push_back ({ 0, 20.25, 1 });
    }

    for (auto& b : numberBeats (heard)) CHECK (b.number == std::round (b.seconds / 0.5));
}

TEST_CASE ("The line of most beats is found among many that are elsewhere", "[beats]")
{
    std::vector<HeardBeat> heard;
    for (int i = 0; i < 200; ++i) heard.push_back ({ 0, 3 + i * 0.46 + (i >= 60 && i < 110 ? 0.17 : 0.0), 1 });

    const auto common = findCommonLine (heard);
    CHECK (common.line.period == Approx (0.46).margin (0.0005));
    CHECK (std::abs (common.line.at (std::round ((3 - common.line.start) / common.line.period)) - 3) < 0.045);
    CHECK (common.share == Approx (0.75).margin (0.03));
}

TEST_CASE ("Bars are of four beats unless they are clearly of three", "[beats]")
{
    const auto evidence = [] (int length, int first)
    {
        std::vector<double> result;
        for (int i = 0; i < 96; ++i) result.push_back (i % length == first ? 3 : -4);
        return result;
    };

    const auto four = findBars (evidence (4, 2), true), three = findBars (evidence (3, 1), true);
    CHECK (four.beatsPerBar == 4);
    CHECK (four.first == 2);
    CHECK (four.confidence > 0.9f);
    CHECK (three.beatsPerBar == 3);
    CHECK (three.first == 1);
    CHECK (findBars (evidence (3, 1), false).beatsPerBar == 4);
    CHECK (findBars (std::vector<double> (96, -4.0), true).confidence < 0.1f);
}
