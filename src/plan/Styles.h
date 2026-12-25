#pragma once

#include "base/Result.h"
#include "plan/SetPlan.h"
#include <span>
#include <string_view>

namespace spritz::plan
{
/** How the set gets from one track's tempo to the other's when the mix doesn't say. */
enum class TempoMove : std::uint8_t
{
    blend,                                      // both tracks have beats: they meet in between, and it returns afterwards
    atSwitch,                                   // only one is heard at a time, so it jumps where they change
    during                                      // no kick is heard: it glides over the mix, however far that is
};

/** A way of mixing two tracks. It writes the lanes of a mix, which can then be changed one by one. */
struct Style
{
    std::string_view name;                      // "bass swap"
    std::string_view description;               // when it suits and when it fails, in a sentence or two
    double usualBars = 16;
    double shortestBars = 0;                    // 0 is a cut
    double switchAt = 0.5;                      // where in the mix the new track takes over, 0 to 1
    bool needsStems = false;
    TempoMove tempo = TempoMove::blend;
    void (*write) (Mix&, const Track& from, const Track& to, const SetPlan&);
};

std::span<const Style> styles();
const Style* findStyle (std::string_view name);         // also by a part of the name that fits only one

/** Writes the lanes of the mix's style again, keeping those that somebody wrote by hand. */
Status applyStyle (Mix&, const SetPlan&, const TrackSource&);
}
