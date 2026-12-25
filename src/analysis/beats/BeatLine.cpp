#include "BeatLine.h"
#include <vector>

namespace spritz::analysis
{
namespace
{
template <class Weight>
BeatLine leastSquares (std::span<const HeardBeat> beats, const BeatLine& before, Weight&& weightOf)
{
    double w = 0, x = 0, y = 0, xx = 0, xy = 0;
    for (auto& b : beats) { const double u = weightOf (b); w += u; x += u * b.number; y += u * b.seconds; }
    if (w <= 0) return before;
    x /= w; y /= w;

    for (auto& b : beats)
    {
        const double u = weightOf (b) * (b.number - x);
        xx += u * (b.number - x);
        xy += u * (b.seconds - y);
    }

    if (xx <= 0 || xy <= 0) return before;
    return { y - xy / xx * x, xy / xx };
}
}

BeatLine fitLine (std::span<const HeardBeat> beats, BeatLine line, double wide, double narrow)
{
    constexpr int widePasses = 4, passes = 14;

    for (int pass = 0; pass < passes; ++pass)
    {
        const double width = pass < widePasses ? wide : narrow;
        line = leastSquares (beats, line, [&] (const HeardBeat& b)
        {
            const double away = (b.seconds - line.at (b.number)) / width;
            return b.weight / (1.0 + away * away);
        });
    }

    return line;
}

BeatLine fitLine (std::span<const HeardBeat> beats)
{
    return leastSquares (beats, {}, [] (const HeardBeat& b) { return b.weight; });
}
}
