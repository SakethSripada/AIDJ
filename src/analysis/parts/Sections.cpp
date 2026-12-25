#include "analysis/parts/Sections.h"

#include <algorithm>
#include <cmath>

namespace spritz::analysis
{
namespace
{
using Kind = Section::Kind;

struct Part
{
    int bar = 0, bars = 0;
    float distance = 0;                         // below the loud parts, see Energy
    float lows = 0;                             // dB below the usual lows of the track
    float drums = 0, bass = 0;                  // bass in dB, between the kicks
    float rise = 0;                             // how much livelier it gets from its first to its last quarter
    bool isFull = false;                        // kick and lows are there, and it isn't much quieter than the loudest
    float confidence = 0.5f;
    Kind kind = Kind::verse;
    bool isDecided = false;

    void decide (Kind k, float sure)
    {
        kind = k;
        confidence = std::clamp (sure, 0.0f, 1.0f);
        isDecided = true;
    }
};

float middleOf (std::vector<float> values)
{
    if (values.empty()) return 0;
    const auto at = values.begin() + (std::ptrdiff_t) (values.size() / 2);
    std::nth_element (values.begin(), at, values.end());
    return *at;
}

template <class Get>
float middleOf (int from, int count, Get get)
{
    std::vector<float> values;
    for (int i = from; i < from + count; ++i) values.push_back (get ((std::size_t) i));
    return middleOf (std::move (values));
}

std::vector<Part> measureParts (const std::vector<int>& segments, const std::vector<BarFeatures>& bars, const Energy& energy, const Activity& activity)
{
    std::vector<float> lows;
    for (const auto& bar : bars) lows.push_back (bar.low);
    const auto usual = lows.begin() + (std::ptrdiff_t) (0.8 * (double) (lows.size() - 1));
    std::nth_element (lows.begin(), usual, lows.end());
    const float usualLow = *usual;

    std::vector<Part> parts;

    for (std::size_t s = 0; s + 1 < segments.size(); ++s)
    {
        auto& part = parts.emplace_back();
        part.bar = segments[s];
        part.bars = segments[s + 1] - part.bar;
        part.distance = middleOf (part.bar, part.bars, [&] (auto i) { return energy.distance[i]; });
        part.lows = usualLow - middleOf (part.bar, part.bars, [&] (auto i) { return bars[i].low; });
        part.drums = middleOf (part.bar, part.bars, [&] (auto i) { return activity[(std::size_t) Stem::drums][i]; });
        part.bass = middleOf (part.bar, part.bars, [&] (auto i) { return bars[i].bass; });
        part.isFull = part.lows < 4 && part.drums > 0.35f && part.distance < 5;

        if (part.bars >= 4)
        {
            const int quarter = part.bars / 4;
            const auto lively = [&] (auto i) { return 0.5f * bars[i].loudness + 0.5f * std::max (bars[i].high, -60.0f) + bars[i].busy; };
            part.rise = middleOf (part.bar + part.bars - quarter, quarter, lively) - middleOf (part.bar, quarter, lively);
        }
    }

    return parts;
}

/** Without a kick or without lows, and quieter than what comes now. An intro of drums is no rest. */
bool comesAfterRest (const std::vector<Part>& parts, std::size_t i)
{
    if (i == 0) return false;
    const auto& before = parts[i - 1];
    return (before.lows >= 4 || before.drums < 0.35f) && before.distance > parts[i].distance + 1.5f;
}

/** Whether the full sound is suddenly back, which is where a drop begins even if a voice or a melody only
    joins some bars later. */
bool leaps (const std::vector<Part>& parts, std::size_t i)
{
    return comesAfterRest (parts, i) || (i > 0 && parts[i - 1].distance > parts[i].distance + 4);
}

/** A few bars that are already as loud as the drop after them, because the build has reached its top. */
bool leadsIntoDrop (const Part& part, const Part& next)
{
    return next.isFull && next.bars >= 8 && (part.bars < 8 || (part.bars == 8 && part.bass < next.bass - 3));
}

void findDrops (std::vector<Part>& parts)
{
    float closest = 100;
    for (const auto& part : parts)
        if (part.isFull && part.bars >= 4) closest = std::min (closest, part.distance);

    // Between verses and drops there is a gap. What follows a breakdown gets the benefit of the doubt.
    std::vector<float> ranks;
    for (std::size_t i = 0; i < parts.size(); ++i) ranks.push_back (std::max (parts[i].distance - closest - (comesAfterRest (parts, i) ? 0.7f : 0.0f), 0.0f));

    std::vector<float> sorted;
    for (std::size_t i = 0; i < parts.size(); ++i)
        if (parts[i].isFull) sorted.push_back (ranks[i]);
    std::ranges::sort (sorted);

    // The highest rank of a drop, and the lowest of all other full parts. Without any, all of them being
    // equally loud, there is little to tell a verse from a drop by.
    float limit = 0, next = 0.8f;
    for (const float rank : sorted)
    {
        if (rank > limit + 0.6f || rank > 1.2f)
        {
            next = rank;
            break;
        }
        limit = rank;
    }

    // A track that rests before its drops makes it doubtful that one starts without.
    bool anyRests = false;
    for (std::size_t i = 0; i < parts.size(); ++i) anyRests = anyRests || (parts[i].isFull && ranks[i] <= limit && comesAfterRest (parts, i));

    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        auto& part = parts[i];
        if (! part.isFull) continue;

        // Within one stretch of full bars, small changes don't make a drop a verse.
        const bool goesOn = i > 0 && parts[i - 1].kind == Kind::drop && parts[i - 1].isDecided && part.distance < parts[i - 1].distance + 1;
        const bool isFollowed = i + 1 < parts.size() && ranks[i + 1] <= limit && leadsIntoDrop (part, parts[i + 1]);
        const bool isStart = isFollowed && part.bars < 8 && leaps (parts, i) && part.distance < parts[i + 1].distance + 2;
        if (ranks[i] > limit && ! goesOn && ! isStart) continue;

        const float margin = std::clamp ((next - limit) / 2, 0.0f, 1.0f);
        const float start = comesAfterRest (parts, i) ? 0.25f : anyRests && ! goesOn ? -0.15f : 0.0f;
        float sure = 0.45f + 0.3f * margin + start - (part.bars < 8 ? 0.2f : 0.0f);
        if (goesOn) sure = std::min (sure, parts[i - 1].confidence);
        part.decide (isFollowed && ! goesOn && ! isStart ? Kind::build : Kind::drop, sure);
    }
}

void findIntro (std::vector<Part>& parts, int totalBars)
{
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        auto& part = parts[i];
        const bool isFirst = i == 0;
        if (part.isDecided || part.bar > totalBars / 4 || part.bar + part.bars > totalBars / 2) break;
        if (! isFirst && (part.distance < 3 || part.rise > 4)) break;
        // Intros gather instruments. Losing them is a breakdown.
        if (! isFirst && part.distance > parts[i - 1].distance + 1.5f) break;
        part.decide (Kind::intro, isFirst ? 0.6f + 0.05f * part.distance : 0.5f);
    }
}

void findOutro (std::vector<Part>& parts, int totalBars)
{
    for (auto part = parts.rbegin(); part != parts.rend(); ++part)
    {
        const bool isLast = part == parts.rbegin();
        if (part->isDecided || part->bar < totalBars * 3 / 4) break;
        if (! isLast && part->distance < 2) break;
        part->decide (Kind::outro, isLast ? 0.6f + 0.05f * part->distance : 0.5f);
    }
}

/** What leads into a drop from below: it rises, or it has more going on than the breakdown before it. */
void findBuilds (std::vector<Part>& parts)
{
    constexpr int longest = 16;
    const auto stepsUp = [&] (std::size_t i) { return i > 0 && parts[i - 1].distance > parts[i].distance + 1.5f; };

    for (std::size_t next = 2; next < parts.size(); ++next)
    {
        const bool leadsOn = parts[next].isDecided && (parts[next].kind == Kind::drop || parts[next].kind == Kind::build);
        if (! leadsOn) continue;
        int length = parts[next].kind == Kind::build ? parts[next].bars : 0;

        for (auto i = next - 1; i > 0; --i)
        {
            auto& part = parts[i];
            length += part.bars;
            if (part.isFull || length > longest || (part.isDecided && part.kind != Kind::intro)) break;
            if (part.rise <= 2.5f && ! stepsUp (i)) break;
            part.decide (Kind::build, 0.5f + 0.04f * std::max (part.rise, 0.0f) + (stepsUp (i) ? 0.2f : 0.0f));
        }
    }
}

/** The same thing twice in a row is one section, unless it changes on the way. */
bool belongTogether (const Section& a, const Section& b)
{
    if (a.kind != b.kind) return false;
    if (a.kind == Kind::build || a.bars < 8 || b.bars < 8) return true;
    return std::abs (a.energy - b.energy) < 1 && a.hasDrums == b.hasDrums && a.hasBass == b.hasBass;
}
}

std::vector<Section> nameSegments (const std::vector<int>& segments, const std::vector<BarFeatures>& bars, const Energy& energy, const Activity& activity)
{
    if (segments.size() < 2 || bars.empty()) return {};

    auto parts = measureParts (segments, bars, energy, activity);
    findDrops (parts);
    findIntro (parts, (int) bars.size());
    findOutro (parts, (int) bars.size());
    findBuilds (parts);

    for (auto& part : parts)
        if (! part.isDecided) part.decide (part.isFull ? Kind::verse : Kind::breakdown, 0.4f + 0.08f * std::abs (part.distance - 3));

    std::vector<Section> sections;

    for (const auto& part : parts)
    {
        const auto shareOf = [&] (Stem stem) { return shareOfBars (activity[(std::size_t) stem], part.bar, part.bars); };
        Section section { part.kind, part.bar, part.bars, energyAt (energy.track, part.distance),
                          shareOf (Stem::drums) > 0.5f, shareOf (Stem::bass) > 0.5f, shareOf (Stem::vocals) > 0.3f, part.confidence };

        if (! sections.empty() && belongTogether (sections.back(), section))
        {
            auto& last = sections.back();
            last.energy = (last.energy * (float) last.bars + section.energy * (float) section.bars) / (float) (last.bars + section.bars);
            last.confidence = std::max (last.confidence, section.confidence);
            last.hasDrums = last.bars >= section.bars ? last.hasDrums : section.hasDrums;
            last.hasBass = last.bars >= section.bars ? last.hasBass : section.hasBass;
            last.hasVocals = shareOfBars (activity[(std::size_t) Stem::vocals], last.bar, last.bars + section.bars) > 0.3f;
            last.bars += section.bars;
            continue;
        }

        sections.push_back (section);
    }

    return sections;
}
}
