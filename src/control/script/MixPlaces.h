#pragma once

#include "plan/SetPlan.h"
#include <optional>

/** Where a mix goes if nobody says: at the start of the outgoing track's last quiet stretch, on a phrase. */
namespace spritz::control
{
/** In whole bars of four beats, by the analysis or else the tempo in the file's tags. 0 if neither is known. */
double barsOf (const Track&);

/** The bar after the last one that this item can play. */
double endBarOf (const plan::Item&, const Track&);

/** Bars from which a mix of this length leaves the item, at a phrase and at the latest so that it still fits. */
double mixOutBar (const plan::Item&, const Track&, double bars, double notBefore);

/** The first phrase start that is not before a bar, or nothing if the track has none left. */
std::optional<double> phraseFrom (const Track&, double bar);

/** A start near `bar` with which a phrase begins `ahead` bars later, where the tracks change. The bar itself if
    there is none within eight bars that lies from `earliest` to `latest`. */
double startForPhrase (const Track&, double bar, double ahead, double earliest, double latest);

/** A mix between two neighbors with everything decided but its lanes. */
plan::Mix makeMix (const plan::SetPlan&, const plan::Item& from, const plan::Item& to, const TrackSource&);
}
