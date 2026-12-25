#pragma once

#include "engine/core/Parcel.h"

namespace spritz::engine
{
/** The plan that is playing and the one that takes over soon. Everything asks here which of them
    holds at a certain frame, so whatever looks ahead already sees the new one. */
class PlanView
{
public:
    /** The frames that a voice has already read ahead. A plan that begins sooner comes too late. */
    void setLookAhead (Frame frames)                    { lookAhead = frames; }

    /** False if it is too late, and then nothing changes. */
    bool accept (ParcelRef arrived, double now)
    {
        const Frame from = arrived->validFrom;
        if (current && (double) from < now + (double) lookAhead) return false;

        switchFrame = next ? std::min (switchFrame, from) : from;
        next = std::move (arrived);
        return true;
    }

    /** True when the next plan has just become the current one. */
    bool update (double now)
    {
        if (! next || now < (double) switchFrame) return false;
        current = std::move (next);
        next.reset();
        return true;
    }

    const CompiledPlan* at (double frame) const         { return refAt (frame).plan(); }
    const ParcelRef& refAt (double frame) const         { return next && frame >= (double) switchFrame ? next : current; }
    const ParcelRef& currentRef() const                 { return current; }
    const ParcelRef& nextRef() const                    { return next; }
    const CompiledPlan* newest() const                  { return next ? next.plan() : current.plan(); }
    Frame switchAt() const                              { return switchFrame; }

private:
    ParcelRef current, next;
    Frame switchFrame = 0, lookAhead = 0;
};
}
