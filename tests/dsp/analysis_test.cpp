#include "DrumLoop.h"
#include "SampleTests.h"
#include "dsp/analysis/OnsetDetector.h"
#include "dsp/analysis/PitchDetector.h"
#include <catch2/catch_test_macros.hpp>
#include <ctime>

using namespace spritz::dsp;
using namespace spritz::dsp::test;

TEST_CASE ("onsets are found and placed to the millisecond", "[analysis]")
{
    int found = 0, missed = 0, wrong = 0, tempoRight = 0;
    std::vector<double> errors;
    double seconds = 0, audioSeconds = 0;

    for (unsigned seed = 1; seed <= 50; ++seed)
    {
        const auto loop = DrumLoop::make (seed);
        const auto buffer = loop.buffer();
        const auto start = std::clock();             // processor time, so a busy machine doesn't matter
        const auto rhythm = analyzeRhythm (*buffer);
        seconds += (double) (std::clock() - start) / CLOCKS_PER_SEC;
        audioSeconds += (double) loop.audio.size() / loop.sampleRate;

        std::vector<bool> used (loop.hits.size());

        for (auto& onset : rhythm.onsets)
        {
            if (onset.strength < minimumStrength (50))
                continue;

            bool matched = false;

            for (std::size_t i = 0; i < loop.hits.size() && ! matched; ++i)
                if (const double ms = 1000.0 * (double) (onset.frame - loop.hits[i]) / loop.sampleRate; ! used[i] && std::abs (ms) <= 10.0)
                {
                    used[i] = matched = true;
                    errors.push_back (std::abs (ms));
                }

            ++(matched ? found : wrong);
        }

        missed += (int) std::count (used.begin(), used.end(), false);
        const double ratio = rhythm.beatsPerMinute / loop.beatsPerMinute;
        tempoRight += std::abs (ratio - 1) < 0.001 || std::abs (ratio - 2) < 0.002 || std::abs (ratio - 0.5) < 0.0005 ? 1 : 0;
    }

    std::sort (errors.begin(), errors.end());
    const double f = 2.0 * found / (2.0 * found + missed + wrong), median = errors[errors.size() / 2];
    INFO ("found " << found << ", missed " << missed << ", wrong " << wrong << ": F " << f << ", median error " << median << " ms, 95% " << errors[errors.size() * 95 / 100]);
    INFO ("tempo right in " << tempoRight << " of 50; " << audioSeconds / seconds << " times real time");
    CHECK (f >= 0.95);
    CHECK (median <= 1.0);
    CHECK (tempoRight >= 45);
    CHECK (audioSeconds / seconds > 50.0);
}

TEST_CASE ("silence and steady tones have no onsets", "[analysis]")
{
    CHECK (analyzeRhythm (*makeSample (48000, 48000, [] (double) { return 0.0; })).onsets.empty());
    CHECK (analyzeRhythm (*SampleBuffer::create ({}, {}, 48000)).onsets.empty());

    // Vibrato moves energy between bands, which plain spectral flux takes for onsets.
    const auto vibrato = makeSample (48000, 96000, [] (double t) { return 0.5 * std::sin (twoPi * 500 * t + 4.0 * std::sin (twoPi * 5 * t)); });
    int count = 0;

    for (auto& onset : analyzeRhythm (*vibrato).onsets)
        count += onset.strength > minimumStrength (50) && onset.frame > 2400 ? 1 : 0;

    CHECK (count == 0);
}

TEST_CASE ("root pitches are found to the cent", "[analysis]")
{
    double worst = 0;

    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (double pitch = 21.3; pitch < 96; pitch += 3.7)
        {
            // A decaying tone with overtones, where the second is louder than the first.
            const double hz = pitchToHz (pitch);
            const auto sample = makeSample (rate, (std::size_t) rate, [=] (double t)
            {
                return std::exp (-2.0 * t) * (0.3 * std::sin (twoPi * hz * t) + 0.4 * std::sin (twoPi * 2 * hz * t + 1) + 0.1 * std::sin (twoPi * 3 * hz * t + 2));
            });

            const auto found = detectRootPitch (*sample);
            INFO (pitch << " at " << rate);
            REQUIRE (found);
            CHECK (std::abs (found->semitones - pitch) < 0.05);
            worst = std::max (worst, std::abs (found->semitones - pitch) * 100.0);
        }

    INFO ("worst " << worst << " cents");
    CHECK (worst < 3.0);
}

