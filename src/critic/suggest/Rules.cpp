#include "critic/suggest/Rules.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace spritz::critic
{
namespace
{
using Kind = Section::Kind;

/** What is particular about a style, beyond what the plan module says. */
struct Trait
{
    std::string_view name;
    double liking;                              // points before anything is known about the tracks
    bool playsNotes;                            // of both tracks at once
    bool isTrick;                               // funny once
    bool hidesVoice;                            // the old voice may be cut off, as something covers it
};

constexpr std::array traits {
    Trait { "bass swap", 0, true, false, false },
    Trait { "long blend", -1, true, false, false },
    Trait { "short blend", -2, true, false, false },
    Trait { "drums only", -2, false, false, false },
    Trait { "drum bridge", -4, false, false, false },
    Trait { "breakdown swap", 0, true, false, false },
    Trait { "drop swap", 0, false, false, true },
    Trait { "double drop", -3, true, true, false },
    Trait { "vocal over", -2, true, false, false },
    Trait { "vocal hand-off", -3, true, false, false },
    Trait { "vocal bridge", -8, false, true, false },
    Trait { "echo out", -7, false, false, true },
    Trait { "filter fade", -4, true, false, false },
    Trait { "cut", -8, false, false, false },
    Trait { "loop out", -5, true, false, false },
    Trait { "loop in", -5, true, false, false },
    Trait { "loop roll", -9, false, true, true },
    Trait { "brake", -13, false, true, true },
    Trait { "spinback", -15, false, true, true },
    Trait { "stem relay", -4, true, false, false },
    Trait { "tempo reset", -9, false, true, true },
};

const Trait& traitOf (const plan::Style& s)
{
    const auto found = std::find_if (traits.begin(), traits.end(), [&] (auto& t) { return t.name == s.name; });
    static constexpr Trait unknown { "", -5, true, false, false };
    return found != traits.end() ? *found : unknown;
}

std::string counted (double x, int decimals = 0)        { return dsp::printNumber (x, decimals); }

/** Collects points and the words for the larger ones. */
class Rating
{
public:
    Rating (Candidate& c, const Pairing& p) : candidate (c), pair (p), style (c.style->name), trait (traitOf (*c.style)),
        at (c.atBar (p)), in (c.inBar (p)), before (c.change / p.item.tempoRatio), after ((c.bars - c.change) / p.item.tempoRatio),
        isBlend (c.style->tempo == plan::TempoMove::blend && c.bars > 0) {}

    bool rate()
    {
        points = 78 + trait.liking;
        if (! tempo() || ! stems() || ! special()) return false;
        keys();
        voices();
        leaving();
        entering();
        energy();
        history();

        candidate.score = std::clamp (points, 0.0, 100.0);
        std::stable_sort (words.begin(), words.end(), [] (auto& a, auto& b) { return a.weight > b.weight; });
        candidate.reasons.clear();
        for (auto& w : words) candidate.reasons.push_back (std::move (w.text));
        return true;
    }

private:
    struct Word { double weight; std::string text; };

    void say (double weight, std::string text)  { words.push_back ({ weight, std::move (text) }); }

    bool tempo()
    {
        const double percent = std::abs (pair.stretch) * 100;
        if (isBlend)
        {
            // They meet in between, so each is stretched by half of it.
            if (percent > 12) return false;
            points -= percent > 3 ? (percent - 3) * 3 : 0;
            if (percent > 0.5 && percent <= 6) say (1, "tempo " + counted (pair.bpm(), 1) + " to " + counted (pair.bpm() * (1 + pair.stretch), 1));
        }
        else if (percent > 6)
        {
            points += 4;
            say (6, "covers the jump from " + counted (pair.bpm()) + " to " + counted (pair.bpm() * (1 + pair.stretch)) + " BPM");
        }
        if (pair.tempoRatio != 1) points -= 5;

        const float certainty = std::min (pair.from.analysis().gridConfidence, pair.to.analysis().gridConfidence);
        if (certainty < 0.6f && candidate.bars > 4) points -= 30 * (0.6 - certainty) + 8;
        return true;
    }

    bool stems() const
    {
        return ! candidate.style->needsStems || (pair.from.track().hasStems && pair.to.track().hasStems);
    }

    /** What some styles can't do without. */
    bool special()
    {
        const auto &from = pair.from, &to = pair.to;
        const auto &old = from.sectionAt (candidate.leave - 0.5), &next = to.sectionAt (candidate.enter);

        if (style == "breakdown swap")
        {
            if (from.activity (Stem::drums, at, at + before) > 0.35f || next.kind == Kind::breakdown || next.kind == Kind::intro) return false;
            points += 5;
            say (7, "grows out of the break");
        }
        if (style == "drop swap")
        {
            if (old.kind != Kind::build || next.kind != Kind::drop || ! to.startsSection (candidate.enter)) return false;
            const float expected = from.energy (candidate.leave, candidate.leave + 8), given = to.energy (candidate.enter, candidate.enter + 8);
            if (given < expected - 0.5f) return false;
            points += 8;
            say (9, "the build of the one ends in the drop of the other");
        }
        if (style == "double drop")
        {
            const auto& other = from.sectionAt (candidate.leave);
            if (other.kind != Kind::drop || next.kind != Kind::drop || ! from.startsSection (candidate.leave) || ! to.startsSection (candidate.enter)) return false;
            if (! pair.keysFit || std::abs (pair.stretch) > 0.03) return false;
            if (from.sung (candidate.leave, candidate.leave + after) > 8 && to.sung (candidate.enter, candidate.enter + after) > 8) return false;
            points += 3;
            say (9, "drop on drop");
        }
        if (style == "vocal over" || style == "vocal bridge")
        {
            const double start = style == "vocal over" ? candidate.leave : at, end = style == "vocal over" ? candidate.leave + after : at + before / 2;
            const double share = from.sung (start, end) / std::max (1.0, (end - start) * 4);
            if (share < 0.4 || ! pair.keysFit) return false;
            if (style == "vocal over" && next.kind == Kind::breakdown) return false;
            points += 5;
            say (8, "the voice carries over");
        }
        if (style == "vocal hand-off")
        {
            if (from.sung (at, at + before / 2) < 4 || to.sung (in + before / 2, candidate.enter + 4) < 4) return false;
            points += 4;
            say (8, "one voice answers the other");
        }
        if (style == "loop roll" || style == "tempo reset" || style == "brake" || style == "spinback")
            if (from.energy (at, candidate.leave) < 4.5f && style != "tempo reset") return false;
        if (style == "loop roll" && next.kind != Kind::drop) points -= 8;
        if (style == "loop out" && from.bars() - at >= candidate.bars - 0.01) points -= 6;             // it has an outro of its own
        if (style == "loop in" && in >= 0 && to.activity (Stem::drums, in, in + 4) < 0.4f) points -= 6;
        if (style == "stem relay" && (! pair.keysFit || std::abs (pair.stretch) > 0.04)) return false;
        if (style == "drum bridge" && std::min (from.activity (Stem::drums, at, at + before / 2), to.activity (Stem::drums, candidate.enter - before / 2, candidate.enter)) < 0.5f) return false;
        if (style == "drums only" && to.activity (Stem::drums, in, candidate.enter) < 0.5f) return false;
        return true;
    }

    void keys()
    {
        const auto shown = [&]
        {
            const auto a = pair.from.analysis().key->transposed (pair.item.semitones), b = pair.to.analysis().key->transposed (pair.semitones);
            return a.camelot() == b.camelot() ? "both in " + a.camelot() : a.camelot() + " to " + b.camelot();
        };

        if (pair.semitones != 0) points -= 4;
        if (! pair.knowsKeys) return;

        if (pair.keysFit)
        {
            if (trait.playsNotes) { points += 4; say (4, shown()); }
            return;
        }

        // The styles take the melody out where they can, which leaves less of a blend.
        if (trait.playsNotes) points -= pair.from.track().hasStems && pair.to.track().hasStems ? 12 : 26;
        else say (4, "no notes together, as " + shown() + " don't fit");
    }

    /** Which bar of each track plays some bars after the mix has begun. */
    double oldBar (double bar) const        { return at + bar / pair.item.tempoRatio; }
    double newBar (double bar) const        { return in + bar / pair.tempoRatio; }

    void voices()
    {
        const auto &from = pair.from, &to = pair.to;
        const bool canSeparate = from.track().hasStems && to.track().hasStems;

        double together = 0;
        if (isBlend)
            for (double bar = 0; bar < candidate.bars; bar += 1)
                together += std::min (from.sung (oldBar (bar), oldBar (bar + 1)), to.sung (newBar (bar), newBar (bar + 1)));
        if (together > 2) points -= std::min (canSeparate ? 10.0 : 30.0, together * (canSeparate ? 0.6 : 3.0));
        else if (isBlend && (from.sung (at, oldBar (candidate.bars)) > 4 || to.sung (in, newBar (candidate.bars)) > 4)) say (3, "no vocals together");

        // Where the old one ends: at the switch, or where a blend has faded it out.
        const double left = from.lineLeft (candidate.leave), begun = to.lineBegun (candidate.enter);
        if (left > 0.5 && ! isBlend) points -= trait.hidesVoice ? 3 : 14;
        if (left > 0.5 && isBlend && together > 2) points -= 6;
        if (begun > 0.5 && ! isBlend) points -= 10;
        if (begun > 0.5 && isBlend && together > 2) points -= 6;
        if (left <= 0.5 && ! isBlend && from.sung (candidate.leave - 4, candidate.leave) > 2) { points += 3; say (3, "leaves after the last word"); }
    }

    void leaving()
    {
        const auto& from = pair.from;
        const auto &old = from.sectionAt (candidate.leave - 0.5), &skipped = from.sectionAt (candidate.leave);
        const bool atBoundary = from.startsSection (candidate.leave);
        points += atBoundary ? 5 : -3;

        // At least one complete idea has to have been heard: a drop, or a verse and its chorus.
        const double heard = at - pair.entered;
        if (heard < 32) points -= (32 - heard) * 0.6;
        bool hadPeak = false;
        for (const auto& s : from.analysis().sections) hadPeak = hadPeak || (s.kind == Kind::drop && s.bar >= pair.entered && s.end() <= candidate.leave + 8);
        if (! hadPeak && ! from.analysis().sections.empty()) points -= 10;

        const bool isOutro = skipped.kind == Kind::outro || old.kind == Kind::outro || candidate.leave >= from.bars();
        if (isOutro) { points += isBlend ? 5 : 1; if (isBlend) say (5, "over the outro"); }
        else if (atBoundary && old.kind == Kind::drop) { points += 3; say (2, "leaves after the drop"); }

        // Going away in the middle of what everybody waits for.
        if (skipped.kind == Kind::drop && ! atBoundary && style != "double drop") points -= 5;
        if (atBoundary && skipped.kind == Kind::drop && old.kind == Kind::build && style != "drop swap" && style != "double drop") points -= 8;
        if (oldBar (candidate.bars) > from.bars() + 0.5 && isBlend && style != "loop out") points -= 4;     // its end has to be looped
    }

    void entering()
    {
        const auto& to = pair.to;
        const auto& next = to.sectionAt (candidate.enter);
        const bool atBoundary = to.startsSection (candidate.enter);
        points += atBoundary ? 6 : -4;

        if (next.kind == Kind::drop && atBoundary)       { points += 4; if (style != "drop swap" && style != "double drop") say (6, "arrives with the drop"); }
        else if (next.kind == Kind::verse && atBoundary) { points += 2; say (2, "arrives with the verse"); }
        else if (next.kind == Kind::breakdown)           points -= 7;
        else if (next.kind == Kind::build)               points -= 2;
        else if (next.kind == Kind::intro && ! isBlend)  points -= 9;

        if (isBlend && in < 16.01 && to.sectionAt (in).kind == Kind::intro) { points += 2; say (4, "through the intro"); }
        const double rest = to.bars() - candidate.enter;
        if (rest < 48) points -= (48 - rest) * 0.4;
        if (candidate.enter > to.bars() * 0.4) points -= 3;                                             // most of it would never be heard
    }

    void energy()
    {
        const auto &from = pair.from, &to = pair.to;

        // The floor must not be left without anything: in every four bars one of them has to deliver.
        double lowest = 10;
        for (double bar = 0; bar < candidate.bars; bar += 4)
        {
            const double a = bar < candidate.change ? from.energy (oldBar (bar), oldBar (bar + 4)) : isBlend ? from.energy (oldBar (bar), oldBar (bar + 4)) - 2 : 0;
            const double b = bar >= candidate.change ? to.energy (newBar (bar), newBar (bar + 4)) : isBlend ? to.energy (newBar (bar), newBar (bar + 4)) - 2 : 0;
            lowest = std::min (lowest, std::max (a, b));
        }
        if (candidate.bars >= 4 && lowest < 4.5 && style != "breakdown swap") points -= (4.5 - lowest) * 4;

        const double was = from.energy (candidate.leave - 8, candidate.leave), becomes = to.energy (candidate.enter, candidate.enter + 8), step = becomes - was;
        if (step < -2.5) points -= (-step - 2.5) * 3;
        if (step > 4.5 && isBlend) points -= (step - 4.5) * 2;
        if (step >= 1) say (2, "the energy rises");
        else if (std::abs (step) < 1) say (1, "the energy holds");
    }

    void history()
    {
        for (std::size_t i = 0; i < pair.recentStyles.size() && i < 4; ++i)
            if (pair.recentStyles[i] == style)
                points -= trait.isTrick ? 25 : i == 0 && trait.liking < -2 ? 8 : 2;
    }

    Candidate& candidate;
    const Pairing& pair;
    std::string_view style;
    const Trait& trait;
    double at, in, before, after;               // bars of the old track, except `in`
    bool isBlend;
    double points = 0;
    std::vector<Word> words;
};
}

bool rate (Candidate& c, const Pairing& p)      { return Rating (c, p).rate(); }
}
