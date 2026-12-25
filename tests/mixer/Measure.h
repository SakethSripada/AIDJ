#pragma once

#include "MixerRig.h"
#include <memory>
#include <span>

namespace spritz::engine::test
{
inline double db (double x)                             { return 20 * std::log10 (std::max (x, 1e-12)); }

inline double rms (std::span<const float> x)
{
    double sum = 0;
    for (float v : x) sum += (double) v * v;
    return std::sqrt (sum / (double) std::max<std::size_t> (1, x.size()));
}

inline double peak (std::span<const float> x)
{
    double most = 0;
    for (float v : x) most = std::max (most, (double) std::abs (v));
    return most;
}

inline std::span<const float> part (const std::vector<float>& x, double from, double to)
{
    return std::span (x).subspan ((std::size_t) from, (std::size_t) (to - from));
}

/** Level of one frequency, by correlating with it under a Hann window. */
inline double toneLevel (std::span<const float> x, double hz, double rate = 44100)
{
    double re = 0, im = 0, sum = 0;
    for (std::size_t n = 0; n < x.size(); ++n)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * (double) n / (double) x.size());
        const double phase = 2 * std::numbers::pi * std::fmod (hz * (double) n / rate, 1.0);
        re += w * x[n] * std::cos (phase);
        im += w * x[n] * std::sin (phase);
        sum += w;
    }
    return 2 * std::sqrt (re * re + im * im) / sum;
}

/** The loudest millisecond above 6 kHz, in dBFS. With a low tone as the input only clicks are there. */
inline double loudestClick (std::span<const float> x, double rate = 44100)
{
    // Four one-pole high-passes in a row: 24 dB per octave take a tone at 200 Hz down by 118 dB.
    const double g = std::tan (std::numbers::pi * 6000 / rate), share = g / (1 + g);
    std::array<double, 4> state {};
    const auto length = (std::size_t) (rate / 1000);
    double most = 0, sum = 0;

    for (std::size_t n = 0; n < x.size(); ++n)
    {
        double y = x[n];
        for (auto& s : state) { const double v = (y - s) * share, low = s + v; s = low + v; y -= low; }
        if (n > 256) sum += y * y;
        if (n % length == length - 1) { most = std::max (most, sum / (double) length); sum = 0; }
    }

    return db (std::sqrt (most));
}

/** White noise that is the same every time. */
inline float noiseAt (Frame n, int seed)
{
    auto z = (std::uint64_t) n * 0x9e3779b97f4a7c15ull + (std::uint64_t) seed * 0xd1b54a32d192ed03ull + 0x1234567;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return (float) ((z ^ (z >> 31)) >> 40) * 0x1p-23f - 1.0f;
}

inline Source noise (float level, int seed = 1)
{
    return [=] (Frame n, int stem, int channel) { return level * noiseAt (n, seed * 100 + stem * 10 + channel); };
}

/** Noise shaped like music: falling by 3 dB per octave. Only for sources that are read once, in order. */
inline Source pink (float level)
{
    auto state = std::make_shared<std::array<std::array<double, 3>, 2>>();
    return [state, level] (Frame n, int, int c)
    {
        auto& s = (*state)[(std::size_t) c];
        const double w = noiseAt (n, c);
        s[0] = 0.99765 * s[0] + w * 0.0990460;
        s[1] = 0.96300 * s[1] + w * 0.2965164;
        s[2] = 0.57000 * s[2] + w * 1.0526913;
        return (float) (level * (s[0] + s[1] + s[2] + w * 0.1848));
    };
}
}
