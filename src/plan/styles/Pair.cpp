#include "plan/styles/Pair.h"
#include <algorithm>
#include <cmath>

namespace spritz::plan::writing
{
namespace
{
constexpr float certainKey = 0.35f;
constexpr double tiny = 1.0e-9;

float gainOf (float decibels)       { return decibels == off ? 0.0f : std::pow (10.0f, decibels * 0.05f); }
}

Side::Side (const Track& track, const Item* item, double barOfTrack)
    : analysis (track.analysis.get()), origin (barOfTrack),
      ratio (item != nullptr && item->tempoRatio > 0 ? item->tempoRatio : 1.0),
      semitones (item != nullptr ? item->semitones : 0), stems (track.hasStems)
{
}

double Side::bpm() const
{
    return analysis != nullptr && analysis->grid.isValid() ? analysis->grid.bpm() * ratio : 0.0;
}

std::optional<Key> Side::key() const
{
    if (analysis == nullptr || ! analysis->key || analysis->keyConfidence < certainKey) return {};
    return analysis->key->transposed (semitones);
}

bool Side::sings (double startBar, double endBar) const
{
    if (analysis == nullptr) return false;
    const double start = toTrack (startBar), end = toTrack (endBar);
    double sung = 0;
    for (const auto& v : analysis->vocals) sung += std::max (0.0, std::min (v.end, end) - std::max (v.start, start));
    return sung > 1.0;                          // beats: half a second at 120
}

BeatSpan Side::phraseAt (double bar) const
{
    if (analysis != nullptr)
        for (const auto& v : analysis->vocals)
            if (v.start < toTrack (bar) - tiny && v.end > toTrack (bar) + tiny)
                return { toMix (v.start), toMix (v.end) };

    return { bar, bar };
}

double Side::nextPhrase (double bar) const
{
    if (analysis != nullptr)
        for (const auto& v : analysis->vocals)
            if (v.start >= toTrack (bar) - tiny)
                return toMix (v.start);

    return std::numeric_limits<double>::infinity();
}

float Side::activity (Stem stem, double startBar, double endBar) const
{
    if (analysis == nullptr) return 1;
    const auto first = (std::ptrdiff_t) std::floor (toTrack (startBar) / 4), last = (std::ptrdiff_t) std::ceil (toTrack (endBar) / 4);
    float sum = 0;
    int count = 0;

    const auto& table = analysis->stemActivity;
    for (auto bar = std::max<std::ptrdiff_t> (0, first); bar < last && bar < (std::ptrdiff_t) table.size(); ++bar)
        if ((std::size_t) stem < table[(std::size_t) bar].size()) { sum += table[(std::size_t) bar][(std::size_t) stem]; ++count; }

    return count > 0 ? sum / (float) count : 1.0f;
}

double Side::barsLeft() const
{
    return analysis != nullptr && analysis->bars > 0 ? toMix (analysis->bars * 4.0) : 1.0e9;
}

Line& Line::glide (double start, double end, float value, Curve::Shape shape)
{
    const double free = curve.steps.empty() ? 0.0 : curve.steps.back().endBar;
    const float target = isGain ? gainOf (value) : value, now = curve.steps.empty() ? curve.first : curve.steps.back().value;
    start = std::max (start, free);
    end = std::max (end, start);

    if (start > bars + tiny) return *this;
    const bool isJump = end - start < tiny || shape == Curve::Shape::jump;

    if (isJump && start < tiny && curve.steps.empty())      curve.first = target;
    else if (target != now)                                 curve.steps.push_back ({ start, isJump ? start : std::min (end, bars), target, isJump ? Curve::Shape::jump : shape });
    return *this;
}

Pair::Pair (Mix& m, const Track& a, const Track& b, const SetPlan& plan)
    : mix (m), from (a, plan.item (m.from), m.atBar), to (b, plan.item (m.to), m.inBar),
      bars (std::max (0.0, m.bars)), change (std::clamp (m.switchBar, 0.0, bars))
{
    const auto keyOut = from.key(), keyIn = to.key();
    keysClash = keyOut && keyIn && ! isCompatible (*keyOut, *keyIn);
    if (from.bpm() > 0 && to.bpm() > 0) tempoStep = to.bpm() / from.bpm() - 1;
}

Line Pair::line (std::vector<Lane>& lanes, std::string_view name, float first, bool isGain)
{
    auto found = std::find_if (lanes.begin(), lanes.end(), [name] (auto& l) { return l.param == name; });
    if (found == lanes.end()) found = lanes.insert (lanes.end(), Lane { std::string (name), {}, true });
    found->curve = { isGain ? gainOf (first) : first, {} };
    return { found->curve, bars, isGain };
}

void Pair::swapLows (double bar)
{
    out ("low", 0).glide (bar - 0.25, bar, off);
    in ("low", off).at (bar, 0);
}

double Pair::voiceEntersAt (double bar, double early) const
{
    const auto line = to.phraseAt (bar);
    if (line.start > 0 && bar - line.start <= early && ! from.sings (line.start, bar)) return line.start;
    const bool isNearlyOver = line.end > bar && line.end - bar < 1;
    return isNearlyOver ? line.end : bar;
}

void Pair::keepOneVoice()
{
    constexpr double beat = 0.25;

    if (to.hasStems() && bothSing (0, change))
        in ("vocals", off).at (voiceEntersAt (change, bars), 0);

    if (from.hasStems() && bothSing (change, bars))
    {
        const double lineEnd = from.phraseAt (change).end;
        const double end = lineEnd - change <= 2 && ! to.sings (change, lineEnd) ? lineEnd : change;
        out ("vocals", 0).glide (end - beat, end, off);
    }
}
}
