#pragma once

#include "engine/core/Parcel.h"
#include "engine/deck/Course.h"
#include "engine/time/SetTime.h"

namespace spritz::engine
{
/** A segment of a plan. If the next plan has the same segment at the same place, this goes on in it.

    A segment that is playing at the end of what is planned repeats its last beats from there on. */
class PlannedCourse final : public Course
{
public:
    PlannedCourse() = default;
    PlannedCourse (const SetTime&, ParcelRef plan, const Segment&);

    double tapeAt (double ahead) const noexcept override;
    Piece pieceAt (Frame tape) const noexcept override;

    /** Frame of the plan at which it is over, or Piece::never while it repeats. */
    Frame end() const;
    bool repeatsFrom (Frame) const;                     // whether it repeats before that frame

    /** A loop that goes on at a place of the tape. */
    struct Loop { double length = 0, sourceEnd = 0; };
    Loop loopAt (Frame tape) const;

    bool isOf (const ParcelRef& plan) const             { return now.plan == plan; }
    const Segment& segment() const                      { return *now.segment; }
    const Segment& newestSegment() const                { return later.segment != nullptr ? *later.segment : *now.segment; }
    bool covers (const Segment& s) const                { return now.segment == &s || later.segment == &s; }

    /** Looks for the same segment in a plan that will take over at a frame. False if this course doesn't
        go on in it, and then it ends there. */
    bool prepareFor (const ParcelRef& plan, int deck, Frame switchFrame);

    /** When that frame has come. False if there was no such segment. */
    bool switchPlans();

private:
    struct Tail { double beat = 0, tape = 0, length = 0, tapePerBeat = 0; };

    struct Part
    {
        ParcelRef plan;
        const Segment* segment = nullptr;
        Tail tail;                                      // length 0: doesn't repeat

        double tapeAt (double planFrame) const;
        double tapeAtBeat (double setBeat) const;
        Piece pieceAt (Frame tape) const;
        Piece plannedPieceAt (Frame tape) const;
    };

    static Part partOf (ParcelRef plan, const Segment&);

    const SetTime* time = nullptr;
    Part now, later;
    Frame switchFrame = 0;
};
}
