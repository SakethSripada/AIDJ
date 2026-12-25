#pragma once

#include "base/Result.h"
#include <cstdint>
#include <span>
#include <vector>

namespace spritz
{
/** Set time is counted in frames at the engine's rate. It starts at 0 and is never reset. */
using Frame = std::int64_t;

/** The tempo of a set: which beat it is at which frame. Immutable, and exact in both directions:
    nothing is accumulated, so two decks that follow it can't drift apart, not even in hours. */
class TempoMap
{
public:
    struct Point
    {
        double beat = 0;
        double bpm = 120;
        bool glidesToNext = false;              // the tempo changes linearly in time until the next point
        bool operator== (const Point&) const = default;
    };

    /** 120 BPM from frame 0. */
    TempoMap();

    /** `frameOfFirst` is where the first point is. Before it, its tempo applies. */
    static Result<TempoMap> make (std::span<const Point>, double sampleRate, double frameOfFirst = 0);

    double beatAt (double frame) const;
    double frameAt (double beat) const;
    double bpmAt (double frame) const;

    double sampleRate() const                   { return rate; }
    std::span<const Point> points() const       { return given; }
    double firstFrame() const                   { return origin; }

private:
    /** beat = beat0 + beatsPerFrame * d + slope * d * d / 2, with d the frames since frame0. */
    struct Segment { double frame0, beat0, beatsPerFrame, slope; };

    std::vector<Segment> segments;
    std::vector<Point> given;
    double rate = 44100, origin = 0;
};
}
