#pragma once

#include "engine/deck/Strand.h"

namespace spritz::engine
{
/** Sounds that became available after a plan was made, such as the stems of a track. A plan holds what
    there was when it was compiled, so this has the last word until plans know the new one. */
class Replacements
{
public:
    void add (ParcelRef parcel)
    {
        auto* place = &entries[0];
        for (auto& e : entries)
        {
            if (e && e->media.track == parcel->media.track) { place = &e; break; }
            if (! e) place = &e;
        }

        *place = std::move (parcel);
    }

    Sound soundFor (const ParcelRef& plan, const Segment& s) const
    {
        for (const auto& e : entries)
            if (e && e->media.track == s.track && s.track != 0 && (s.asset == nullptr || e->media.asset->stems() >= s.asset->stems()))
                return { e, e->media.asset.get() };

        return { plan, s.asset.get() };
    }

    /** Lets go of those that the plan no longer needs, since each may keep a whole track in memory. */
    void keepOnlyThoseIn (const CompiledPlan& plan)
    {
        for (auto& e : entries)
        {
            bool isNeeded = false;
            if (e)
                for (const auto& deck : plan.decks)
                    for (const auto& s : deck)
                        isNeeded |= s.track == e->media.track && s.asset != e->media.asset;

            if (! isNeeded) e.reset();
        }
    }

private:
    std::array<ParcelRef, 16> entries;
};
}
