#include "ImportedGrid.h"
#include <algorithm>
#include <cmath>

namespace spritz::library
{
BeatGrid gridFromMarks (std::vector<BeatGrid::Anchor> marks, int beatsPerBar)
{
    std::vector<BeatGrid::Anchor> needed;
    std::size_t from = 0;

    for (std::size_t i = 0; i < marks.size(); ++i)
    {
        if (i == 0 || i + 1 == marks.size()) { needed.push_back (marks[i]); continue; }

        // Skipped as long as a straight line to the next mark stays within a millisecond of all in between.
        const auto& a = marks[from];
        const auto& b = marks[i + 1];
        const auto perBeat = (b.seconds - a.seconds) / (b.beat - a.beat);
        const auto isStraight = std::all_of (marks.begin() + (std::ptrdiff_t) from + 1, marks.begin() + (std::ptrdiff_t) i + 1,
                                             [&] (auto& m) { return std::abs (a.seconds + (m.beat - a.beat) * perBeat - m.seconds) < 0.001; });
        if (isStraight) continue;
        needed.push_back (marks[i]);
        from = i;
    }

    auto grid = BeatGrid::fromAnchors (std::move (needed));
    grid.beatsPerBar = beatsPerBar;
    if (! hasPlausibleTempo (grid)) return {};

    const auto barsBefore = std::ceil (grid.beatAt (0) / beatsPerBar - 1e-3);
    return barsBefore == 0 ? grid : grid.withDownbeatMoved ((int) barsBefore * beatsPerBar);
}

bool hasPlausibleTempo (const BeatGrid& grid)
{
    const auto points = grid.points().first (grid.points().size() - 1);
    return grid.isValid() && std::all_of (points.begin(), points.end(), [&] (auto& p) { const auto bpm = grid.bpmAt (p.beat); return bpm >= 10 && bpm <= 1500; });
}
}
