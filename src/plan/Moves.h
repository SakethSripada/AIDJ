#pragma once

#include "plan/SetPlan.h"
#include <functional>
#include <optional>
#include <span>
#include <string_view>

/** What DJs do with their hands in the middle of a track, each under one name: a roll into a drop, a scratch, a tape
    stop. A plan has them as gestures, and compile() writes them into the lanes of the item or the mix. Whatever it moved is back where it belongs when it ends, and so is the track: no move costs time. */
namespace spritz::plan
{
struct Move
{
    std::string_view name, description;
    double usualBars, shortestBars, longestBars;
    bool needsStems;
};

std::span<const Move> moves();
/** By its name, or by a part of it that only one has. */
const Move* findMove (std::string_view);

/** Writes a gesture into lanes that count from the same bar as `atBar`. What they did there before makes way; what
    comes later stays. `usual` says the value of a lane that isn't there yet, and `semitones` how the track is shifted. */
void writeMove (std::vector<Lane>&, const Gesture&, double atBar, const std::function<float (std::string_view lane)>& usual, float semitones = 0);

/** The plan with every gesture written into its lanes. While a mix goes on they go into its lanes, and one that would
    cross an end of the mix is cut off there. */
SetPlan performMoves (const SetPlan&, const TrackSource&, std::vector<std::string>& notices);

/** Where a gesture that is written there would be cut off, in bars after it, or nothing. */
std::optional<double> barsUntilMixDecides (const SetPlan&, const Gesture&);

/** The names of the lanes that a move writes into. */
std::vector<std::string> lanesOf (const Move&);

/** How many bars after its entry a bar of the track is heard, with the loops and skips of the item. Nothing if it
    isn't heard. */
std::optional<double> barsAfterEntry (const Item&, double trackBar);
}
