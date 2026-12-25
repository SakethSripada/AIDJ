#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace spritz::engine::test
{
/** The loudest millisecond above 10 kHz, in dB of full scale, and where it is. Tones and fades leave next
    to nothing up there; a jump in the waveform is heard as a click because it does. */
struct Click
{
    double level = -200;
    std::size_t at = 0;
};

inline Click loudestClick (const std::vector<float>& x, std::size_t from, std::size_t to, double sampleRate = 44100)
{
    constexpr int half = 32;
    std::vector<double> kernel (2 * half + 1);

    for (int i = -half; i <= half; ++i)
    {
        const double cutoff = 2 * 10000 / sampleRate, t = std::numbers::pi * i;
        const double lowPass = i == 0 ? cutoff : std::sin (cutoff * t) / t;
        const double w = std::numbers::pi * (double) (i + half) / half;
        const double window = 0.35875 - 0.48829 * std::cos (w) + 0.14128 * std::cos (2 * w) - 0.01168 * std::cos (3 * w);
        kernel[(std::size_t) (i + half)] = ((i == 0 ? 1.0 : 0.0) - lowPass) * window;
    }

    const auto window = (std::size_t) (sampleRate / 1000);
    std::vector<double> squares;
    Click loudest;
    double sum = 0;

    for (std::size_t i = std::max<std::size_t> (from, half); i + half < std::min (to, x.size()); ++i)
    {
        double y = 0;
        for (std::size_t k = 0; k < kernel.size(); ++k) y += kernel[k] * (double) x[i + k - half];

        squares.push_back (y * y);
        sum += y * y;
        if (squares.size() > window) sum -= squares[squares.size() - window - 1];

        const double level = 10 * std::log10 (std::max (sum, 0.0) / (double) window + 1.0e-20);
        if (level > loudest.level) loudest = { level, i };
    }

    return loudest;
}

/** RMS in dB. */
inline double levelOf (const std::vector<float>& x, std::size_t from, std::size_t to)
{
    double sum = 0;
    for (std::size_t i = from; i < to; ++i) sum += (double) x[i] * (double) x[i];
    return 10 * std::log10 (sum / (double) (to - from) + 1.0e-20);
}
}
