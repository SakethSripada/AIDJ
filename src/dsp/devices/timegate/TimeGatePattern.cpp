#include "dsp/devices/timegate/TimeGatePattern.h"
#include <algorithm>
#include <cmath>

namespace spritz::dsp::timegate
{
Curve::Curve (std::vector<CurvePoint> points, double lowest, double highest) : data (std::move (points))
{
    const auto within = [] (double x, double low, double high) { return std::isfinite (x) ? std::clamp (x, low, high) : low; };

    for (auto& p : data)
        p = { within (p.position, 0.0, 1.0), within (p.value, lowest, highest), within (p.tension, -1.0, 1.0) };

    if (data.empty())
        data.push_back ({ 0.0, lowest });

    std::stable_sort (data.begin(), data.end(), [] (auto& a, auto& b) { return a.position < b.position; });
    pieces.push_back (0);

    for (std::size_t i = 1; i < data.size(); ++i)
    {
        // Points less than a sample apart were meant to be a jump, and have to be treated as
        // one to get its crossfade.
        if (data[i].position - data[i - 1].position < 1.0e-6)
            data[i].position = data[i - 1].position;

        pieces.push_back (pieces.back() + (data[i].position == data[i - 1].position && data[i].value != data[i - 1].value ? 1 : 0));
    }
}

std::size_t Curve::firstAfter (double position) const
{
    return (std::size_t) (std::upper_bound (data.begin(), data.end(), position + tolerance,
                                            [] (double x, const CurvePoint& p) { return x < p.position; }) - data.begin());
}

Curve::Value Curve::at (double position) const
{
    const auto next = firstAfter (position);

    if (next == 0)
        return { data.front().value, 0 };

    const auto& a = data[next - 1];

    if (next == data.size())
        return { a.value, pieces[next - 1] };

    const auto& b = data[next];
    double x = std::clamp ((position - a.position) / (b.position - a.position), 0.0, 1.0);

    if (a.tension != 0.0)
    {
        const double bend = 8.0 * a.tension;
        x = std::expm1 (bend * x) / std::expm1 (bend);
    }

    return { a.value + (b.value - a.value) * x, pieces[next - 1] };
}

double Curve::nextJump (double position) const
{
    for (auto i = std::max<std::size_t> (1, firstAfter (position)); i < data.size(); ++i)
        if (pieces[i] != pieces[i - 1])
            return data[i].position;

    return 1.0;
}

std::shared_ptr<const Pattern> Pattern::make (std::string name, std::vector<CurvePoint> time, std::vector<CurvePoint> volume)
{
    if (volume.empty())
        volume.push_back ({ 0.0, 1.0 });

    return std::make_shared<const Pattern> (Pattern { std::move (name), Curve (std::move (time), 0.0, longestDelay),
                                                      Curve (std::move (volume), 0.0, 1.0) });
}
}
