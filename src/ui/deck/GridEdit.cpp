#include "GridEdit.h"
#include <algorithm>
#include <cmath>

namespace spritz::ui
{
namespace
{
constexpr double slowest = 40.0, fastest = 260.0, tapsEnd = 2.0;

/** All lines moved apart or together around the first anchor. */
BeatGrid spread (const BeatGrid& grid, double factor)
{
    const double first = grid.points().front().seconds;
    std::vector<BeatGrid::Anchor> anchors (grid.points().begin(), grid.points().end());
    for (auto& a : anchors) a.seconds = first + (a.seconds - first) * factor;
    auto result = BeatGrid::fromAnchors (std::move (anchors));
    result.beatsPerBar = grid.beatsPerBar;
    return result;
}
}

GridEdit::GridEdit (const BeatGrid& g, double guess) : original (g), now (g)
{
    if (! now.isValid()) now = BeatGrid::steady (0.0, guess > 0.0 ? guess : 120.0);
}

void GridEdit::begin()
{
    if (before.empty() || ! (before.back() == now)) before.push_back (now);
}

void GridEdit::undo()
{
    times.clear();
    // A drag that came back to where it began left a step that changes nothing.
    while (! before.empty())
    {
        const auto last = before.back();
        before.pop_back();
        if (last == now) continue;
        now = last;
        return;
    }
}

void GridEdit::change (const BeatGrid& to)
{
    if (to.isValid() && to.bpm() >= slowest && to.bpm() <= fastest) now = to;
}

void GridEdit::shift (double seconds)           { change (now.shiftedBy (seconds)); }
void GridEdit::beatHere (double seconds)        { shift (seconds - now.secondsAt (std::round (now.beatAt (seconds)))); }

void GridEdit::downbeatHere (double seconds)
{
    const int bar = now.beatsPerBar, beat = (int) std::lround (now.beatAt (seconds)) % bar;
    change (now.withDownbeatMoved ((beat + bar) % bar));
}

void GridEdit::scale (double factor)            { change (now.scaled (factor)); }
void GridEdit::setTempo (double bpm)            { if (bpm > 0.0) change (spread (now, now.bpm() / bpm)); }

void GridEdit::stretch (double at, double seconds)
{
    const double length = at - now.points().front().seconds;
    if (std::abs (length) > 1.0) change (spread (now, (length + seconds) / length));
}

void GridEdit::tap (double clock, double at, double rate)
{
    if (! times.empty() && clock - times.back() > tapsEnd) times.clear();
    times.push_back (clock);
    if (times.size() < 4) return;
    if (times.size() == 4) begin();

    std::vector<double> gaps;
    for (std::size_t i = 1; i < times.size(); ++i) gaps.push_back (times[i] - times[i - 1]);
    std::nth_element (gaps.begin(), gaps.begin() + (std::ptrdiff_t) gaps.size() / 2, gaps.end());

    // The whole stretch is surer than one gap, unless a tap was missed.
    const double middle = gaps[gaps.size() / 2], mean = (times.back() - times.front()) / (double) gaps.size();
    const double gap = std::abs (mean - middle) < 0.06 * middle ? mean : middle;
    if (gap <= 0.0 || rate <= 0.0) return;
    const double bpm = 60.0 / gap / rate, whole = std::round (bpm);
    const double error = bpm * 0.03 / std::max (0.1, times.back() - times.front());      // a hand is right to about 30 ms

    const double tempo = std::abs (bpm - whole) <= error ? whole : bpm;
    auto tapped = BeatGrid::steady (at, tempo);
    tapped.beatsPerBar = now.beatsPerBar;
    change (tapped);
}
}
