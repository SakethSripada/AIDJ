#include "critic/suggest/Shape.h"
#include <algorithm>
#include <cmath>

namespace spritz::critic
{
Shape::Shape (const Track& t) : subject (&t), sections (t.analysis->sections)
{
    const auto& a = *t.analysis;
    length = a.bars > 0 ? a.bars : (int) std::floor (a.grid.beatAt (a.audibleEnd > 0 ? a.audibleEnd : std::max (a.seconds, t.seconds)) / 4);
    length = std::max (length, 1);

    starts = a.phrases;
    if (starts.empty()) for (int bar = 0; bar < length; bar += 8) starts.push_back (bar);
    if (starts.back() < length) starts.push_back (length);

    if (sections.empty())
    {
        Section all;
        all.bars = length;
        all.energy = a.energy;
        all.hasVocals = ! a.vocals.empty();
        sections.push_back (all);
    }
    certain = ! a.sections.empty() && std::all_of (a.sections.begin(), a.sections.end(), [] (auto& s) { return s.confidence >= 0.4f; });
}

const Section& Shape::sectionAt (double bar) const
{
    const auto after = std::upper_bound (sections.begin(), sections.end(), bar + 0.01, [] (double b, auto& s) { return b < s.bar; });
    return after == sections.begin() ? sections.front() : *(after - 1);
}

bool Shape::startsSection (double bar) const
{
    return bar >= length - 0.01 || std::any_of (sections.begin(), sections.end(), [bar] (auto& s) { return std::abs (s.bar - bar) < 0.01; });
}

float Shape::energy (double from, double to) const
{
    const auto& bars = analysis().barEnergy;
    float sum = 0;
    int count = 0;
    for (int bar = std::max (0, (int) std::floor (from)); bar < std::min (length, (int) std::ceil (to)); ++bar, ++count)
        sum += (std::size_t) bar < bars.size() ? bars[(std::size_t) bar] : sectionAt (bar).energy;
    return count > 0 ? sum / (float) count : 0.0f;
}

float Shape::activity (Stem stem, double from, double to) const
{
    const auto& table = analysis().stemActivity;
    float sum = 0;
    int count = 0;
    for (int bar = std::max (0, (int) std::floor (from)); bar < std::min (length, (int) std::ceil (to)); ++bar, ++count)
    {
        if ((std::size_t) bar < table.size() && (std::size_t) stem < table[(std::size_t) bar].size())
        {
            sum += table[(std::size_t) bar][(std::size_t) stem];
            continue;
        }
        const auto& s = sectionAt (bar);
        sum += stem == Stem::drums ? s.hasDrums : stem == Stem::bass ? s.hasBass : stem == Stem::vocals ? s.hasVocals : 1.0f;
    }
    return count > 0 ? sum / (float) count : 0.0f;
}

double Shape::sung (double from, double to) const
{
    double beats = 0;
    for (const auto& v : analysis().vocals) beats += std::max (0.0, std::min (v.end, to * 4) - std::max (v.start, from * 4));
    return beats;
}

double Shape::lineLeft (double bar) const
{
    for (const auto& v : analysis().vocals)
        if (v.start < bar * 4 - 0.25 && v.end > bar * 4 + 0.25) return v.end - bar * 4;
    return 0;
}

double Shape::lineBegun (double bar) const
{
    for (const auto& v : analysis().vocals)
        if (v.start < bar * 4 - 0.25 && v.end > bar * 4 + 0.25) return bar * 4 - v.start;
    return 0;
}
}
