#pragma once

#include "analysis/Analyzer.h"
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace spritz::analysis
{
/** What plays in a stretch of an invented track. */
struct Layer
{
    int bars = 8;
    bool kick = false, hats = false, bass = false;
    float pad = 0, riser = 0;                   // amplitudes; the riser grows to this
};

inline constexpr double testBpm = 128, testRate = 44100, testBar = 4 * 60 / testBpm;

inline BeatGrid testGrid (double firstBeat = 0)
{
    return BeatGrid::fromAnchors ({ { 0, firstBeat }, { 4, firstBeat + testBar } });
}

/** Plays the layers one after the other, after so many seconds of silence. */
inline Audio play (const std::vector<Layer>& layers, double silence = 0)
{
    using std::numbers::pi;
    std::vector<float> sound ((std::size_t) (silence * testRate));
    std::uint32_t seed = 1;
    const auto noise = [&] { return (float) (seed = seed * 1664525 + 1013904223) / 2147483648.0f - 1; };

    for (const auto& layer : layers)
    {
        const auto length = (std::size_t) (layer.bars * testBar * testRate);

        for (std::size_t n = 0; n < length; ++n)
        {
            const double t = (double) n / testRate, beat = std::fmod (t, testBar / 4), eighth = std::fmod (t + testBar / 8, testBar / 4);
            const float hiss = noise();
            double x = 0;
            if (layer.kick) x += 0.6 * std::exp (-beat * 12) * std::sin (2 * pi * (50 * beat + 4 * (1 - std::exp (-beat * 40))));
            if (layer.hats) x += 0.2 * std::exp (-eighth * 60) * hiss;
            if (layer.bass) x += 0.25 * std::min (beat * 8, 1.0) * std::sin (2 * pi * 55 * t);
            for (const double hz : { 220.0, 277.2, 329.6, 659.3 }) x += layer.pad / 4 * std::sin (2 * pi * hz * t);
            x += layer.riser * hiss * (double) n / (double) length;
            sound.push_back ((float) x);
        }
    }

    Audio audio;
    audio.sampleRate = testRate;
    audio.channels = { sound, sound };
    return audio;
}
}
