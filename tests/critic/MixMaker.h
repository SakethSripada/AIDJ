#pragma once

#include "critic/Critic.h"
#include "plan/Notation.h"
#include "plan/Styles.h"
#include <stdexcept>

namespace spritz::critic::test
{
/** Two tracks and the way from one to the other. Bars are written as they are kept, from 0. */
struct MixSketch
{
    std::string from, to, style;
    double at = 0, in = 0, bars = 16, change = 8;
    std::vector<std::string> lanes {};          // by hand: "out.low = 0 9:off", bars from 1
    float gainOut = 0, gainIn = 0;
    int semitonesIn = 0;
};

template <class Music>
AuditionRequest requestFor (const MixSketch& sketch, const Music& music, double barsAround = 8)
{
    AuditionRequest request;
    request.barsAround = barsAround;
    auto& plan = request.plan;

    plan::Item a, b;
    a.id = 1;
    a.track = music.id (sketch.from);
    a.gainDb = sketch.gainOut;
    b.id = 2;
    b.track = music.id (sketch.to);
    b.gainDb = sketch.gainIn;
    b.semitones = sketch.semitonesIn;
    plan.items = { a, b };

    plan::Mix mix;
    mix.id = 3;
    request.spot = 3;
    mix.from = 1;
    mix.to = 2;
    mix.atBar = sketch.at;
    mix.inBar = sketch.in;
    mix.bars = sketch.bars;
    mix.switchBar = sketch.change;
    mix.style = sketch.style;

    for (const auto& text : sketch.lanes)
    {
        const auto dot = text.find ('.'), equals = text.find (" = ");
        auto lane = plan::parseLane (text.substr (dot + 1, equals - dot - 1), text.substr (equals + 3));
        if (! lane) throw std::runtime_error (text + ": " + lane.error().message);
        (text.starts_with ("out") ? mix.outLanes : mix.inLanes).push_back (*lane);
    }

    plan.mixes = { mix };
    plan.nextId = 4;
    if (const auto s = plan::applyStyle (plan.mixes[0], plan, music); ! s) throw std::runtime_error (s.error().message);
    return request;
}

inline const Finding* find (const Report& report, std::string_view id)
{
    for (const auto& f : report.findings)
        if (f.id == id) return &f;
    return nullptr;
}
}
