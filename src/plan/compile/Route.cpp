#include "plan/compile/Route.h"
#include <algorithm>
#include <cmath>

namespace spritz::plan
{
namespace
{
constexpr double tiny = 1.0e-7;                 // beats: far below one frame
}

Route::Route (std::span<const Loop> l, std::span<const Skip> s, double r, double lastTrackBeat)
    : loops (l.begin(), l.end()), skips (s.begin(), s.end()), ratio (r), last (lastTrackBeat)
{
    std::stable_sort (loops.begin(), loops.end(), [] (auto& a, auto& b) { return a.bar < b.bar; });
    std::stable_sort (skips.begin(), skips.end(), [] (auto& a, auto& b) { return a.fromBar < b.fromBar; });
}

void Route::enter (double set, double track)
{
    stretches.clear();
    run (set, track);
}

void Route::add (double set, double track, double length)
{
    if (length < tiny) return;

    if (! stretches.empty())
    {
        auto& before = stretches.back();
        const bool goesOn = ! before.isRound && std::abs (before.track + before.length / ratio - track) < tiny;
        if (goesOn) { before.length += length; return; }
    }

    stretches.push_back ({ set, track, length });
}

void Route::run (double set, double track)
{
    // Each loop and skip counts once, so that a skip backward can't lead in circles.
    std::vector<bool> usedLoops (loops.size()), usedSkips (skips.size());

    while (track < last - tiny)
    {
        double next = last;
        const Loop* loop = nullptr;
        const Skip* skip = nullptr;

        for (std::size_t i = 0; i < loops.size(); ++i)
            if (! usedLoops[i] && loops[i].bar * 4 >= track - tiny && loops[i].bar * 4 < next - tiny && (loops[i].bar + loops[i].bars) * 4 <= last + tiny)
                { next = loops[i].bar * 4; loop = &loops[i]; }

        for (std::size_t i = 0; i < skips.size(); ++i)
            if (! usedSkips[i] && skips[i].fromBar * 4 >= track - tiny && skips[i].fromBar * 4 < next + (loop != nullptr ? tiny : -tiny))
                { next = skips[i].fromBar * 4; skip = &skips[i]; loop = nullptr; }

        const double length = std::max (0.0, next - track) * ratio;
        add (set, track, length);
        set += length;
        track = next;

        if (loop != nullptr)
        {
            usedLoops[(std::size_t) (loop - loops.data())] = true;
            const double round = loop->bars * 4;
            for (int i = 0; i < loop->times; ++i, set += round * ratio) stretches.push_back ({ set, track, round * ratio, true });
            track += round;
        }
        else if (skip != nullptr)
        {
            usedSkips[(std::size_t) (skip - skips.data())] = true;
            track = skip->toBar * 4;
        }
        else return;
    }
}

void Route::loop (double from, double until, double beats, bool startsNew, bool goesOn)
{
    if (startsNew) loopOrigin = trackAt (from);
    stopAt (from);

    double at = from;
    while (at < until - tiny)
    {
        const double length = std::min (beats, until - at);
        stretches.push_back ({ at, loopOrigin, length, true });
        at += length;
    }

    if (goesOn && ! stretches.empty()) run (until, stretches.back().track + stretches.back().length / ratio);
}

void Route::stopAt (double set)
{
    while (! stretches.empty() && stretches.back().set >= set - tiny) stretches.pop_back();
    if (! stretches.empty()) stretches.back().length = std::min (stretches.back().length, set - stretches.back().set);
}

double Route::trackAt (double set) const
{
    if (stretches.empty()) return 0;
    const auto after = std::upper_bound (stretches.begin() + 1, stretches.end(), set + tiny, [] (double s, auto& x) { return s < x.set; });
    const auto& here = *(after - 1);
    return here.track + (set - here.set) / ratio;
}

std::optional<double> Route::lastHeardAt (double track) const
{
    for (auto i = stretches.rbegin(); i != stretches.rend(); ++i)
    {
        const double set = i->set + (track - i->track) * ratio;
        if (set >= i->set - tiny && set <= i->setEnd() + tiny) return set;
    }

    return {};
}
}
