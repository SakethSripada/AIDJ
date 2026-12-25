#include "SyntheticSong.h"
#include "dsp/analysis/BeatTracker.h"
#include <catch2/catch_test_macros.hpp>
#include <ctime>

using namespace spritz::dsp;
using spritz::dsp::test::SyntheticSong;

namespace
{
/** The usual measure: a beat counts when it is within 70 ms of a true one. */
double fMeasure (const std::vector<double>& found, const std::vector<double>& truth, double tolerance = 0.07)
{
    std::vector<bool> used (truth.size());
    int right = 0;

    for (double f : found)
        for (std::size_t i = 0; i < truth.size(); ++i)
            if (! used[i] && std::abs (f - truth[i]) <= tolerance) { used[i] = true; ++right; break; }

    return 2.0 * right / (double) (found.size() + truth.size());
}

SyntheticSong::Settings songNumber (unsigned n)
{
    using Feel = SyntheticSong::Feel;
    SyntheticSong::Settings s;
    s.seed = n;
    s.tempo = 60.0 + 140.0 * ((n * 37) % 50) / 49.0;
    s.feel = std::array { Feel::straight, Feel::fourOnTheFloor, Feel::swung, Feel::halfTime, Feel::straight }[n % 5];
    s.root = (int) (n * 5 % 12);
    s.isMinor = n % 2 == 0;
    s.lead = n % 3 == 0 ? 0.0 : 0.13 * (n % 7);
    s.drift = n % 10 == 0 ? 0.03 : 0.0;
    return s;
}
}

TEST_CASE ("the beats of songs from 60 to 200 bpm are found", "[analysis][beats]")
{
    double sum = 0, sumAtAnyLevel = 0, seconds = 0, audioSeconds = 0;
    int downbeats = 0, exact = 0, steady = 0, numSteady = 0;

    for (unsigned n = 50; n < 100; ++n)
    {
        const auto s = songNumber (n);
        const auto song = SyntheticSong::make (s);
        const auto buffer = song.buffer();
        const auto start = std::clock();
        const auto result = trackBeats (*buffer, analyzeRhythm (*buffer));
        seconds += (double) (std::clock() - start) / CLOCKS_PER_SEC;
        audioSeconds += (double) song.audio.size() / song.sampleRate;

        // The same music can be counted twice as fast or half as fast.
        std::vector<double> twice, half;
        for (std::size_t i = 0; i < song.beats.size(); ++i)
        {
            twice.push_back (song.beats[i]);
            if (i + 1 < song.beats.size()) twice.push_back ((song.beats[i] + song.beats[i + 1]) / 2);
            if (i % 2 == 0) half.push_back (song.beats[i]);
        }

        const double f = fMeasure (result.beats, song.beats), best = std::max ({ f, fMeasure (result.beats, twice), fMeasure (result.beats, half) });
        sum += f;
        sumAtAnyLevel += best;
        const double ratio = result.beatsPerMinute / s.tempo;
        const double level = std::exp2 (std::round (std::log2 (ratio)));
        if (s.drift == 0) { ++numSteady; steady += result.isSteady; exact += std::abs (ratio / level - 1.0) < 0.0003; }
        if (! result.beats.empty()) downbeats += fMeasure ({ result.beats[(std::size_t) result.firstDownbeat] }, [&] { std::vector<double> bars; for (std::size_t i = 0; i < song.beats.size(); i += 4) bars.push_back (song.beats[i]); return bars; }()) > 0;
        UNSCOPED_INFO (n << " feel " << (int) s.feel << " " << s.tempo << " found " << result.beatsPerMinute << (result.isSteady ? " steady" : "") << " F " << f << " any " << best << " conf " << result.confidence);
    }

    INFO ("F " << sum / 50 << ", at any level " << sumAtAnyLevel / 50 << ", tempo exact " << exact << " of " << numSteady << ", steady " << steady << ", downbeats " << downbeats << ", " << audioSeconds / seconds << " times real time");
    CHECK (sum / 50 >= 0.95);
    CHECK (sumAtAnyLevel / 50 >= 0.95);
    CHECK (exact >= numSteady * 9 / 10);
    CHECK (downbeats >= 45);
}
