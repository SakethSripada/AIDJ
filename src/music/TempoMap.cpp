#include "music/TempoMap.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace spritz
{
TempoMap::TempoMap() : segments { { 0, 0, 120.0 / (60.0 * 44100.0), 0 } }, given { Point {} } {}

Result<TempoMap> TempoMap::make (std::span<const Point> points, double sampleRate, double frameOfFirst)
{
    if (points.empty())
        return Error { "A tempo map needs at least one point." };

    if (! (sampleRate > 0) || ! std::isfinite (frameOfFirst))
        return Error { "A tempo map needs a sample rate above 0 and a finite start." };

    for (std::size_t i = 0; i < points.size(); ++i)
    {
        if (! (points[i].bpm >= 10 && points[i].bpm <= 1000))
            return Error { "Tempo point " + std::to_string (i + 1) + " has a tempo outside 10 to 1000 BPM." };

        if (! std::isfinite (points[i].beat) || (i > 0 && points[i].beat <= points[i - 1].beat))
            return Error { "Tempo point " + std::to_string (i + 1) + " isn't after the one before it." };
    }

    TempoMap map;
    map.rate = sampleRate;
    map.origin = frameOfFirst;
    map.given.assign (points.begin(), points.end());
    map.segments.clear();

    double frame = frameOfFirst;

    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const double perFrame = points[i].bpm / (60.0 * sampleRate);
        Segment s { frame, points[i].beat, perFrame, 0 };

        if (i + 1 < points.size())
        {
            const double endPerFrame = points[i].glidesToNext ? points[i + 1].bpm / (60.0 * sampleRate) : perFrame;
            const double frames = (points[i + 1].beat - points[i].beat) / (0.5 * (perFrame + endPerFrame));
            s.slope = (endPerFrame - perFrame) / frames;
            frame += frames;
        }

        map.segments.push_back (s);
    }

    return map;
}

double TempoMap::beatAt (double frame) const
{
    const auto after = std::upper_bound (segments.begin() + 1, segments.end(), frame, [] (double f, const Segment& s) { return f < s.frame0; });
    const auto& s = *(after - 1);
    const double d = frame - s.frame0;
    return s.beat0 + (d < 0 ? s.beatsPerFrame * d : (s.beatsPerFrame + 0.5 * s.slope * d) * d);
}

double TempoMap::frameAt (double beat) const
{
    const auto after = std::upper_bound (segments.begin() + 1, segments.end(), beat, [] (double b, const Segment& s) { return b < s.beat0; });
    const auto& s = *(after - 1);
    const double beats = beat - s.beat0;

    if (beats < 0 || s.slope == 0)
        return s.frame0 + beats / s.beatsPerFrame;

    // The form of the quadratic formula that doesn't subtract nearly equal numbers.
    const double root = std::sqrt (std::max (0.0, s.beatsPerFrame * s.beatsPerFrame + 2.0 * s.slope * beats));
    return s.frame0 + 2.0 * beats / (s.beatsPerFrame + root);
}

double TempoMap::bpmAt (double frame) const
{
    const auto after = std::upper_bound (segments.begin() + 1, segments.end(), frame, [] (double f, const Segment& s) { return f < s.frame0; });
    const auto& s = *(after - 1);
    return (s.beatsPerFrame + s.slope * std::max (0.0, frame - s.frame0)) * 60.0 * rate;
}
}
