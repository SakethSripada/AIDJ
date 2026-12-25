#include "engine/deck/PlannedCourse.h"
#include <algorithm>

namespace spritz::engine
{
PlannedCourse::PlannedCourse (const SetTime& t, ParcelRef plan, const Segment& segment)
    : time (&t), now (partOf (std::move (plan), segment))
{
}

PlannedCourse::Part PlannedCourse::partOf (ParcelRef parcel, const Segment& segment)
{
    Part part { std::move (parcel), &segment, {} };
    const auto& plan = *part.plan.plan();

    if (segment.start < plan.plannedUntil && plan.plannedUntil <= segment.end)
    {
        const double beat = plan.tempo.beatAt ((double) plan.plannedUntil), first = plan.tempo.beatAt ((double) segment.start);

        // As much of the end as there is, in whole phrases.
        for (const double beats : { 32.0, 16.0, 8.0, 4.0, 2.0, 1.0 })
        {
            const double tape = part.tapeAtBeat (beat), length = tape - part.tapeAtBeat (beat - beats);

            if (beat - beats >= first - 0.01 && length >= 2)
            {
                part.tail = { beat, tape, length, length / beats };
                break;
            }
        }
    }

    return part;
}

double PlannedCourse::Part::tapeAtBeat (double setBeat) const
{
    const auto& anchors = segment->anchors;
    if (anchors.size() < 2) return anchors.empty() ? 0 : anchors.front().tapeFrame;

    const auto after = std::upper_bound (anchors.begin() + 1, anchors.end() - 1, setBeat, [] (double b, const TapeAnchor& a) { return b < a.setBeat; });
    const auto &a = *(after - 1), &b = *after;
    return a.tapeFrame + (setBeat - a.setBeat) * ((b.tapeFrame - a.tapeFrame) / (b.setBeat - a.setBeat));
}

double PlannedCourse::Part::tapeAt (double planFrame) const
{
    const double beat = plan.plan()->tempo.beatAt (planFrame);
    if (tail.length > 0 && beat > tail.beat) return tail.tape + (beat - tail.beat) * tail.tapePerBeat;
    return tapeAtBeat (beat);
}

Piece PlannedCourse::Part::plannedPieceAt (Frame tape) const
{
    const auto& spans = segment->tape;
    if (spans.empty()) return {};

    const auto t = (double) tape;
    const auto after = std::upper_bound (spans.begin() + 1, spans.end(), t, [] (double x, const TapeSpan& s) { return x < s.tapeStart; });
    const auto& span = *(after - 1);
    const auto lastRound = (double) (std::max (1, span.repeats) - 1);
    const auto startOf = [&span] (double round) { return span.tapeStart + round * span.length; };

    double round = span.length > 0 ? std::clamp (std::floor ((t - span.tapeStart) / span.length), 0.0, lastRound) : 0;

    // The division may round up to the next whole number just before a seam.
    if (round > 0 && t < startOf (round))                   --round;
    else if (round < lastRound && t >= startOf (round + 1)) ++round;

    Piece piece { roundedFrames (span.sourceStart - startOf (round)), Piece::never, 0, 0 };
    double nextLength = span.length;

    if (round < lastRound)
    {
        piece.nextOffset = roundedFrames (span.sourceStart - startOf (round + 1));
    }
    else if (after != spans.end())
    {
        piece.nextOffset = roundedFrames (after->sourceStart - after->tapeStart);
        nextLength = after->length;
    }
    else return piece;

    piece.end = (Frame) std::ceil (startOf (round + 1));
    piece.fadeFrames = (int) std::min ({ (double) span.fadeFrames, span.length / 2, nextLength });
    return piece;
}

Piece PlannedCourse::Part::pieceAt (Frame tape) const
{
    if (tail.length == 0) return plannedPieceAt (tape);

    // Round -1 is the plan itself; each one after it plays the end of the plan again.
    const auto endOf = [this] (double round) { return (Frame) std::ceil (tail.tape + (round + 1) * tail.length); };
    const auto shiftOf = [this] (double round) { return roundedFrames (-(round + 1) * tail.length); };

    double round = std::max (-1.0, std::floor (((double) tape - tail.tape) / tail.length));
    if (tape >= endOf (round))                      ++round;
    else if (round >= 0 && tape < endOf (round - 1)) --round;

    const Frame shift = shiftOf (round), end = endOf (round);
    auto piece = plannedPieceAt (tape + shift);
    piece.offset += shift;
    piece.nextOffset += shift;
    if (piece.end != Piece::never) piece.end -= shift;

    if (piece.end >= end)
    {
        const Frame nextShift = shiftOf (round + 1);
        piece.end = end;
        piece.nextOffset = plannedPieceAt (end + nextShift).offset + nextShift;
        piece.fadeFrames = (int) std::min (220.0, tail.length / 2);
    }

    return piece;
}

double PlannedCourse::tapeAt (double ahead) const noexcept
{
    const double planFrame = time->frameAhead (ahead);
    return later.segment != nullptr && planFrame >= (double) switchFrame ? later.tapeAt (planFrame) : now.tapeAt (planFrame);
}

Piece PlannedCourse::pieceAt (Frame tape) const noexcept
{
    // Up to the switch both have the same on the tape, and nothing was read from beyond it before.
    return later.segment != nullptr ? later.pieceAt (tape) : now.pieceAt (tape);
}

PlannedCourse::Loop PlannedCourse::loopAt (Frame tape) const
{
    if (const auto& t = now.tail; t.length > 0 && (double) tape >= t.tape)
        return { t.length, t.tape + (double) now.plannedPieceAt ((Frame) t.tape - 1).offset };

    for (const auto& s : now.segment->tape)
        if (s.repeats > 1 && (double) tape >= s.tapeStart && (double) tape < s.tapeEnd() - s.length)
            return { s.length, s.sourceStart + s.length };

    return {};
}

Frame PlannedCourse::end() const                    { return now.tail.length > 0 ? Piece::never : now.segment->end; }

bool PlannedCourse::repeatsFrom (Frame frame) const { return now.tail.length > 0 && now.plan.plan()->plannedUntil < frame; }

bool PlannedCourse::prepareFor (const ParcelRef& plan, int deck, Frame at)
{
    later = {};
    const auto& decks = plan.plan()->decks;
    if (deck >= (int) decks.size() || repeatsFrom (at)) return false;

    for (const auto& s : decks[(std::size_t) deck])
    {
        if (s.id != now.segment->id) continue;
        if (s.start != now.segment->start && s.start >= at) return false;

        auto part = partOf (plan, s);
        const auto compared = (double) std::max (at, s.start);
        if (std::abs (part.tapeAt (compared) - now.tapeAt (compared)) > 0.5) return false;

        later = std::move (part);
        switchFrame = at;
        return true;
    }

    return false;
}

bool PlannedCourse::switchPlans()
{
    if (later.segment == nullptr) return false;
    now = std::move (later);
    later = {};
    return true;
}
}
